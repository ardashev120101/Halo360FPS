/*
DRAW_VIEW.C

Halo 360 FPS (2026-12-16): the cameras' copy of draw_view.h. The copy is taken and forgotten by the game's thread
with no job of the pass out (before the graph starts, after its join); a job reads it while it is out.
*/
#define DRAW_VIEW_NO_MACROS
#include <stddef.h>
#include <stdlib.h>
#include <string.h>

#include "cseries/cseries.h"
#include "render/render.h"
#include "rasterizer/rasterizer.h"
#include "draw_view.h"
#include "scheduler/job_sched.h"
#include "draw_parts.h"

#define HEAD_BYTES offsetof(struct render_globals, visible_cluster_flags)

/* (render's head only, on the heap: the whole structure is over 700 KB, past what the console's program may hold, and
the pass's files read only its head) */
static struct
{
	int taken;
	struct render_globals *render;
	struct rasterizer_window_begin_parameters window;
} view;

/* (a block of the pass: a block of the frame's graph, draw-blocks bit 0x4. Not a part of the picture, which is one as well: it has the window as the game's
thread had it, in its recorder's own storage (draw_parts.h), and may still be recorded when the game's thread lets this copy go: the HUD, 2026-12-23) */
static int on_a_job(void)
{
	return job_sched_current_block() != NULL && !draw_part_now();
}

struct render_globals *draw_view_render(void)
{
	return view.taken && on_a_job() ? view.render : &render;
}

struct rasterizer_window_begin_parameters *draw_view_window(void)
{
	return view.taken && on_a_job() ? &view.window : &global_window_parameters;
}

void draw_view_take(int take)
{
	if (take && !view.render)
		view.render = malloc(HEAD_BYTES);
	if (take && !view.render)
		take = 0;   /* (no room: the jobs read the real ones, as the single thread would at their place) */
	if (take)
	{
		memcpy(view.render, &render, HEAD_BYTES);
		memcpy(&view.window, &global_window_parameters, sizeof(view.window));
	}
	view.taken = take;
}

static long differing(const void *a, const void *b, size_t bytes, long base, long *where)
{
	const unsigned char *x = a, *y = b;
	long count = 0;
	size_t index;

	for (index = 0; index < bytes; index++)
		if (x[index] != y[index] && count++ == 0 && *where < 0)
			*where = base + (long)index;
	return count;
}

long draw_view_compare(long *where)
{
	*where = -1;
	if (!view.taken)
		return 0;
	return differing(view.render, &render, HEAD_BYTES, 0, where) +
		differing(&view.window, &global_window_parameters, sizeof(view.window), 100000, where);
}
