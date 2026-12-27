/*
BSP3D.H

header included in hcex build.
*/

#ifndef __BSP3D_H
#define __BSP3D_H
#pragma once


/* ---------- headers */

#include "tag_files/tag_groups.h"
#include "math/real_math.h"

/* ---------- constants */

enum
{
	/* port: how many nodes deep a walk of a bsp3d (from the map) goes
	before it stops: the engine's MAXIMUM_BSP3D_DEPTH (the plane stacks of
	collision_bsp.c, the path render_debug_bsp prints), where the retail
	bsps are at most 66 deep. A cycle of nodes would never end */
	MAXIMUM_BSP3D_TRAVERSAL_DEPTH = 128,
};

/* ---------- macros */

/* ---------- structures */

struct bsp3d
{
	struct tag_block nodes;
	struct tag_block planes;
};

struct bsp3d_node
{
	long plane_designator;
	long children[2];
};

typedef char bsp3d_node_size_check[
	sizeof(struct bsp3d_node) == 0xC ? 1 : -1];

/* ---------- prototypes/BSP3D.C */

long bsp3d_test_point(struct bsp3d const *bsp, long node_index, union real_point3d const *point);

/* Halo 360 FPS (2026-12-22): for a walk back along a line in small steps, t less by `step` each, with a test of the tree at
every one (collisions.c: a hit whose place is outside the level looks for the last one inside, 1/4096 of a unit at a time;
one shot in c40's library took 8.3 ms). `point` is the line's point at t. Takes the steps that certainly end in the same leaf
of the level's tree as `point`: every plane met on the way down keeps them on the same side by more than the arithmetic can
be wrong. Returns the t of the last of them: t itself where the next step has to be tested, and always more than 0. */
real bsp3d_steps_in_leaf(struct bsp3d const *bsp, real_point3d const *point, real_vector3d const *vector, real t, real step);

/* ---------- globals */

/* ---------- public code */

__inline real_plane3d *bsp3d_get_plane_from_designator(
	struct bsp3d const *bsp,
	long plane_designator,
	real_plane3d *result)
{
	real_plane3d* plane = TAG_BLOCK_GET_ELEMENT(&bsp->planes, plane_designator & LONG_MAX, real_plane3d);

	if (plane_designator & LONG_MIN)
	{
		plane3d_negate(plane, result);
	}
	else
	{
		*result = *plane;
	}

	return result;
}

#endif // __BSP3D_H
