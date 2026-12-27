/*
COLLISION_USAGE.H

header included in hcex build.
*/

#ifndef __COLLISION_USAGE_H
#define __COLLISION_USAGE_H
#pragma once

#include "cseries/cseries.h"
#include <xtl.h>

/* ---------- constants */

enum
{
	_collision_user_unknown,
	_collision_user_ai_look,
	_collision_user_ai_lineofsight,
	_collision_user_ai_comms,
	_collision_user_ai_lineoffire,
	_collision_user_ai_melee,
	_collision_user_aim_assist,
	_collision_user_bipeds,
	_collision_user_melee,
	_collision_user_decals,
	_collision_user_area_damage,
	_collision_user_items,
	_collision_user_observer,
	_collision_user_point_physics,
	_collision_user_projectiles,
	_collision_user_structure_lighting,
	_collision_user_sounds,
	_collision_user_vehicles,
	_collision_user_limp_body_physics,
	_collision_user_objects,
	_collision_user_ui,
	_collision_user_debugging,
	NUMBER_OF_COLLISION_USER_TYPES,
};

enum
{
	_collision_function_vector_structure,
	_collision_function_vector_objects,
	_collision_function_vector_bounds_object,
	_collision_function_vector_intersect_model,
	_collision_function_vector_intersect_bsp_object,
	_collision_function_vector_intersect_bsp_structure,
	_collision_function_sphere_intersect_bsp_object,
	_collision_function_sphere_intersect_bsp_structure,
	NUMBER_OF_COLLISION_FUNCTION_TYPES,
};

enum
{
	MAXIMUM_COLLISION_USER_STACK_DEPTH = 32,
};

/* ---------- macros */

/* ---------- structures */

/* ---------- prototypes/COLLISION_USAGE.C */

void collision_log_initialize(
	void);
void collision_log_enable(
	boolean enable);
void collision_log_render(
	void);
void collision_log_start_time(
	LARGE_INTEGER *start_time);
void collision_log_end_time(
	short collision_function,
	__int64 end_time);
void collision_log_usage(
	short collision_function);
void collision_log_display(
	char *buffer);
void collision_log_begin_period(
	short time_period);
void collision_log_continue_period(
	short time_period);
void collision_log_end_period(
	void);
/* port (Halo 360 FPS): whether the calling side is in a period */
boolean collision_log_in_period(
	void);

/* ---------- globals */

/* port (Halo 360 FPS, piece 5): the stack of collision users is kept twice, the game's thread's and the
drawing's side's (halo_draw_side, game/source/drawing/render_interpolation.c). The drawing pushes users
too (rasterizer.c's lens flares, the HUD's nav points and its own tests) while the step's users push
theirs; on one stack two threads lose each other's pushes and the depth asserts halt. The two old names
are the calling side's stack, so every user's push and pop stays as it was. */
struct collision_user_stack
{
	short depth;
	short users[MAXIMUM_COLLISION_USER_STACK_DEPTH];
} __attribute__((aligned(128)));
extern struct collision_user_stack collision_user_stacks[HALO_SIDES];
/* (Halo 360 FPS bus: one a side, the bus's workers too, halo_side) */
#define global_current_collision_user_depth (collision_user_stacks[halo_side_of(4)].depth)
#define global_current_collision_users (collision_user_stacks[halo_side_of(4)].users)

/* ---------- public code */

#endif // __COLLISION_USAGE_H
