/*
DRAW_PARTS.H

Halo 360 FPS (2026-12-21): a window's drawing recorded by several threads. A part
is a drawing pass of render_window, or a slice of one: a function and a run of its items. Parts are blocks of the frame's
graph (job_sched.h); any thread records any part, into a list of its own. The game's thread says where each part's
commands go in the frame, so the picture does not depend on the threads.

What a part may count on:
  - it begins with what the drawing code keeps (the Direct3D state, the rasterizer's caches, the window) as the game's thread
    had it when it called draw_parts_begin. Not as the pass before it left things: what a pass needs, it sets. (Checked:
    HALO_XENON_DIRECT_CHECK=1) What a recorder only remembers to save work it finds empty (xenon_recorder_forget). Every
    RECORDER_LOCAL variable (draw_recorder.h) is copied or forgotten, or has its reason
  - what lights_preprocess_scene, render_objects_prepare and structure_render_preprocess made is there, and stays (the first
    kinds: what the first and the last of the three made; they are recorded while the second is at work. The kinds beside the
    window, DRAW_PARTS_BESIDE: nothing of it, for they go out before any of the three begins: they have the camera and what the
    step left)
  - nothing another part writes: no part reads another's
What it must not do: anything the game's thread owns (the display, the sound, a texture's loading; a texture that is not
there yet is noted, draw_reads.h, and drawn from the next frame on).

The game's thread, in render_window:
    if (draw_parts_begin())           there is room, and more than one thread
    {
        draw_part_add(...)            for the kinds that wait for nothing this window makes (DRAW_PARTS_BESIDE):
        draw_parts_hand_out_beside(); recorded while this thread prepares what all the others read
        draw_part_add(...)            for the kinds that come first in the picture (DRAW_PARTS_FIRST)
        draw_parts_hand_out_first();
        draw_parts_place(kind)        and they get their place at once: the graphics chip begins on them while this thread
        draw_parts_show();            prepares what the others read
        draw_part_add(...)            for every other pass and slice, in the frame's order
        draw_parts_hand_out();        those the transparent queue waits for (DRAW_PARTS_QUEUE)
    }
    ...
    if (!draw_parts_place(kind))      the passes in their order: the kind's parts go here,
        the pass, on this thread;     or the pass is drawn as it always was
    ...
    draw_parts_hand_out();            the others, after the particles' blocks: the threads take what was handed out first,
                                      and the picture's end waits for the queue, not for these
    draw_parts_wait(kinds)            before what reads what those parts made (the transparent queue)
    draw_part_add(...); draw_parts_hand_out();    parts that could not be handed out before that (the queue's slices)
    draw_parts_end();                 every part done and placed, before the window ends
Elsewhere than on the console draw_parts_begin is 0.
*/
#ifndef __DRAW_PARTS_H
#define __DRAW_PARTS_H

enum
{
	_draw_part_sky = 0,
	_draw_part_first_person,        /* the weapon in the player's hands: before all else (the stencil keeps its pixels) */
	_draw_part_objects,
	_draw_part_lightmaps,
	_draw_part_lens_tests,          /* the light flares' visibility tests, counted in the depth of all that is before them */
	_draw_part_shadows,
	_draw_part_lights_diffuse,
	_draw_part_decals_light,
	_draw_part_decals_alpha_tested,
	_draw_part_structure_diffuse,
	_draw_part_decals_primary,
	_draw_part_decals_secondary,
	_draw_part_lights_specular,
	_draw_part_structure_specular,
	_draw_part_structure_transparent,
	_draw_part_fog,
	/* (handed out later in the window, once the transparent queue is filled and sorted: a second draw_parts_hand_out) */
	_draw_part_transparent,
	_draw_part_lens_flares,         /* (with it, for the tests are done by then: it reads what they made) */
	/* the HUD, the last thing in the window but the menus, and the first to be handed out (DRAW_PARTS_BESIDE). It is the only one that
	draws letters or keeps something from one picture to the next (a score that fades): what it changes is its own, and a part that is
	recorded again must not count twice (draw_part_again). The game's thread draws letters only once it is done (draw_parts_wait) */
	_draw_part_interface,
	NUMBER_OF_DRAW_PART_KINDS
};
/* the kinds whose parts put groups in the transparent queue, and the flares' tests: what is handed out later reads both */
#define DRAW_PARTS_QUEUE (1ul << _draw_part_first_person | 1ul << _draw_part_objects | 1ul << _draw_part_structure_transparent | \
	1ul << _draw_part_lens_tests)
/* the kinds that come first in the picture: recorded before all others, so that the graphics chip can begin on them */
#define DRAW_PARTS_FIRST (1ul << _draw_part_first_person | 1ul << _draw_part_lightmaps)
/* the kinds that read the camera and what the step left, and nothing that this window makes: they go out before anything else is prepared,
when the other threads have nothing to do yet, and their place may be the window's last (the HUD: 1.2 ms a window. Handed out with the
others it was begun last of all, and the game's thread stood as long for it as it had drawn it itself: four players, 2026-12-23) */
#define DRAW_PARTS_BESIDE (1ul << _draw_part_interface)

typedef void (*draw_part_proc)(long first, long count);

/* What each item of a pass took the last time it was drawn, by a number of its own (an object's, a cluster's): the next
window's slices are cut by it. Written by whichever thread drew the item, and only when it has changed by a quarter or
more, so that threads do not pass the same lines to and fro. 64 ns a unit; an item never drawn counts as 4 us */
#define DRAW_PART_COSTS 2048
struct draw_part_costs { unsigned short units[DRAW_PART_COSTS]; };

static __inline__ unsigned int draw_part_cost(struct draw_part_costs const *costs, long item)
{
	const unsigned int units = costs->units[item & (DRAW_PART_COSTS - 1)];

	return units ? units << 6 : 4096u;
}

static __inline__ void draw_part_cost_note(struct draw_part_costs *costs, long item, unsigned long ns)
{
	unsigned short *const place = &costs->units[item & (DRAW_PART_COSTS - 1)];
	const unsigned long units = ns >> 6 > 65535ul ? 65535ul : ns >> 6 ? ns >> 6 : 1ul;

	if (units > *place + (*place >> 2) || units + (*place >> 2) < *place)
		*place = (unsigned short)units;
}

#ifdef HALO_XENON
int draw_parts_begin(void);
/* items first to first + count - 1 of the kind's pass, recorded by proc; how long that is expected to take */
void draw_part_add(int kind, draw_part_proc proc, long first, long count, unsigned long cost_ns);
/* count items cut into parts of about the same time, from what each is expected to take */
void draw_parts_cut(int kind, draw_part_proc proc, const unsigned int *cost_ns, int count);
void draw_parts_hand_out_beside(void);
void draw_parts_hand_out_first(void);
/* the next lot of those added since: the transparent queue's, the others, the later ones, a call each */
void draw_parts_hand_out(void);
/* whether the last window was drawn in parts */
int draw_parts_used(void);
int draw_parts_place(int kind);
/* the parts that have their place, and what this thread drew between them, can go to the graphics chip as they get done,
though this thread now does something else for a while (else they go at the next wait) */
void draw_parts_show(void);
void draw_parts_wait(unsigned long kinds);
void draw_parts_end(void);
/* (xenon_d3d_direct.inl, before the frame's list is handed over) every part handed out is done. 0: this thread records
one of them itself */
int draw_parts_finish(void);
/* (xenon_d3d_direct.inl, before the rings are emptied in the middle of a window) whether a part is recorded, or being recorded, whose
place in the picture has not come yet: what it wrote lies in the rings and cannot be handed over */
int draw_parts_without_place(void);

/* The drawing needs a texture the cache does not hold (xbox_texture_cache.c). 1: this is the game's thread, and nobody
else reads the cache now (it has waited for the parts and the particles' blocks): it may load it. 0: this thread records a
part: the default is drawn for now, and the game's thread records the part again at the window's end (draw_parts_end), when
it may load; what is on the screen never shows the default */
int draw_parts_may_load(void);
/* whether this thread records a part again: what it puts in the transparent queue and the fog screen's list is there */
int draw_part_again(void);
/* this piece has met a texture that is not loaded yet: it is recorded again, and what it records now is thrown away */
int draw_part_missed(void);

/* where what this thread draws now stands in the window, as one thread would draw it: a number that is larger for what comes later. The parts by their
kind and their run of items; what the game's thread draws between them, after the kinds it has placed so far */
unsigned long draw_parts_order(void);

/* whether a part may be being recorded now (by any thread) */
int draw_parts_out(void);
/* whether this thread records a part now; and whether it does so beside the game's thread */
int draw_part_now(void);
int draw_part_beside(void);
/* how long the kind's parts took in the last window that had them, in all; how long a part should be */
unsigned long draw_parts_kind_ns(int kind);
unsigned int draw_parts_target_ns(void);
/* the clock parts are measured with, in nanoseconds */
unsigned long draw_parts_now_ns(void);
/* a line of counts every ten seconds (the frame's end) */
void draw_parts_line(void);
/* (xenon_d3d_direct.inl, a measurement switch) this thread begins to draw the pass of that name: the GPU's time on it goes
to the log */
void xenon_d3d_pass(const char *name);
int xenon_d3d_pass_level(void);
#else
#define draw_parts_begin() 0
#define draw_part_add(kind, proc, first, count, cost_ns) ((void)0)
#define draw_parts_cut(kind, proc, cost_ns, count) ((void)0)
#define draw_parts_hand_out_beside() ((void)0)
#define draw_parts_hand_out() ((void)0)
#define draw_parts_used() 0
#define draw_parts_place(kind) 0
#define draw_parts_show() ((void)0)
#define draw_parts_wait(kinds) ((void)0)
#define draw_parts_end() ((void)0)
#define draw_parts_finish() 1
#define draw_parts_out() 0
#define draw_parts_order() 0ul
#define draw_parts_may_load() 1
#define draw_part_again() 0
#define draw_part_now() 0
#define draw_part_beside() 0
#define draw_parts_kind_ns(kind) 0ul
#define draw_parts_target_ns() 0u
#define draw_parts_now_ns() 0ul
#define draw_parts_line() ((void)0)
#endif

#endif
