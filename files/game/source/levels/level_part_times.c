/*
LEVEL_PART_TIMES.C: see level_part_times.h.
*/

#define _POSIX_C_SOURCE 200112L   /* (clock_gettime, which the Mac build's strict ANSI mode hides in time.h) */
#include <stdio.h>
#include <time.h>

#include "cseries.h"
#include "level_part_times.h"

void platform_log(char const *format, ...);

enum { STEPS = 32 };
static struct { char const *step; unsigned long us; } steps[STEPS];
static int step_count;
static unsigned long long last_us;

static unsigned long long now_us(void)
{
	struct timespec now;

	clock_gettime(CLOCK_MONOTONIC, &now);
	return (unsigned long long)now.tv_sec * 1000000ull + (unsigned long long)now.tv_nsec / 1000ull;
}

void level_part_times_begin(void)
{
	step_count = 0;
	last_us = now_us();
}

void level_part_times_mark(char const *step)
{
	unsigned long long now = now_us();

	if (step_count < STEPS)
	{
		steps[step_count].step = step;
		steps[step_count++].us = (unsigned long)(now - last_us);
	}
	last_us = now;
}

void level_part_times_end(short structure_bsp_index)
{
	char text[400];
	int at = 0, step;
	unsigned long total = 0;

	for (step = 0; step < step_count; step++)
		total += steps[step].us;
	/* (what took no time to speak of is left out) */
	for (step = 0; step < step_count && at < (int)sizeof(text) - 40; step++)
		if (steps[step].us >= 100)
			at += snprintf(text + at, sizeof(text) - at, "%s%s %.1f", at ? ", " : "", steps[step].step, steps[step].us / 1000.0);
	platform_log("level part %d: %.0f ms: %s", (int)structure_bsp_index, total / 1000.0, at ? text : "");
}
