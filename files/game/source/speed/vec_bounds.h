/*
VEC_BOUNDS.H

Halo 360 FPS (2026-12-28): the objects of a cluster that a ray or a ball comes near, by the 360's vector unit (vec_bounds.c), for collision's two
walks over a cluster's objects (source/physics/collisions.c, vector_test_objects and collision_get_features_in_sphere).

Nearly every object of a crowded cluster is passed over there: a fight in a30 asks 9,000 times a tick whether a ray passes an object by, and 43 of
5,698 did not (the gauge, 2026-12-28). The vector unit asks for eight at once, on the packed copy of the objects' bounding spheres
(object_bounds_cache.c). It only ever says "passed by", and only where the game's own test says the same (vec_bounds.c shows why); every other object
is left to that test. So what the walks find is the same, object for object and in the same order.
*/
#ifndef __VEC_BOUNDS_H
#define __VEC_BOUNDS_H

struct data_array;

/* an object's bounding sphere as object_bounds_cache.c keeps it: 32 bytes, on a multiple of 32, so that its two halves are two vectors */
struct object_bounds
{
	real_point3d center;
	real radius;
	long object_index;
	long epoch;
	unsigned long type_flag;   /* FLAG(the object's type) */
	long unused;
};

enum
{
	VEC_BOUNDS_BATCH = 32,     /* the objects looked at in one go */
	VEC_BOUNDS_MOST = 64       /* the most that one call gives back */
};

/* The next objects of a cluster's list that are not shown to be passed by: *object_index is the next one of the list to look at (NONE: the list is
over) and *reference_index the place after it, as cluster_get_first_collideable_object and cluster_get_next_collideable_object give them; both
are moved on. near[] gets them in the list's order; the result is how many (0 to VEC_BOUNDS_MOST). To be called again while *object_index is not
NONE. `references` is the partition's data_reference_data. *looked_at grows by the objects looked at (a count for the tests). */

/* by a vector from a point: an object whose type is not among types_asked, or whose sphere it misses (object_bounds_cache_vector_passes_by) */
long vec_bounds_near_ray(struct object_bounds const *table, long epoch, struct data_array *references, long *object_index, long *reference_index,
	real_point3d const *point, real_vector3d const *vector, unsigned long types_asked, long near[VEC_BOUNDS_MOST], long *looked_at);

/* by a ball: an object whose sphere is out of its reach (object_bounds_cache_out_of_reach) */
long vec_bounds_near_ball(struct object_bounds const *table, long epoch, struct data_array *references, long *object_index, long *reference_index,
	real_point3d const *center, real radius, long near[VEC_BOUNDS_MOST], long *looked_at);

#endif
