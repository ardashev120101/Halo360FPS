/* sys_slide: the guide blade sliding in from the screen's left edge and out again, the dimming behind it fading in
   and out in step (2026-12-16, after the Xbox 360 dashboard's guide at 00:10 of
   youtube.com/watch?v=AZYhri2tsM4: in over about 0.3 s, fast and then settling, the screen dimming with it).
   Plain C with the time given.

   Time-based: where the blade is depends only on the time since the button was let go (the moment the pad read saw it),
   not on how many frames were drawn, so it is the same at 30 and at 60 frames a second, and a late frame shows the blade
   where it should be by then.

   The power menu does not slide (its look is left as approved): it comes and goes at once, over the program's picture or,
   when the button was held with the blade open, in the blade's place. */
#ifndef SYS_SLIDE_H
#define SYS_SLIDE_H

#include <stdint.h>
#include "sys_draw.h"
#include "sys_menu.h"

#define SYS_SLIDE_IN_US 300000ull    /* all the way in */
#define SYS_SLIDE_OUT_US 200000ull   /* all the way out; a part of the way takes that part of the time */

struct sys_slide
{
	float from, to;        /* 0: out of sight, 1: in place */
	uint64_t start;        /* microseconds, the same clock as `now` */
	uint64_t length;       /* 0: at `to` already */
};

/* out of sight, still */
void sys_slide_start(struct sys_slide *slide);
/* The screen changed from `before` to `after` at `at`: the blade slides in when it opens from nothing and out when
   it closes to nothing, from wherever it is (a press while it slides out turns it back); anything with the power
   menu is at once. */
void sys_slide_screen(struct sys_slide *slide, enum sys_screen before, enum sys_screen after, uint64_t at);
/* how far in, 0 to 1, at `now` (eased: fast at first, settling at the end) */
float sys_slide_at(const struct sys_slide *slide, uint64_t now);
/* still moving at `now` */
int sys_slide_moving(const struct sys_slide *slide, uint64_t now);

/* what the vertex shader is given (shaders/sys.vert, vertex constant 0): shift is added to every x in clip space,
   opacity multiplies every opacity */
struct sys_motion { float shift, opacity, unused[2]; };

/* how far the blade's vertices reach from the screen's left edge, in clip space (the rightmost x + 1): what it moves
   by to be out of sight */
float sys_slide_reach(const struct sys_vertex *vertices, int count);
/* the menu (the vertices after the dimming): moved left by the share of `reach` not yet in */
struct sys_motion sys_slide_menu(float at, float reach);
/* the dimming: in place, as opaque as the blade is far in */
struct sys_motion sys_slide_dimming(float at);

#endif
