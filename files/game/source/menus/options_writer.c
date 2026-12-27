/*
OPTIONS_WRITER.C

Halo 360 FPS: a small file written beside the game (options_writer.h).

One thread, made with the first file and kept: it sleeps until there is
something. What is to be written stands in one place, the newest over what was
there; a lock is held only while it is copied, never while the drive works.
*/

#include "cseries.h"
#include "tag_files/files.h"
#include "options_writer.h"

#include <xtl.h>

#include <string.h>

void platform_log(char const *format, ...);
#ifdef HALO_XENON
void xenon_thread_next(char const *role); /* xbox360/system/xenon_threads.c: the next thread's name and place */
#endif

/* ---------- constants */

#define WRITER_STACK 0x4000

/* ---------- structures */

struct writing
{
	char path[MAXIMUM_FILENAME_LENGTH + 1], said[OPTIONS_WRITER_SAID];
	long size;
	unsigned char bytes[OPTIONS_WRITER_MOST];
};

/* ---------- globals */

static struct
{
	boolean begun, there;
	RTL_CRITICAL_SECTION lock;
	HANDLE wake;
	/* (under the lock) what is to be written, and whether the writer has not taken it yet */
	struct writing next;
	boolean waiting;
} writer;

/* ---------- private code */

static void file_write_whole(struct writing const *what)
{
	struct file_reference file;
	boolean kept = FALSE;

	if (file_reference_create_from_path(&file, what->path, FALSE) && (file_exists(&file) || file_create(&file)) &&
		file_open(&file, FLAG(_permission_write_bit)))
	{
		kept = file_write(&file, what->size, what->bytes);
		file_close(&file);
	}
	platform_log("%s: %s %s%s", what->said, kept ? "kept in" : "NOT kept:", what->path, kept ? "" : " cannot be written");
}

static DWORD WINAPI writer_thread(LPVOID unused)
{
	static struct writing now;
	boolean taken;

	(void)unused;
	for (;;)
	{
		WaitForSingleObject(writer.wake, INFINITE);
		do
		{
			EnterCriticalSection(&writer.lock);
			taken = writer.waiting;
			if (taken)
				now = writer.next;
			writer.waiting = FALSE;
			LeaveCriticalSection(&writer.lock);
			if (taken)
				file_write_whole(&now);
			/* (given meanwhile: another round, the newest) */
		} while (taken);
	}
}

static boolean writer_there(void)
{
	if (!writer.begun)
	{
		writer.begun = TRUE;
		InitializeCriticalSection(&writer.lock);
		writer.wake = CreateEvent(NULL, FALSE, FALSE, NULL);
#ifdef HALO_XENON
		xenon_thread_next("settings");
#endif
		writer.there = writer.wake && CreateThread(NULL, WRITER_STACK, writer_thread, NULL, 0, NULL);
	}
	return writer.there;
}

/* ---------- public code */

void options_writer_write(char const *path, void const *bytes, long size, char const *said)
{
	static struct writing what;

	if (size > (long)sizeof(what.bytes))
		size = (long)sizeof(what.bytes);
	memset(&what, 0, sizeof(what));
	strncpy(what.path, path, sizeof(what.path) - 1);
	strncpy(what.said, said, sizeof(what.said) - 1);
	what.size = size;
	memcpy(what.bytes, bytes, size);
	if (!writer_there())
	{
		file_write_whole(&what);
		return;
	}
	EnterCriticalSection(&writer.lock);
	writer.next = what;
	writer.waiting = TRUE;
	LeaveCriticalSection(&writer.lock);
	SetEvent(writer.wake);
}
