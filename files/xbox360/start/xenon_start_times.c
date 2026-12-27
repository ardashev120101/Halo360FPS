/*
XENON_START_TIMES.C: see xenon_start_times.h.
*/
#include <stdio.h>

#include "xenon_start_times.h"

#define TICKS_A_MILLISECOND 49875u
#define STEPS 16

static struct
{
	const char *name;
	unsigned int ticks;
} steps[STEPS];
static int count;
static unsigned int before;

void xenon_start_step(const char *name)
{
	unsigned int now;

	__asm__ volatile("mftbl %0" : "=r"(now));
	if (count < STEPS)
	{
		steps[count].name = name;
		steps[count++].ticks = now - before;
	}
	before = now;
}

void xenon_start_told(void)
{
	char text[600];
	int index, at = 0;
	unsigned int sum = 0;

	/* (the first only began the clock) */
	for (index = 1; index < count && at < (int)sizeof(text) - 60; index++)
	{
		sum += steps[index].ticks;
		at += sprintf(text + at, "%s %s %u", index > 1 ? "," : "", steps[index].name, steps[index].ticks / TICKS_A_MILLISECOND);
	}
	text[at] = 0;
	printf("halo: the start: %u ms from the program's first line to the game's:%s\n", sum / TICKS_A_MILLISECOND, text);
}
