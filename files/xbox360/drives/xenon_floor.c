/*
XENON_FLOOR.C (xsdk)

What the game's C library stands on, inside the Xbox's own system: files, folders, words, the clock and memory, over the doors of xbox360/door.h. (On libxenon that is libxenon's own, with
some of ours round it.) Everything that touches a drive is done by the system's clerk; whoever asked gives the others of his hardware thread their turns meanwhile, as in every wait of ours.

Names: "." is Halo's folder: the one the program lies in when the levels are beside it, as installed for Aurora, else "halo" on a USB drive, as our other build has it. "ram:/" is a small folder in memory that is
empty at every start: the settings that the desktop builds write go there (xbox360/start/xenon_run.c). A path with another drive's name in front goes to the system as it is.
*/
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/iosupport.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <sys/time.h>
#include <unistd.h>

#include "xbox360/layer.h"
#include "xbox360/door.h"

void xenon_thread_yield(void);   /* xenon_threads.c */
void xenon_thread_nap(void);
void xenon_floor_begins(void);

enum { ROOM_PATH = 300, RAM_FILES = 8, RAM_HANDLES = 16, RAM_FIRST = 1000 /* a file's number from here on is one in memory */ };

/* ---------- the clerk */

static unsigned long bytes_read, bytes_written;
/* a piece that the drive did not take, or did not give, since the start (xenon_files_trouble, below). A full drive is no trouble of the drive's: whoever saves is told so by his own call */
static volatile int not_taken, not_given;

#define recorded(work) 0
#define pulled_out(work) 0

static int32_t asked(struct door_work *work)
{

	if (!pulled_out(work))
		door_give(work);
	while (!work->done)
	{
		xenon_thread_yield();
		xenon_thread_nap();
	}
	__sync_synchronize();
	if (work->result < 0)
		errno = work->error;
	if (work->kind == DOOR_READ && work->result < 0)
		not_given = 1;
	else if (((work->kind == DOOR_WRITE && work->result < (int32_t)work->bytes) || (work->kind == DOOR_SYNC && work->result < 0)) && work->error != ENOSPC && !recorded(work))
		not_taken = 1;
	return work->result;
}

/* ---------- names */

static char home[ROOM_PATH];       /* put before a path of Halo's own: "" or "usb:/halo/" */
static char own_drive[8];          /* the drive that the program was started from: "usb1:", or "" */
static char here[ROOM_PATH];       /* the current folder within it: "" or "maps/" */

static int in_memory(const char *path) { return !strncmp(path, "ram:/", 5); }

static const char *whole(const char *path, char room[ROOM_PATH])
{
	while (path[0] == '.' && path[1] == '/')
		for (path += 2; *path == '/'; path++)
			;
	/* ("usb:/": the drive that Halo's folder is on, for the settings that name it so on the other back. The system's own "usb:" is the first of the Xbox's USB drives, which may be another one) */
	if (!strncmp(path, "usb:/", 5))
	{
		const char *const drive = home[0] ? home : own_drive;

		if (strncmp(drive, "usb", 3))
			return path;
		snprintf(room, ROOM_PATH, "%.*s:/%s", (int)strcspn(drive, ":"), drive, path + 5);
		return room;
	}
	if (strchr(path, ':'))
		return path;
	snprintf(room, ROOM_PATH, "%s%s%s", home, here, !strcmp(path, ".") ? "" : path);
	/* (the system wants no stroke at a folder's end) */
	{
		size_t length = strlen(room);

		while (length > 1 && room[length - 1] == '/' && room[length - 2] != ':')
			room[--length] = 0;
	}
	return room[0] ? room : ".";
}

static int32_t about(uint32_t kind, const char *path, void *with, uint32_t how)
{
	struct door_work work = { .kind = kind, .path = path, .with = with, .how = how };

	return asked(&work);
}

static int32_t of_file(uint32_t kind, int file, void *with, uint32_t bytes, uint64_t at, uint32_t how, uint64_t *where)
{
	struct door_work work = { .kind = kind, .file = (uint32_t)file, .with = with, .bytes = bytes, .at = at, .how = how };
	const int32_t result = asked(&work);

	if (where)
		*where = work.at;
	return result;
}

int xenon_floor_beside(void) { return !home[0]; }

/* once, before the game asks for a file */
void xenon_floor_begins(void)
{
	/* (beside the program; then the drive that it lies on, for two drives may have Halo, and which of them the system calls "usb:" is not the same at every start; then any) */
	char own_folder[16];
	const char *const places[] = { "", own_folder, "usb:/halo/", "usb1:/halo/", "usb2:/halo/", "hdd:/halo/" };
	char path[ROOM_PATH];
	struct door_look look;
	unsigned int i;

	door_own_drive(own_drive);
	snprintf(own_folder, sizeof(own_folder), "%s/halo/", own_drive[0] ? own_drive : "usb:");
	for (i = 0; i < sizeof(places) / sizeof(places[0]); i++)
	{
		snprintf(path, sizeof(path), "%smaps/ui.map", places[i]);
		if (about(DOOR_LOOK, path, &look, 0) == 0 && !look.folder)
		{
			strcpy(home, places[i]);
			printf("xenon: files: Halo's folder is %s; the program lies on %s\n", home[0] ? home : "the program's own", own_drive[0] ? own_drive : "no drive that has a name here");
			return;
		}
	}
	printf("xenon: files: NO maps/ui.map beside the program or in a drive's folder \"halo\"\n");
}

/* ---------- a small folder in memory */

static struct { char name[64]; unsigned char *bytes; uint32_t length, room; } ram_files[RAM_FILES];
static struct { int file; uint32_t at; int open; } ram_handles[RAM_HANDLES];

static int ram_find(const char *path, int make)
{
	int i, empty = -1;

	for (path += 5; *path == '/'; path++)
		;
	for (i = 0; i < RAM_FILES; i++)
	{
		if (!strcmp(ram_files[i].name, path) && path[0])
			return i;
		if (!ram_files[i].name[0] && empty < 0)
			empty = i;
	}
	if (!make || empty < 0 || !path[0] || strlen(path) >= sizeof(ram_files[0].name))
	{
		errno = make ? ENOSPC : ENOENT;
		return -1;
	}
	strcpy(ram_files[empty].name, path);
	ram_files[empty].length = 0;
	return empty;
}

static int ram_open(const char *path, int flags)
{
	int file = ram_find(path, flags & O_CREAT), i;

	if (file < 0)
		return -1;
	if (flags & O_TRUNC)
		ram_files[file].length = 0;
	for (i = 0; i < RAM_HANDLES; i++)
		if (!ram_handles[i].open)
		{
			ram_handles[i].open = 1;
			ram_handles[i].file = file;
			ram_handles[i].at = flags & O_APPEND ? ram_files[file].length : 0;
			return RAM_FIRST + i;
		}
	errno = EMFILE;
	return -1;
}

static int ram_length(int file, uint32_t length)
{
	if (length > ram_files[file].room)
	{
		unsigned char *more = realloc(ram_files[file].bytes, length + 4096);

		if (!more)
		{
			errno = ENOSPC;
			return -1;
		}
		ram_files[file].bytes = more;
		ram_files[file].room = length + 4096;
	}
	if (length > ram_files[file].length)
		memset(ram_files[file].bytes + ram_files[file].length, 0, length - ram_files[file].length);
	ram_files[file].length = length;
	return 0;
}

static void tell(struct stat *of, uint64_t bytes, uint64_t changed, int folder)
{
	memset(of, 0, sizeof(*of));
	of->st_mode = folder ? S_IFDIR | 0777 : S_IFREG | 0666;
	of->st_size = (off_t)bytes;
	of->st_mtime = of->st_atime = of->st_ctime = (time_t)changed;
	of->st_blksize = 32768;
	of->st_nlink = 1;
}

/* ---------- words: a line at a time to the log */

static ssize_t said(const char *text, size_t bytes)
{
	static char line[1000];   /* (xbox360/system/say.c, LONGEST) */
	static uint32_t length;
	static volatile int busy;
	size_t i;

	while (__sync_lock_test_and_set(&busy, 1))
		xenon_thread_nap();
	for (i = 0; i < bytes; i++)
		if (text[i] == '\n' || length == sizeof(line))
		{
			door_say(line, length);
			length = 0;
			if (text[i] != '\n')
				line[length++] = text[i];
		}
		else if (text[i] != '\r')
			line[length++] = text[i];
	__sync_lock_release(&busy);
	return (ssize_t)bytes;
}

/* ---------- files */

int open(const char *path, int flags, ...)
{
	char room[ROOM_PATH];
	uint32_t how = (flags & O_ACCMODE) == O_RDONLY ? DOOR_TO_READ : (flags & O_ACCMODE) == O_WRONLY ? DOOR_TO_WRITE : DOOR_TO_READ | DOOR_TO_WRITE;

	if (in_memory(path))
		return ram_open(path, flags);
	how |= (flags & O_CREAT ? DOOR_MAKES : 0) | (flags & O_TRUNC ? DOOR_EMPTIES : 0) | (flags & O_APPEND ? DOOR_AT_THE_END : 0) | (flags & O_EXCL ? DOOR_ONLY_NEW : 0);
	return about(DOOR_OPEN, whole(path, room), NULL, how);
}

int close(int file)
{
	if (file >= RAM_FIRST)
	{
		ram_handles[file - RAM_FIRST].open = 0;
		return 0;
	}
	return file < 3 ? 0 : of_file(DOOR_CLOSE, file, NULL, 0, 0, 0, NULL);
}

_READ_WRITE_RETURN_TYPE read(int file, void *into, size_t bytes)
{
	int32_t went;

	if (file >= RAM_FIRST)
	{
		const int in = ram_handles[file - RAM_FIRST].file;
		uint32_t *at = &ram_handles[file - RAM_FIRST].at, left = *at < ram_files[in].length ? ram_files[in].length - *at : 0;

		if (bytes > left)
			bytes = left;
		memcpy(into, ram_files[in].bytes + *at, bytes);
		*at += bytes;
		return (int)bytes;
	}
	if (file < 3)
		return 0;
	went = of_file(DOOR_READ, file, into, bytes, UINT64_MAX, 0, NULL);
	if (went > 0)
		__sync_fetch_and_add(&bytes_read, (unsigned long)went);
	return went;
}

_READ_WRITE_RETURN_TYPE write(int file, const void *from, size_t bytes)
{
	int32_t went;

	if (file == 1 || file == 2)
		return said(from, bytes);
	if (file >= RAM_FIRST)
	{
		const int in = ram_handles[file - RAM_FIRST].file;
		uint32_t *at = &ram_handles[file - RAM_FIRST].at;

		if (*at + bytes > ram_files[in].length && ram_length(in, *at + bytes))
			return -1;
		memcpy(ram_files[in].bytes + *at, from, bytes);
		*at += bytes;
		return (ssize_t)bytes;
	}
	went = of_file(DOOR_WRITE, file, (void *)(uintptr_t)from, bytes, UINT64_MAX, 0, NULL);
	if (went > 0)
		__sync_fetch_and_add(&bytes_written, (unsigned long)went);
	return went;
}

/* (read and written at a place, the file's own left where it was) */
ssize_t pread(int file, void *into, size_t bytes, off_t at)
{
	int32_t went;

	if (file >= RAM_FIRST || file < 3)
	{
		errno = ESPIPE;
		return -1;
	}
	went = of_file(DOOR_READ, file, into, bytes, (uint64_t)at, 0, NULL);
	if (went > 0)
		__sync_fetch_and_add(&bytes_read, (unsigned long)went);
	return went;
}
ssize_t pwrite(int file, const void *from, size_t bytes, off_t at)
{
	int32_t went;

	if (file >= RAM_FIRST || file < 3)
	{
		errno = ESPIPE;
		return -1;
	}
	went = of_file(DOOR_WRITE, file, (void *)(uintptr_t)from, bytes, (uint64_t)at, 0, NULL);
	if (went > 0)
		__sync_fetch_and_add(&bytes_written, (unsigned long)went);
	return went;
}

off_t lseek(int file, off_t to, int from)
{
	uint64_t at;

	if (file >= RAM_FIRST)
	{
		const int in = ram_handles[file - RAM_FIRST].file;
		uint32_t *place = &ram_handles[file - RAM_FIRST].at;

		*place = (uint32_t)(to + (from == SEEK_SET ? 0 : from == SEEK_CUR ? (off_t)*place : (off_t)ram_files[in].length));
		return (off_t)*place;
	}
	if (file < 3)
	{
		errno = ESPIPE;
		return -1;
	}
	return of_file(DOOR_SEEK, file, NULL, 0, (uint64_t)(int64_t)to, from == SEEK_SET ? 0 : from == SEEK_CUR ? 1 : 2, &at) ? -1 : (off_t)at;
}

int fstat(int file, struct stat *of)
{
	struct door_look look;

	if (file < 3)
	{
		memset(of, 0, sizeof(*of));
		of->st_mode = S_IFCHR;
		return 0;
	}
	if (file >= RAM_FIRST)
	{
		tell(of, ram_files[ram_handles[file - RAM_FIRST].file].length, 0, 0);
		return 0;
	}
	if (of_file(DOOR_LOOK, file, &look, 0, 0, 0, NULL))
		return -1;
	tell(of, look.bytes, look.changed, (int)look.folder);
	return 0;
}

int stat(const char *path, struct stat *of)
{
	char room[ROOM_PATH];
	struct door_look look;

	if (in_memory(path))
	{
		const int file = ram_find(path, 0);

		/* (a folder there is any name that was not made a file: nothing asks for one that should be missing) */
		tell(of, file < 0 ? 0 : ram_files[file].length, 0, file < 0);
		return 0;
	}
	if (about(DOOR_LOOK, whole(path, room), &look, 0))
		return -1;
	tell(of, look.bytes, look.changed, (int)look.folder);
	return 0;
}

int ftruncate(int file, off_t length)
{
	if (file >= RAM_FIRST)
		return ram_length(ram_handles[file - RAM_FIRST].file, (uint32_t)length);
	return of_file(DOOR_LENGTH, file, NULL, 0, (uint64_t)length, 0, NULL);
}

int fsync(int file) { return file >= RAM_FIRST || file < 3 ? 0 : of_file(DOOR_SYNC, file, NULL, 0, 0, 0, NULL); }

int unlink(const char *path)
{
	char room[ROOM_PATH];

	if (in_memory(path))
	{
		const int file = ram_find(path, 0);

		if (file < 0)
			return -1;
		ram_files[file].name[0] = 0;
		return 0;
	}
	return about(DOOR_AWAY, whole(path, room), NULL, 0);
}

/* (the C library would make a second name and take the first away, which no drive here can) */
int rename(const char *from, const char *to)
{
	char room[ROOM_PATH], second[ROOM_PATH];

	if (in_memory(from) || in_memory(to))
	{
		errno = EXDEV;
		return -1;
	}
	return about(DOOR_NAME, whole(from, room), (void *)(uintptr_t)whole(to, second), 0);
}
int rmdir(const char *path) { return unlink(path); }   /* (the clerk looks which of the two it is) */
ssize_t readlink(const char *path, char *into, size_t bytes) { (void)path, (void)into, (void)bytes; errno = EINVAL; return -1; }   /* (no links on these drives) */
int link(const char *from, const char *to) { (void)from, (void)to; errno = EMLINK; return -1; }

int mkdir(const char *path, mode_t mode)
{
	char room[ROOM_PATH];

	(void)mode;
	return in_memory(path) ? 0 : about(DOOR_FOLDER_MAKE, whole(path, room), NULL, 0);
}
int chmod(const char *path, mode_t mode) { (void)path, (void)mode; return 0; }

int statvfs(const char *path, struct statvfs *of)
{
	char room[ROOM_PATH];
	struct door_room drive;

	memset(of, 0, sizeof(*of));
	if (about(DOOR_ROOM, whole(path, room), &drive, 0))
		return -1;
	of->f_bsize = of->f_frsize = 4096;
	of->f_blocks = (fsblkcnt_t)(drive.bytes / 4096);
	of->f_bfree = of->f_bavail = (fsblkcnt_t)(drive.free_bytes / 4096);
	of->f_namemax = 255;
	return 0;
}

/* ---------- folders */

int chdir(const char *path)
{
	size_t length;

	while (path[0] == '.' && path[1] == '/')
		path += 2;
	if (!strcmp(path, ".") || !path[0])
		return 0;
	if (strchr(path, ':') || strstr(path, ".."))
	{
		errno = ENOTSUP;
		return -1;
	}
	length = strlen(here);
	snprintf(here + length, sizeof(here) - length, "%s/", path);
	return 0;
}

char *getcwd(char *room, size_t bytes)
{
	if (bytes < strlen(here) + 3)
	{
		errno = ERANGE;
		return NULL;
	}
	sprintf(room, "./%s", here);
	return room;
}

DIR *opendir(const char *path)
{
	char room[ROOM_PATH];
	DIR *folder;
	int32_t number;

	if (in_memory(path))
	{
		errno = ENOENT;
		return NULL;
	}
	number = about(DOOR_FOLDER, whole(path, room), NULL, 0);
	if (number < 0)
		return NULL;
	folder = calloc(1, sizeof(*folder));
	if (!folder)
	{
		of_file(DOOR_FOLDER_CLOSE, number, NULL, 0, 0, 0, NULL);
		errno = ENOMEM;
		return NULL;
	}
	folder->position = number;
	return folder;
}

struct dirent *readdir(DIR *folder)
{
	struct door_name name;

	if (of_file(DOOR_FOLDER_NEXT, (int)folder->position, &name, 0, 0, 0, NULL) != 1)
		return NULL;
	snprintf(folder->fileData.d_name, sizeof(folder->fileData.d_name), "%s", name.name);
	folder->fileData.d_type = name.is.folder ? DT_DIR : DT_REG;
	folder->fileData.d_mtime = (time_t)name.is.changed;
	return &folder->fileData;
}

int closedir(DIR *folder)
{
	const int32_t result = of_file(DOOR_FOLDER_CLOSE, (int)folder->position, NULL, 0, 0, 0, NULL);

	free(folder);
	return result;
}

/* ---------- layer.h, "files" */

volatile int xenon_files_holder;
void xenon_files_enter(void) { }
void xenon_files_leave(void) { }
int xenon_files_bus_try_enter(void) { return 1; }
void xenon_files_bus_leave(void) { }
int xenon_files_data_drive(void) { return !strncmp(home, "usb", 3) ? 0 : 8; }
int xenon_handover_home_hdd(void) { return 0; }

/* What the player has to be told of the drive, as the other back tells it, once for each new trouble. Here the drive's code is the system's and says only that a piece did not go: whether the drive is
gone shows a look at a file that has to be there. Asked in one frame of 32 */
static const char *trouble_words;   /* the player has not been told yet */
const char *xenon_files_trouble(void)
{
	enum { GOOD, REFUSED, GONE };
	static int known, looks;
	int state = known;

	if (looks++ % 32 == 0 && known != GONE && (not_taken || not_given))
	{
		char room[ROOM_PATH];
		struct door_look look;

		if (about(DOOR_LOOK, whole("maps/ui.map", room), &look, 0))
			state = GONE;
		else if (not_taken)
			state = REFUSED;
		not_taken = not_given = 0;
		if (state != known)
		{
			known = state;
			trouble_words = state == GONE ? "The drive with Halo on it was taken out, or does not answer any more. Put it back and start Halo again."
				: "The drive with Halo on it reported an error. What was to be saved just now may not be on it.";
			printf("xenon: files: %s\n", trouble_words);
		}
	}
	return trouble_words;
}
void xenon_files_trouble_told(void) { trouble_words = NULL; }
void xenon_files_megabytes(unsigned long *read_now, unsigned long *written_now) { *read_now = bytes_read >> 20; *written_now = bytes_written >> 20; }

/* ---------- the clock, memory, and the rest */

int gettimeofday(struct timeval *now, void *zone)
{
	struct door_time time;

	(void)zone;
	door_time(&time);
	/* (the clock on the wall: libxenon's program has no other) */
	now->tv_sec = (time_t)(time.seconds + (int64_t)time.zone_minutes * 60);
	now->tv_usec = (suseconds_t)time.microseconds;
	return 0;
}

extern unsigned char heap_begin;
/* (xenon_memory.c asks once where the heap stands, and has its own from then on) */
static void *first_sbrk(struct _reent *reent, ptrdiff_t more)
{
	(void)reent;
	return more ? (void *)-1 : &heap_begin;
}
static void leaves(int code)
{
	fflush(stdout);
	door_leave((uint32_t)code);
}
__syscalls_t __syscalls = { .sbrk_r = first_sbrk, .exit = leaves };
/* The library's memory has one set of books for all threads and asks for this lock round every look into them, also from inside itself (its realloc calls its malloc): whoever has it may take it again. Its own stand-ins
for the two do nothing, and the link takes them without a word when a back brings none: on 2026-12-25 six threads wrote numbers as text at once and one was handed a piece that another still had. (On libxenon they
are libxenon's, and by the hardware thread as well: nobody gives his turn away in here) */
static struct { volatile uint32_t taken, whose, times; } books __attribute__((aligned(128))) = { 0, UINT32_MAX, 0 };
void __malloc_lock(struct _reent *reent)
{
	uint32_t me;

	(void)reent;
	__asm__ volatile("mfspr %0, 1023" : "=r"(me));
	if (books.whose != me)
	{
		while (__sync_lock_test_and_set(&books.taken, 1))
			while (books.taken)
				xenon_thread_nap();
		books.whose = me;
	}
	books.times++;
}
void __malloc_unlock(struct _reent *reent)
{
	(void)reent;
	if (--books.times)
		return;
	books.whose = UINT32_MAX;
	__sync_lock_release(&books.taken);
}
/* the library gives up: told as a crash, with the way down the stack (xbox360/crash/fault.c) */
void abort(void)
{
	static const char what[] = "halo: abort() was called: the C library, or a check of ours, gave up";

	door_say(what, sizeof(what) - 1);
	*(volatile int *)16 = 0;
	leaves(1);
	for (;;)
		;
}
void *sbrk(ptrdiff_t more) { return __syscalls.sbrk_r(_REENT, more); }
void _exit(int code) { leaves(code); for (;;) ; }
int isatty(int file) { return file < 3; }
void udelay(int microseconds)
{
	uint32_t from, now;

	__asm__ volatile("mftbl %0" : "=r"(from));
	do
		__asm__ volatile("mftbl %0" : "=r"(now));
	while (now - from < (uint32_t)microseconds * 50u);
}
int getpid(void) { return 1; }
int kill(int whom, int signal) { (void)whom, (void)signal; errno = EINVAL; return -1; }
