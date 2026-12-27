/* clerk.c: one thread of the system's own that does what can take time, in the order in which it was given: files and folders. Whoever gave it looks at `done` between the others' turns. */
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <time.h>
#include <unistd.h>

#include "xbox360/behind.h"

/* (ROOM: no piece for the drive is larger. In three of the first six programs whose first large read asked for 1 MB at once the console went down at that read, twice for good, once into a start of its own, without a
word; the game's own reads, 256 KB at the most, brought hundreds of megabytes without one. Why is not known, 2026-12-25) */
enum { FOLDERS = 16, ROOM = 256 * 1024 };
static _Atomic(struct door_work *) given;    /* the last one given, and before it the others: turned round as they are taken */
static HANDLE bell;
static char *room;                           /* where the drive reads to: ordinary memory (moved, below) */
static DIR *folders[FOLDERS];
static char folder_paths[FOLDERS][260];

void behind_own_drive(char name[8])
{
	static const struct { const char *device, *name; } drives[] = {
		{ "\\Device\\Mass0\\", "usb:" }, { "\\Device\\Mass1\\", "usb1:" }, { "\\Device\\Mass2\\", "usb2:" }, { "\\Device\\Harddisk0\\Partition1\\", "hdd:" } };
	const char *const self = ExLoadedImageName ? ExLoadedImageName : "";
	size_t i;

	name[0] = 0;
	for (i = 0; i < sizeof drives / sizeof drives[0]; i++)
		if (strncasecmp(self, drives[i].device, strlen(drives[i].device)) == 0)
			strcpy(name, drives[i].name);
}

void behind_give(struct door_work *work)
{
	struct door_work *before = atomic_load_explicit(&given, memory_order_relaxed);

	work->done = 0;
	do
		work->next = before;
	while (!atomic_compare_exchange_weak_explicit(&given, &before, work, memory_order_release, memory_order_relaxed));
	NtSetEvent(bell, NULL);
}

static void tell(struct door_look *look, const struct stat *of)
{
	look->bytes = (uint64_t)of->st_size;
	look->changed = (uint64_t)of->st_mtime;
	look->folder = S_ISDIR(of->st_mode);
}

static int flags_of(uint32_t how)
{
	int flags = (how & DOOR_TO_WRITE) ? (how & DOOR_TO_READ) ? O_RDWR : O_WRONLY : O_RDONLY;

	return flags | (how & DOOR_MAKES ? O_CREAT : 0) | (how & DOOR_EMPTIES ? O_TRUNC : 0) | (how & DOOR_AT_THE_END ? O_APPEND : 0) | (how & DOOR_ONLY_NEW ? O_EXCL : 0);
}

/* a file is read and written to the last byte that is there, however the system shares it out. What is read goes through the clerk's room in ordinary memory, and beside a drive of 23 MB a second the copying is nothing.
DOOR_STRAIGHT: without that, for a test of the doors */
static int32_t moved(struct door_work *w, bool writes)
{
	const bool through = !writes && !(w->how & DOOR_STRAIGHT);
	char *at = w->with;
	uint32_t left = w->bytes;

	while (left)
	{
		char *const from = through ? room : at;
		const uint32_t part = left > ROOM ? ROOM : left;
		const ssize_t went = w->at == UINT64_MAX ? (writes ? write((int)w->file, from, part) : read((int)w->file, from, part)) :
			writes ? pwrite((int)w->file, from, part, (off_t)(w->at + (uint32_t)(at - (char *)w->with))) : pread((int)w->file, from, part, (off_t)(w->at + (uint32_t)(at - (char *)w->with)));

		if (went < 0)
			return at == (char *)w->with ? -1 : (int32_t)(at - (char *)w->with);
		if (!went)
			break;
		if (through)
			memcpy(at, room, (size_t)went);
		at += went;
		left -= (uint32_t)went;
	}
	return (int32_t)(at - (char *)w->with);
}

static int32_t next_name(struct door_work *w)
{
	struct door_name *const out = w->with;
	struct dirent *entry;
	struct stat of;
	char whole[520];

	errno = 0;
	entry = readdir(folders[w->file]);
	if (!entry)
		return errno ? -1 : 0;
	snprintf(out->name, sizeof out->name, "%s", entry->d_name);
	memset(&out->is, 0, sizeof out->is);
	snprintf(whole, sizeof whole, "%s/%s", folder_paths[w->file], entry->d_name);
	if (stat(whole, &of) == 0)
		tell(&out->is, &of);
	return 1;
}

static int32_t folder_opened(const char *path)
{
	int i = 0;

	while (i < FOLDERS && folders[i])
		i++;
	if (i == FOLDERS)
	{
		errno = EMFILE;
		return -1;
	}
	snprintf(folder_paths[i], sizeof folder_paths[i], "%s", path);
	folders[i] = opendir(path);
	return folders[i] ? i : -1;
}

static int32_t done_so(struct door_work *w)
{
	struct stat of;
	struct statvfs room;
	off_t at;

	if (w->kind >= DOOR_FOLDER_NEXT && w->kind <= DOOR_FOLDER_CLOSE && (w->file >= FOLDERS || !folders[w->file]))
	{
		errno = EBADF;
		return -1;
	}
	switch ((enum door_kind)w->kind)
	{
	case DOOR_OPEN: return open(w->path, flags_of(w->how), 0777);
	case DOOR_CLOSE: return close((int)w->file);
	case DOOR_READ: return moved(w, false);
	case DOOR_WRITE: return moved(w, true);
	case DOOR_SEEK:
		at = lseek((int)w->file, (off_t)w->at, w->how == 0 ? SEEK_SET : w->how == 1 ? SEEK_CUR : SEEK_END);
		w->at = (uint64_t)at;
		return at < 0 ? -1 : 0;
	case DOOR_LENGTH: return ftruncate((int)w->file, (off_t)w->at);
	case DOOR_SYNC: return fsync((int)w->file);
	case DOOR_LOOK:
		if (w->path ? stat(w->path, &of) : fstat((int)w->file, &of))
			return -1;
		tell(w->with, &of);
		return 0;
	case DOOR_FOLDER: return folder_opened(w->path);
	case DOOR_FOLDER_NEXT: return next_name(w);
	case DOOR_FOLDER_CLOSE:
		{
			const int32_t went = closedir(folders[w->file]);

			folders[w->file] = NULL;
			return went;
		}
	case DOOR_FOLDER_MAKE: return mkdir(w->path, 0777);
	case DOOR_NAME: return rename(w->path, w->with);
	case DOOR_AWAY: return stat(w->path, &of) == 0 && S_ISDIR(of.st_mode) ? rmdir(w->path) : unlink(w->path);
	case DOOR_ROOM:
		if (statvfs(w->path, &room))
			return -1;
		((struct door_room *)w->with)->bytes = (uint64_t)room.f_blocks * room.f_frsize;
		((struct door_room *)w->with)->free_bytes = (uint64_t)room.f_bavail * room.f_frsize;
		return 0;
	case DOOR_CHIP: return chip_taken(w->with);
	case DOOR_CHIP_BACK: chip_given_back(); return 0;
	case DOOR_SOUND: return sound_begins(w->with);
	case DOOR_NET: return net_begins();
	case DOOR_KINDS: break;
	}
	errno = ENOSYS;
	return -1;
}

static _Atomic bool at_work;
static uint32_t clerk(void *unused)
{
	(void)unused;
	for (;;)
	{
		struct door_work *w, *first = NULL;

		atomic_store(&at_work, true);
		w = atomic_exchange_explicit(&given, NULL, memory_order_acquire);
		if (!w)
		{
			atomic_store(&at_work, false);
			NtWaitForSingleObjectEx(bell, 1, 0, NULL);
			continue;
		}
		while (w)   /* (the first given comes first) */
		{
			struct door_work *const older = w->next;

			w->next = first;
			first = w;
			w = older;
		}
		while (first)
		{
			struct door_work *const after = first->next;

			errno = 0;
			first->result = done_so(first);
			first->error = first->result < 0 || (first->kind == DOOR_WRITE && (uint32_t)first->result < first->bytes) ? errno : 0;   /* (a piece of which only a part went: why not the rest) */
			__atomic_store_n(&first->done, 1, __ATOMIC_RELEASE);   /* (from here on it is not ours any more) */
			first = after;
		}
	}
	return 0;
}

/* what was given is done (a save on its way to the drive): before the end, and for two seconds at the most */
void clerk_ends(void)
{
	int tries;

	for (tries = 0; tries < 200 && (atomic_load(&at_work) || atomic_load(&given)); tries++)
		xsdk_thread_sleep(10);
}

void clerk_begins(void)
{
	room = malloc(ROOM);
	NtCreateEvent(&bell, NULL, 1, 0);   /* (rings once for whoever waits) */
	aide(clerk, NULL, 5, 2, 128 * 1024);
}
