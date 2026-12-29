/*
OBJECT_BOUNDS_CACHE.C

The objects' bounding spheres packed by absolute index, so collision's object
loops (collisions.c) pass over the objects of a crowded cluster that are far
from a sphere, or that a vector misses, without reading each one. Written by
their only writer (object_compute_node_matrices); an entry counts only for its
datum index and until the game state is next replaced (game_state.c). The
same tests on the same values: what the loops find does not change. (Kept out
of the game state, whose layout the saved games share.)

(Halo 360 FPS, piece 5) Kept a side each: [0] the game's thread's and [1] the
drawing's side's (halo_draw_side), which gets the entries written since the
last hand-over (draw_hand_over.h) and writes its own where the drawing computes
an object's nodes itself.

(Halo 360 FPS scan fixes, 2026-12-15) An entry also keeps its object's type
(as a flag), so a vector that asks for other types passes the object by
before its sphere is read (object_bounds_cache_vector_passes_by): the
object's own test (collisions.c, object_test_vector) rejects such an object
before its sphere, and tests its children only when it passes, so the
result is the same. An object's type never changes.

(Halo 360 FPS tick-mt, 2026-12-17) While the objects phase runs as jobs
(object_bounds_cache_phase), the game's side is read-only: an object's new sphere goes to a pending copy and
its entry is marked unknown (readers then test the object itself, as for any entry not known); the pending
entries are put in at the phase's end. In order on one thread this finds what the cache did before; with
jobs on several threads no reader sees an entry being written.
*/

#include <stdlib.h>

#include "cseries.h"
#include "math/real_math.h"
#include "objects/objects.h"
#include "drawing/draw_hand_over.h"
#include "structures/cluster_partitions.h"
#include "vec_bounds.h"
#include "vec_math.h"
#include "vec_switch.h"

int tick_job_semantics(void); /* tick_jobs.c */

/* (an entry, struct object_bounds: vec_bounds.h) */
struct object_bounds_side
{
	struct object_bounds bounds[MAXIMUM_OBJECTS_PER_MAP];
	long epoch;
	long unused[7];
};

static struct object_bounds_side object_bounds_sides[2] __attribute__((aligned(32))) = { { .epoch = 1 }, { .epoch = 1 } };

/* (tick-mt) the entries written during the objects phase, put in at its end */
volatile int object_bounds_phase_runs;
/* (on the heap, made at the first phase on the game's thread: in the program's data it took the console's program past
the loader's limit) */
static struct object_bounds *bounds_pending;
static unsigned char bounds_pending_listed[MAXIMUM_OBJECTS_PER_MAP] __attribute__((aligned(32)));
typedef char bounds_marks_by_32[MAXIMUM_OBJECTS_PER_MAP % 32 ? -1 : 1];

/* the game's thread's entries written since the last hand-over, each once */
static struct
{
	short indices[MAXIMUM_OBJECTS_PER_MAP];
	boolean listed[MAXIMUM_OBJECTS_PER_MAP];
	long count;
} object_bounds_written;

void object_bounds_cache_hand_over(
	void)
{
	long index;

	for (index = 0; index < object_bounds_written.count; index++)
	{
		short absolute_index = object_bounds_written.indices[index];

		object_bounds_sides[1].bounds[absolute_index] = object_bounds_sides[0].bounds[absolute_index];
		object_bounds_written.listed[absolute_index] = FALSE;
	}
	object_bounds_written.count = 0;
	object_bounds_sides[1].epoch = object_bounds_sides[0].epoch;
}

void object_bounds_cache_update(
	long object_index,
	short object_type,
	real_point3d const *center,
	real radius)
{
	int draws = halo_draw_side();
	long absolute_index = DATUM_INDEX_TO_ABSOLUTE_INDEX(object_index);
	struct object_bounds *bounds = &object_bounds_sides[draws].bounds[absolute_index];

	if (object_bounds_phase_runs && !draws)
	{
		/* (tick-mt: the sphere pending until the phase ends; only this object's job writes its entry. In order the
		entry is unknown at once, so a later root tests the object itself as the original loop did; with job
		semantics (on several threads, or the order test) the entry stays as at the phase's start, whatever the order
		the jobs ran in) */
		if (!tick_job_semantics())
			__atomic_store_n(&bounds->object_index, (long)NONE, __ATOMIC_RELEASE);
		bounds = &bounds_pending[absolute_index];
		bounds_pending_listed[absolute_index] = 1;
	}

	bounds->object_index = object_index;
	bounds->epoch = object_bounds_sides[draws].epoch;
	bounds->center = *center;
	bounds->radius = radius;
	bounds->type_flag = FLAG(object_type);
	if (!draws && !object_bounds_phase_runs && halo_draw_side_on() && !object_bounds_written.listed[absolute_index])
	{
		object_bounds_written.listed[absolute_index] = TRUE;
		object_bounds_written.indices[object_bounds_written.count++] = (short)absolute_index;
	}
}

/* (tick-mt) whether any of 32 objects, from this one on, has a sphere pending. After the thinks none has: looking at all
2,048 marks one by one took 51 us, twice a step (Two Betrayals, 2026-12-23) */
static boolean bounds_any_pending(
	long index)
{
	unsigned int const *marks = (unsigned int const *)&bounds_pending_listed[index];

	return (marks[0] | marks[1] | marks[2] | marks[3] | marks[4] | marks[5] | marks[6] | marks[7]) != 0;
}

/* (tick-mt) the objects phase begins (1) or ends (0); at its end the pending spheres are put in, in index order,
on the game's thread */
void object_bounds_cache_phase(
	int begin)
{
	long index;

	if (begin)
	{
		if (!bounds_pending)
			bounds_pending = calloc(MAXIMUM_OBJECTS_PER_MAP, sizeof(struct object_bounds));
		object_bounds_phase_runs = bounds_pending != NULL;
		return;
	}
	object_bounds_phase_runs = 0;
	for (index = 0; index < MAXIMUM_OBJECTS_PER_MAP; index++)
	{
		if (!(index & 31) && !bounds_any_pending(index))
		{
			index += 31;
			continue;
		}
		if (!bounds_pending_listed[index])
			continue;
		bounds_pending_listed[index] = 0;
		object_bounds_sides[0].bounds[index] = bounds_pending[index];
		if (halo_draw_side_on() && !object_bounds_written.listed[index])
		{
			object_bounds_written.listed[index] = TRUE;
			object_bounds_written.indices[object_bounds_written.count++] = (short)index;
		}
	}
}

/* (tick-mt) while the objects phase's jobs run with job semantics: another object's bounding sphere as at the phase's
start, for collision's own test of it (collisions.c); FALSE when the cache does not know it, or the object is the
caller's job's own */
int tick_job_owns(long object_index);
boolean object_bounds_cache_phase_sphere(
	long object_index,
	real_point3d *center,
	real *radius)
{
	struct object_bounds_side const *side = &object_bounds_sides[0];
	struct object_bounds const *bounds = &side->bounds[DATUM_INDEX_TO_ABSOLUTE_INDEX(object_index)];

	if (!object_bounds_phase_runs || halo_draw_side() || !tick_job_semantics() || bounds->object_index != object_index ||
		bounds->epoch != side->epoch || tick_job_owns(object_index))
	{
		return FALSE;
	}
	*center = bounds->center;
	*radius = bounds->radius;
	return TRUE;
}

void object_bounds_cache_invalidate(
	void)
{
	object_bounds_sides[0].epoch++;
}

/* whether the object's bounding sphere is known to be out of the reach of
the point (collision's own test on the copy); FALSE when it is not known */
boolean object_bounds_cache_out_of_reach(
	long object_index,
	real_point3d const *point,
	real radius)
{
	struct object_bounds_side const *side = &object_bounds_sides[halo_draw_side()];
	struct object_bounds const *bounds = &side->bounds[DATUM_INDEX_TO_ABSOLUTE_INDEX(object_index)];

	return bounds->object_index == object_index && bounds->epoch == side->epoch &&
		!point_in_sphere(point, &bounds->center, bounds->radius + radius);
}

/* whether the vector from the point is known to miss the object's bounding
sphere (collision's own test on the copy); FALSE when it is not known */
boolean object_bounds_cache_missed_by_vector(
	long object_index,
	real_point3d const *point,
	real_vector3d const *vector)
{
	struct object_bounds_side const *side = &object_bounds_sides[halo_draw_side()];
	struct object_bounds const *bounds = &side->bounds[DATUM_INDEX_TO_ABSOLUTE_INDEX(object_index)];

	return bounds->object_index == object_index && bounds->epoch == side->epoch &&
		!fast_vector_intersects_sphere(point, vector, &bounds->center, bounds->radius);
}

/* whether the vector from the point is known to pass the object by: its type
is not among the types asked for (FLAG(type) for each, as the object types'
bits of collision's flags shifted down to bit 0), or the vector misses its
bounding sphere; FALSE when it is not known */
boolean object_bounds_cache_vector_passes_by(
	long object_index,
	unsigned long types_asked,
	real_point3d const *point,
	real_vector3d const *vector)
{
	struct object_bounds_side const *side = &object_bounds_sides[halo_draw_side()];
	struct object_bounds const *bounds = &side->bounds[DATUM_INDEX_TO_ABSOLUTE_INDEX(object_index)];

	return bounds->object_index == object_index && bounds->epoch == side->epoch &&
		(!(bounds->type_flag & types_asked) ||
		!fast_vector_intersects_sphere(point, vector, &bounds->center, bounds->radius));
}

/* ---------- eight at a time (Halo 360 FPS vector code, 2026-12-28: vec_bounds.h) */

#ifdef VEC_UNIT
extern struct cluster_partition collideable_object_cluster_partition; /* objects.c */

/* the next objects of a cluster's list that the vector is not shown to pass by, or that are not shown to be out of the ball's reach (vec_bounds.h
says how the list is walked). Whoever asks then asks the test above for each of them */
long object_bounds_cache_near_vector(
	long *object_index,
	long *reference_index,
	unsigned long types_asked,
	real_point3d const *point,
	real_vector3d const *vector,
	long near[VEC_BOUNDS_MOST],
	long *looked_at)
{
	struct object_bounds_side const *side = &object_bounds_sides[halo_draw_side()];

	return vec_bounds_near_ray(side->bounds, side->epoch, collideable_object_cluster_partition.data_reference_data, object_index, reference_index,
		point, vector, types_asked, near, looked_at);
}

long object_bounds_cache_near_ball(
	long *object_index,
	long *reference_index,
	real_point3d const *point,
	real radius,
	long near[VEC_BOUNDS_MOST],
	long *looked_at)
{
	struct object_bounds_side const *side = &object_bounds_sides[halo_draw_side()];

	return vec_bounds_near_ball(side->bounds, side->epoch, collideable_object_cluster_partition.data_reference_data, object_index, reference_index,
		point, radius, near, looked_at);
}

#endif
