/* say.c: words. A line is put by at once, whichever thread says it, and threads of their own write them, in their order: a write to the drive takes milliseconds, and nobody of the game may stand still for it. One writes to the
drive, when asked to, one (in our own builds) to the Mac: a drive that stands still silenced both on 2026-12-25, and the last line told the wrong story. */
#include <stdatomic.h>
#include <stdio.h>
#include <string.h>

#include "xbox360/behind.h"
#include "xsdk/log.h"

enum { LINES = 1024, LONGEST = 1000, LOOK_MS = 2 };
enum { TO_DRIVE, TO_MAC, WRITERS };
static struct { _Atomic uint32_t is; uint16_t bytes; char text[LONGEST]; } lines[LINES];   /* is: the line's number and one more, once it stands there whole */
static _Atomic uint32_t next_line, written[WRITERS], lost;
static _Atomic bool over, gone[WRITERS];
/* (the drive gets no lines until somebody says so: a hundred a second beside the game's own reading, and twice on 2026-12-25 the console stood still while a line was on its way there. A crash says so: fault.c) */
static _Atomic bool to_drive;
void behind_lines_to_drive(uint32_t on) { atomic_store(&to_drive, on != 0); }
/* (whom a line waits for before its room is another's: in a try the Mac. The drive's writer passes over what it missed) */
#define FIRST_WRITER TO_DRIVE

void behind_say(const char *line, uint32_t bytes)
{
	uint32_t mine = atomic_load_explicit(&next_line, memory_order_relaxed);

	do
		if (mine - atomic_load_explicit(&written[FIRST_WRITER], memory_order_acquire) >= LINES)
		{
			atomic_fetch_add_explicit(&lost, 1, memory_order_relaxed);
			return;
		}
	while (!atomic_compare_exchange_weak_explicit(&next_line, &mine, mine + 1, memory_order_acq_rel, memory_order_relaxed));
	if (bytes > LONGEST)
		bytes = LONGEST;
	memcpy(lines[mine % LINES].text, line, bytes);
	lines[mine % LINES].bytes = (uint16_t)bytes;
	atomic_store_explicit(&lines[mine % LINES].is, mine + 1, memory_order_release);
}

static void write_line(int writer, const char *text, uint32_t bytes)
{
	if (writer == TO_DRIVE && atomic_load(&to_drive))
		xsdk_log_write("%.*s", (int)bytes, text);
}

static uint32_t writes(void *which)
{
	const int writer = (int)(intptr_t)which;
	uint32_t at = 0, told = 0;
	bool last = false;

	for (;;)
	{
		const uint32_t missed = atomic_load(&lost), newest = atomic_load(&next_line);

		last = atomic_load(&over);
		if (newest - at > LINES)
			at = newest - LINES;
		for (; atomic_load_explicit(&lines[at % LINES].is, memory_order_acquire) == at + 1; at++, atomic_store_explicit(&written[writer], at, memory_order_release))
			write_line(writer, lines[at % LINES].text, lines[at % LINES].bytes);
		if (missed != told)
		{
			char line[60];

			write_line(writer, line, (uint32_t)snprintf(line, sizeof line, "behind: %u lines had no room", (unsigned)(missed - told)));
			told = missed;
		}
		if (last)
			break;
		xsdk_thread_sleep(LOOK_MS);
	}
	atomic_store(&gone[writer], true);
	return 0;
}

void say_begins(void)
{
	aide(writes, (void *)TO_DRIVE, 5, 1, 64 * 1024);
}

void say_ends(void)
{
	int tries;

	atomic_store(&over, true);
	for (tries = 0; tries < 200 && !(atomic_load(&gone[TO_DRIVE]) && atomic_load(&gone[FIRST_WRITER])); tries++)
		xsdk_thread_sleep(10);
}

void behind_not_there(const char *name)
{
	static _Atomic(const char *) said[512];
	char line[120];
	int i;

	for (i = 0; i < 512; i++)
	{
		const char *none = NULL;

		if (atomic_load(&said[i]) == name)
			return;
		if (atomic_compare_exchange_strong(&said[i], &none, name))
			break;
		if (none == name)
			return;
	}
	behind_say(line, (uint32_t)snprintf(line, sizeof line, "NOT THERE YET, and called: %s", name));
}
