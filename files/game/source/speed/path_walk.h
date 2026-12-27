/*
PATH_WALK.H

Halo 360 FPS (2026-12-23): the walks over the level's surfaces that a search round a crowd makes by the thousand
(source/ai/path_obstacle_avoidance.c). path_walk.c says how, and why it comes to the same.
*/

#ifndef __PATH_WALK_H__
#define __PATH_WALK_H__
#pragma once

#include "ai/path_structure_bsp.h"

#define PATH_WALK_PLACES 64      /* surfaces kept for one search: a crowd stands on some dozens */

struct path_walk
{
	struct structure_bsp const *structure;
	boolean ignore_broken_surfaces;
	long surface_indices[PATH_WALK_PLACES];     /* which surface each place has; NONE */
	struct path_walk_surface *surfaces;         /* (in `room`, on whole lines) */
	unsigned char room[PATH_WALK_PLACES * 256 + 128];
};

/* for one search: nothing of the level may change meanwhile (glass broken by another job is seen by the next one) */
void path_walk_begin(
	struct path_walk *walk,
	struct structure_bsp const *structure,
	boolean ignore_broken_surfaces);

/* as structure_test_ray2d, to the last bit */
boolean path_walk_ray2d(
	struct path_walk *walk,
	real_point2d const *point,
	long surface_index,
	real_vector2d const *direction,
	real distance,
	struct structure_test_ray2d_result *result);

#endif // __PATH_WALK_H__
