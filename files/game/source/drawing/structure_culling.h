/*
STRUCTURE_CULLING.H

Conservative geometry tests for the structure's visible surface walk.
*/

#ifndef STRUCTURE_CULLING_H
#define STRUCTURE_CULLING_H

#include "cseries.h"
#include "math/real_math.h"

/* ---------- constants */

enum
{
	_structure_culling_triangle_frustum_bit,
	_structure_culling_bucket_facing_bit,
	_structure_culling_triangle_facing_bit,
	_structure_culling_finer_buckets_bit,
	_structure_culling_near_first_bit,
	NUMBER_OF_STRUCTURE_CULLING_TESTS
};

enum
{
	_structure_culling_facing_away,
	_structure_culling_facing_toward,
	_structure_culling_facing_mixed
};

/* ---------- structures */

struct structure_bsp;
struct profile_section;

struct structure_culling_cone
{
	real_point3d center;
	real radius;
	real_vector3d axis;
	real cutoff;
};

struct structure_culling_split_surface
{
	long surface_index;
	real_point3d centroid;
	real_vector3d normal;
	boolean facing_eligible;
};

struct structure_culling_pairing
{
	long surface_index;
	short material_index;
	boolean testable; /* ownerless or invalid-vertex subcluster pairings stay visible without triangle tests */
};

/* ---------- globals */

extern struct profile_section render_structure_visibility_subcluster_traversal;
extern struct profile_section render_structure_visibility_surface_traversal;

/* ---------- prototypes */

boolean structure_culling_triangle_outside(
	real_plane3d const planes[6], real_point3d const *point0, real_point3d const *point1, real_point3d const *point2);
boolean structure_culling_triangle_faces_away(
	real_point3d const *camera, real_point3d const *point0, real_point3d const *point1, real_point3d const *point2);
void structure_culling_cone_build(struct structure_culling_cone *cone, long triangle_count, real_point3d const *points);
/* away and toward apply to every triangle; mixed leaves each triangle to be tested */
short structure_culling_cone_facing(struct structure_culling_cone const *cone, real_point3d const *camera);
/* 0 is outside, 1 intersects a plane, and 2 is fully inside all six planes */
short structure_culling_box_test(real_plane3d const planes[6], real_rectangle3d const *box);
/* reserve one end slot per input surface; zero means there was not enough room */
long structure_culling_split(
	struct structure_culling_split_surface *surfaces, long surface_count, long *bucket_ends, long maximum_buckets);
/* the caller resolves group materials or first owners into the same flat table */
long structure_culling_gather_pairings(long const *list, long list_count, boolean from_surface_list,
	short group_material, long surface_count, short const *surface_materials, long const *material_vertex_counts,
	word const *surface_vertex_indices, struct structure_culling_pairing *pairings);
void structure_culling_structure_bsp_loaded(void);
/* the two halves of it, for a bsp prepared before it is in its place (level_part_ahead.c): the tables made, on any thread, one
bsp at a time (NULL: no memory; none are made of a bsp that cannot have them); and put to use on the game's thread, for the bsp
at `structure`, which is what they were made of moved in memory. What is not used is given back */
struct structure_culling_data;
struct structure_culling_data *structure_culling_make_ahead(struct structure_bsp *structure, void (*breathe)(void));
void structure_culling_use_ahead(struct structure_culling_data *data, struct structure_bsp *structure);
void structure_culling_give_back(struct structure_culling_data *data);
void structure_culling_make(struct structure_culling_data *data, struct structure_bsp *structure, void (*breathe)(void));
void structure_culling_use(struct structure_culling_data const *data, struct structure_bsp *structure);
void structure_culling_dispose(void);
void structure_culling_order_clusters(short *order, real const *distances, short count);
boolean structure_culling_traverse(struct structure_bsp *structure);
boolean structure_culling_traverse_into(struct structure_bsp *structure, unsigned long *surface_flags,
	long *surface_count);
/* Halo 360 FPS: the same in two parts, so that several threads can share the buckets (draw_blocks_culling.c) */
#define STRUCTURE_CULLING_WALK_CLUSTERS 128   /* (render.h, MAXIMUM_RENDERED_CLUSTERS) */
struct structure_culling_walk
{
	short order[STRUCTURE_CULLING_WALK_CLUSTERS];                  /* the visible clusters as they are looked at */
	short cluster_count;
	long first_buckets[STRUCTURE_CULLING_WALK_CLUSTERS + 1];       /* where each one's buckets begin among all, and their number */
	real_plane3d far_plane;
};
boolean structure_culling_walk_begin(struct structure_bsp *structure, struct structure_culling_walk *walk);
void structure_culling_walk_buckets(struct structure_bsp *structure, struct structure_culling_walk const *walk,
	long first, long end, unsigned long *surface_flags, long *surface_count);
boolean structure_culling_usable(struct structure_bsp *structure);
/* reads the starting tests from the settings */
void structure_culling_initialize(void);
void structure_culling_set_tests(long tests);
void structure_culling_debug(boolean enable);
boolean structure_culling_debugging(void);
void structure_culling_render_debug(void);

#endif
