/*
TICK_SLOWEST.C: see tick_slowest.h.
*/
#include <stdio.h>
#include <string.h>

#include "cseries.h"
#include "tag_files/tag_files.h"
#include "job_sched.h"
#include "tick_slowest.h"

long game_time_get(void);
void platform_log(char const *format, ...);

/* (over the usual by this much a phase gets its line: about what is left of a heavy picture's two refreshes, so that one
takes a refresh from the display. And no more lines than this in ten seconds, the rest are counted) */
#define OVER_US 5000.0
#define LINES 8
#define WINDOW_TICKS 300

static const char *const names[NUMBER_OF_SLOWEST_STEPS] = { "clusters", "decals", "list", "jobs", "clear", "nodes", "re-link",
	"time slice", "slots", "damage", "garbage queue", "AI notices", "AI speech", "hits", "bounds", "riders", "lines", "new",
	"deleted", "rest", "garbage" };

static struct { double us, longest_us; long items, longest_definition; } steps[NUMBER_OF_SLOWEST_STEPS];
static double began, last;                 /* (0: no phase is being measured) */
static double usual_us;
static double all_us_of[NUMBER_OF_SLOWEST_STEPS];     /* since the last line of averages */
static long window_tick, lines, more, phases;

void tick_slowest_begin(void)
{
	memset(steps, 0, sizeof(steps));
	began = last = job_sched_now_us();
}

static double lap(int step)
{
	const double now = job_sched_now_us(), took = now - last;

	last = now;
	steps[step].us += took;
	return took;
}

void tick_slowest_lap(int step)
{
	if (began > 0.0)
		lap(step);
}

void tick_slowest_item(int step, long definition_index)
{
	double took;

	if (began <= 0.0)
		return;
	took = lap(step);
	steps[step].items++;
	if (took > steps[step].longest_us)
		steps[step].longest_us = took, steps[step].longest_definition = definition_index;
}

static void line(double all_us)
{
	char text[700];
	int step, at = 0;

	for (step = 0; step < NUMBER_OF_SLOWEST_STEPS && at < (int)sizeof(text) - 160; step++)
	{
		if (steps[step].us < 100.0)
			continue;
		at += snprintf(text + at, sizeof(text) - (size_t)at, "; %s %.2f", names[step], steps[step].us / 1000.0);
		if (steps[step].items)
			at += snprintf(text + at, sizeof(text) - (size_t)at, " in %ld, the longest %.2f %.80s", steps[step].items,
				steps[step].longest_us / 1000.0, steps[step].longest_definition == NONE ? "?" :
				tag_get_name(steps[step].longest_definition));
	}
	platform_log("tick: slow objects phase at tick %ld: %.1f ms (usually %.1f)%s", game_time_get(), all_us / 1000.0,
		usual_us / 1000.0, at ? text : "");
}

/* what the phase was made of on average since the last such line */
static void averages(void)
{
	char text[500];
	int step, at = 0;

	for (step = 0; step < NUMBER_OF_SLOWEST_STEPS && at < (int)sizeof(text) - 40; step++)
		if (all_us_of[step] >= 10.0 * phases)
			at += snprintf(text + at, sizeof(text) - (size_t)at, "%s %s %.0f", at ? "," : "", names[step], all_us_of[step] / phases);
	if (at)
		platform_log("tick: the objects phase, us a tick over %ld ticks:%s", phases, text);
	memset(all_us_of, 0, sizeof(all_us_of));
	phases = 0;
}

void tick_slowest_end(void)
{
	const double all_us = job_sched_now_us() - began;
	const long tick = game_time_get();
	int step;

	if (began <= 0.0)
		return;
	began = 0.0;
	/* (the console's clock goes round every 86 seconds: a phase across that counts nothing) */
	if (all_us < 0.0 || all_us > 1e7)
		return;
	if (tick < window_tick || tick - window_tick >= WINDOW_TICKS)
	{
		if (more)
			platform_log("tick: %ld more slow objects phases since tick %ld", more, window_tick);
		if (phases)
			averages();
		window_tick = tick;
		lines = more = 0;
	}
	for (step = 0; step < NUMBER_OF_SLOWEST_STEPS; step++)
		all_us_of[step] += steps[step].us;
	phases++;
	if (usual_us > 0.0 && all_us > usual_us + OVER_US)
	{
		if (lines++ < LINES)
			line(all_us);
		else
			more++;
	}
	/* (a running mean over some two seconds; a slow one counts as far as the line goes) */
	usual_us = usual_us <= 0.0 ? all_us : usual_us + ((all_us > usual_us + OVER_US ? usual_us + OVER_US : all_us) - usual_us) / 64.0;
}
