/*
FLIP_OWN.H

Halo 360 FPS (2026-12-14, second form): the arithmetic of the early flip (xgpu.c, HALO_XENON_FLIP_OWN), apart so that
the Mac's tests run the same lines the console does.

The display takes a new screen address at the start of its next vertical blank, wherever in the picture it was written
(flip control 0: xgpu.c; the line and the refresh are measured at the start since
2026-12-15, display_timing.h). So the address of a finished picture can be written the
moment the GPU is seen done, by whichever wait or draw of the drawing layer's thread sees it, and nothing waits for the
GPU or the blank to do it.
*/
#ifndef FLIP_OWN_H
#define FLIP_OWN_H

#include <stdint.h>

#include "display_timing.h"

/* When the display took (or takes) an address written at `asked_at`, with the display at line `line` then: at its
next take line (display_timing.h, measured), or at once when written in the blank past it, whichever the display was seen to
do at the start (blank_waits) */
static inline uint64_t flip_taken_at(uint64_t asked_at, uint32_t line, const struct display_timing *timing)
{
	uint64_t after_take = display_until_wrap(timing, timing->take_line);

	if (line >= timing->lines)
		return asked_at + timing->refresh;
	if (line < timing->take_line)
		return asked_at + display_until_wrap(timing, line) - after_take;
	return asked_at + (timing->blank_waits ? display_until_wrap(timing, line) + timing->refresh - after_take : 0);
}

/* The display's word that it has taken an address (its pending bit, low) is believed only once the take is due: now and then a
read of a display register comes back wrong, and a wait makes thousands of them (halo_dd16 to dd28: up to 270 of 818 pictures
in ten seconds were believed taken while the one before was still on the screen, and the next was copied over it; with each
value read twice, halo_dd29, up to 188 of 758). Two lines' time is allowed for the line read and the clock */
static inline int flip_take_due(uint64_t now, uint64_t asked_at, uint32_t line, const struct display_timing *timing)
{
	return !timing->refresh || now + 2 * timing->refresh / timing->lines >= flip_taken_at(asked_at, line, timing);
}

/* So a picture given to the display in the blank that has just taken another replaces it before a line of it was shown:
a frame made for nothing, and the frames after it run ahead of the display. Whether an address written now would be taken in
the same blank as the last one, taken at `last_taken`: then it is to be written after the blank. By the clock, not by the
line, which can be read wrong as well; a line's time more for the clock */
static inline int flip_same_blank(uint64_t now, uint64_t last_taken, const struct display_timing *timing)
{
	return timing->refresh && now - last_taken < display_until_wrap(timing, timing->take_line - 1);
}

/* the picture resolved last may be given to the display now: it waits for none (`ready`), none is given and not yet
taken (`asked`), and the GPU has written back the frame number it was kicked with */
static inline int flip_may_ask(int ready, int asked, uint32_t written_back, uint32_t frame_number)
{
	return ready && !asked && written_back == frame_number;
}

#endif
