/* begin.c: the program as the system starts it: its log, its clerk, and then ours on a thread of its own, on hardware thread 0. */
#include <stdatomic.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "xbox360/behind.h"
#include "xsdk/log.h"

/* our side's beginning (xbox360/start/xenon_main.c in the game's tree), and into it (doors.py) */
extern void xenon_ours_begins(void *);
enum { FIRST_STACK = 2 * 1024 * 1024 };   /* as on libxenon: three times the deepest way down that the finished program has */

static _Atomic bool ended;

int main(void)
{
	say_begins();
	faults_are_ours();
	clerk_begins();
	if (behind_thread(0, xenon_ours_begins, NULL, FIRST_STACK))
		behind_say("behind: our first thread could not be made", 43);
	else
		while (!atomic_load(&ended))
			xsdk_thread_sleep(20);
	xsdk_thread_sleep(50);   /* (what the thread that asked for the end still does) */
	clerk_ends();
	sound_ends();
	/* (the chip stays ours: whoever comes next sets it up for himself, as after both of the first plays on 2026-12-25. Given back with our registers in it the kit's own probe froze on the way to Aurora: libraries/xsdk/docs/
	HARDWARE.md, "The console froze when Aurora came back". The display's own numbers the kit puts back at its end, which comes after this) */
	say_ends();
	return 0;
}

void behind_leave(uint32_t code)
{
	char line[60];

	behind_say(line, (uint32_t)snprintf(line, sizeof line, "behind: the end was asked for, %u", (unsigned)code));
	atomic_store(&ended, true);
	for (;;)
		xsdk_thread_sleep(1000);
}
