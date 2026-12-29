/*
VEC_SWITCH.H

Halo 360 FPS (2026-12-28): hand-written versions of the game's hottest functions for the 360's vector unit, beside the
game's own (vec_*.c), with the same results to the last bit, and the switch that says which one runs:

  HALO_XENON_VEC=<names>     which groups of functions have their new version: "bounds", "pose", "boxes", with commas, or "all"; without
                             it, none: the game's own functions everywhere. Inside the Xbox's own system it is set to "all" at the start
                             (xbox360/start/xenon_main.c)

Where a vector version stands beside the game's function, vec_asked says whether there is anything but the game's own to do, and
vec_running which of the two runs.
*/
#ifndef __VEC_SWITCH_H
#define __VEC_SWITCH_H

/* the groups, each switched as one */
enum
{
	VEC_BOUNDS,       /* collision's two walks over a cluster's objects: which ones a ray or a ball passes by (vec_bounds.c) */
	VEC_POSE,         /* an animation's frame made orientations, and an aiming pose (vec_pose.c) */
	VEC_BOXES,        /* the walk down the level's tree for what a light or a shadow falls on (vec_boxes.c) */
	VEC_KINDS
};

/* what is counted, each function by itself */
enum
{
	VEC_RAY,            /* bounds: vector_test_objects */
	VEC_BALL,           /* bounds: collision_get_features_in_sphere's objects */
	VEC_FRAME,          /* pose: animation_get_node_orientations */
	VEC_AIM,            /* pose: aiming_screen_apply */
	VEC_SURFACES,       /* boxes: structure_visibility_build_surfaces */
	VEC_WHOLE_TICK,     /* and beside them the whole game_tick */
	VEC_WHOLE_PICTURE,  /* and the whole render_frame */
	VEC_COUNTS
};

/* bit k: group k's vector versions run now */
extern unsigned vec_on;

/* -1 until the settings are read */
extern int vec_ready;
void vec_setup(void);

static __inline__ __attribute__((always_inline)) int vec_asked(int kind)
{
	if (vec_ready < 0)
		vec_setup();
	return (vec_on >> kind) & 1;
}

/* (nothing is timed, counted or compared: what the vector versions' callers say of that goes nowhere) */
#define vec_time() 0u
#define vec_note(function, inside, items, left, differ) ((void)(inside), (void)(items), (void)(left), (void)(differ))

static __inline__ __attribute__((always_inline)) int vec_running(int kind)
{
	return (vec_on >> kind) & 1;
}

#endif
