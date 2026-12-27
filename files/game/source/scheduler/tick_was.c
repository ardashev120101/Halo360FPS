/*
TICK_WAS.C: see tick_was.h.
*/

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "cseries.h"
#include "tick_was.h"

void platform_log(char const *format, ...);
int tick_job_place(void);
int tick_job_semantics(void);
int tick_beside_first(int place);

/* so many notes of one kind in a phase: as many as there can be groups of doors and lifts (devices.c), whose lifts all move in a level's first step (69 of them in The Silent Cartographer, 73 in
The Library, 2026-12-24: there was room for 64), and far more than a level has soldiers, who all look for the floor under somebody in one step. A look goes through those there are */
#define NOTES 1024

struct was_note
{
	long key, was;
	int place;                          /* whose job */
	volatile unsigned int phase;        /* the phase's number, written last: only then is it a note */
};
static struct was_note *notes[NUMBER_OF_TICK_WAS];
volatile int tick_was_taken[NUMBER_OF_TICK_WAS] __attribute__((aligned(128)));
static unsigned int phase_number;
static int notes_on = -1;
static unsigned long noted[NUMBER_OF_TICK_WAS], told[NUMBER_OF_TICK_WAS];

void tick_was_phase(int begins)
{
	int what;

	if (notes_on < 0)
	{
		/* (on the heap: the console's program has little room) */
		struct was_note *room = calloc(NUMBER_OF_TICK_WAS * NOTES, sizeof(*room));

		notes_on = room && !(getenv("HALO_XENON_TICK_WAS") && getenv("HALO_XENON_TICK_WAS")[0] == '0');
		if (!room)
			platform_log("tick jobs: FAULT: no room for what was when a phase begins: the jobs read each other's words as they are");
		for (what = 0; what < NUMBER_OF_TICK_WAS && room; what++)
			notes[what] = room + what * NOTES;
	}
	for (what = 0; what < NUMBER_OF_TICK_WAS; what++)
	{
		noted[what] += (unsigned long)tick_was_taken[what];
		if (tick_was_taken[what] > NOTES)
		{
			static int said;

			if (!said++)
				platform_log("tick jobs: FAULT: %d words of kind %d changed in one phase, with room for %d: jobs have read the others as they were at that moment",
					tick_was_taken[what], what, NOTES);
		}
		tick_was_taken[what] = 0;
	}
	if (begins)
		phase_number++;
}

void tick_was_note(int what, long key, long was)
{
	const int place = tick_job_place();
	struct was_note *note;
	int at;

	if (place < 0 || notes_on <= 0 || !tick_job_semantics())
		return;
	at = __sync_fetch_and_add(&tick_was_taken[what], 1);
	if (at >= NOTES)
		return;
	note = &notes[what][at];
	note->key = key;
	note->was = was;
	note->place = place;
	__atomic_store_n(&note->phase, phase_number, __ATOMIC_RELEASE);
	/* (seen before the word's change is) */
	__atomic_thread_fence(__ATOMIC_RELEASE);
}

long tick_was(int what, long key, long now)
{
	const int place = tick_job_place(), taken = tick_was_taken[what], most = taken < NOTES ? taken : NOTES;
	int at;

	/* (what the word held was read before this: whoever has seen the change sees its note) */
	__atomic_thread_fence(__ATOMIC_ACQUIRE);
	for (at = 0; at < most; at++)
	{
		struct was_note const *note = &notes[what][at];

		if (__atomic_load_n(&note->phase, __ATOMIC_ACQUIRE) != phase_number || note->key != key)
			continue;
		/* (one's own: the same job's, or that of those who have their turns in one job, tick_beside.c) */
		if (place >= 0 && (note->place == place || tick_beside_first(note->place) == tick_beside_first(place)))
			return now;
		__sync_fetch_and_add(&told[what], 1);
		return note->was;
	}
	return now;
}

void tick_was_line(void)
{
	static const char *const names[NUMBER_OF_TICK_WAS] = { "crouching", "visible", "hidden", "seated", "on somebody", "doors", "floor", "at rest", "dead", "shieldless", "parts" };
	char text[300];
	int what, length = 0;

	for (what = 0; what < NUMBER_OF_TICK_WAS && length < (int)sizeof(text) - 40; what++)
		if (noted[what])
			length += snprintf(text + length, sizeof(text) - length, " %s %lu/%lu", names[what], noted[what], told[what]);
	if (length)
		platform_log("tick jobs: words changed that other jobs read, and so often one was told what it was when the phase began:%s", text);
	memset(noted, 0, sizeof(noted));
	memset(told, 0, sizeof(told));
}
