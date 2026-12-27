/*
DISPLAY_TIMING.H

Halo 360 FPS (2026-12-15, branch gate-dynamic): the display's refresh, its lines and the line it takes a new screen
address at, measured on the console when the two screen buffers are set up (xgpu.c display_measure), instead of fixed
at 59.94 a second and 722 of 750 lines. So the early flip's take times (flip_own.h) and the present gate (OpenCE
xenon_present_gate.c, which reads xenon_gpu_refresh_ticks) follow the mode libxenon set: a 50 Hz display works.
Apart from xgpu.c so that the Mac's tests run the same
lines the console does.

How: the display's line counter (0x6530) is read in a loop. Each time it goes down the counter wrapped: a refresh
began. The time from the first wrap to the last over DISPLAY_MEASURE_WRAPS wraps is the refresh; the highest line read
plus one is the lines. Each wrap is timed to within one read (a few microseconds; a line is 22 us at 720p60), so the
intervals must agree to within two lines, and no two reads may be more than a line apart (or a wrap's time and the
highest line are not known), or the measure is refused.

The counter's lines are not all as long when the display chip stretches the picture over a screen of another size
(2026-12-24): it stands at 0 beside a black bar above the picture, counts the picture's 720
lines over however many the screen has for them, and then the screen's own. So in the same reads one of the picture's
lines is timed, and the time from its last to the wrap. The take line: the line read right after the
display is seen to take an address (xgpu.c writes the address it already shows, so nothing on the screen changes).
*/
#ifndef DISPLAY_TIMING_H
#define DISPLAY_TIMING_H

#include <stdint.h>

/* wraps timed: four intervals, each checked against the others. The picture has 720 lines on every screen; one is timed from DISPLAY_FROM_LINE to its end */
enum { DISPLAY_MEASURE_WRAPS = 5, DISPLAY_PICTURE_LINES = 720, DISPLAY_FROM_LINE = 120 };

struct display_timing
{
	uint64_t refresh;     /* ticks of the time base; 0: not measured */
	uint32_t lines;       /* the counter's lines a refresh (750 at 720p) */
	uint32_t take_line;   /* the line a new address is taken at (722 at 720p, measured 2026-12-04) */
	uint32_t blank_waits; /* 1: an address written in the blank, past that line, waits for the next one; 0: taken at once */
	uint64_t picture;     /* ticks from the picture's line DISPLAY_FROM_LINE to its end; 0: not timed, all lines are taken for alike */
	uint64_t below;       /* ticks from the picture's end to the wrap */
};

struct display_wraps
{
	uint64_t at[DISPLAY_MEASURE_WRAPS];
	uint64_t last_at, widest;   /* the last read; the longest time between two reads */
	unsigned int wraps;
	uint32_t last_line, most_line;
	int started;
	/* since the last wrap: when the picture's line DISPLAY_FROM_LINE and its end were read first; over the refreshes that had both */
	uint64_t from_at, end_at, picture, below;
	unsigned int pictures;
};

/* one read of the counter: `line` at `at` (ticks). Returns 1 once DISPLAY_MEASURE_WRAPS wraps are timed */
static inline int display_wraps_note(struct display_wraps *wraps, uint64_t at, uint32_t line)
{
	if (wraps->wraps >= DISPLAY_MEASURE_WRAPS)
		return 1;
	if (wraps->started && at - wraps->last_at > wraps->widest)
		wraps->widest = at - wraps->last_at;
	if (wraps->started && line < wraps->last_line)
	{
		wraps->at[wraps->wraps++] = at;
		if (wraps->from_at && wraps->end_at)
		{
			wraps->picture += wraps->end_at - wraps->from_at;
			wraps->below += at - wraps->end_at;
			wraps->pictures++;
		}
		wraps->from_at = wraps->end_at = 0;
	}
	if (wraps->wraps && !wraps->from_at && line >= DISPLAY_FROM_LINE)
		wraps->from_at = at;
	if (wraps->wraps && !wraps->end_at && line >= DISPLAY_PICTURE_LINES)
		wraps->end_at = at;
	wraps->started = 1;
	wraps->last_at = at;
	wraps->last_line = line;
	if (line > wraps->most_line)
		wraps->most_line = line;
	return wraps->wraps >= DISPLAY_MEASURE_WRAPS;
}

/* the refresh and the lines from the wraps; 0 if too few, reads more than a line apart, or the intervals disagree by
more than two lines */
static inline int display_timing_from_wraps(const struct display_wraps *wraps, struct display_timing *timing)
{
	uint64_t refresh, line_ticks, interval;
	unsigned int index;

	if (wraps->wraps < DISPLAY_MEASURE_WRAPS || wraps->most_line == 0)
		return 0;
	refresh = (wraps->at[DISPLAY_MEASURE_WRAPS - 1] - wraps->at[0]) / (DISPLAY_MEASURE_WRAPS - 1);
	line_ticks = refresh / (wraps->most_line + 1);
	if (wraps->widest > line_ticks)
		return 0;
	for (index = 1; index < DISPLAY_MEASURE_WRAPS; index++)
	{
		interval = wraps->at[index] - wraps->at[index - 1];
		if (interval > refresh + 2 * line_ticks || interval + 2 * line_ticks < refresh)
			return 0;
	}
	timing->refresh = refresh;
	timing->lines = wraps->most_line + 1;
	timing->blank_waits = 0;
	timing->picture = wraps->pictures ? wraps->picture / wraps->pictures : 0;
	timing->below = wraps->pictures ? wraps->below / wraps->pictures : 0;
	return 1;
}

/* ticks from the beginning of the counter's line `line` to the wrap */
static inline uint64_t display_until_wrap(const struct display_timing *timing, uint32_t line)
{
	if (line >= timing->lines)
		return 0;
	if (!timing->picture || timing->lines <= DISPLAY_PICTURE_LINES)
		return timing->refresh * (timing->lines - line) / timing->lines;
	return line >= DISPLAY_PICTURE_LINES ? timing->below * (timing->lines - line) / (timing->lines - DISPLAY_PICTURE_LINES) :
		timing->below + timing->picture * (DISPLAY_PICTURE_LINES - line) / (DISPLAY_PICTURE_LINES - DISPLAY_FROM_LINE);
}

/* one take seen at `line` (read right after the update bit cleared; `first`: the first of them). The takes must agree
to within a line (a read is a few microseconds late, a line 22 us), and the earlier line is kept, since a later read
only finds a later line. 0 if the line is not one of the display's, or the takes disagree */
static inline int display_take_note(struct display_timing *timing, uint32_t line, int first)
{
	if (line >= timing->lines)
		return 0;
	if (!first && (line > timing->take_line + 1 || line + 1 < timing->take_line))
		return 0;
	if (first || line < timing->take_line)
		timing->take_line = line;
	return 1;
}

#endif
