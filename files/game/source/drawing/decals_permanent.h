/*
DECALS_PERMANENT.H

Halo 360 FPS (2026-12-21): a level's own decals (source/structures/structure_runtime_decals.c), made as the clusters they are in
come into view: some 200 at once in the step in which the level's part changes, 10 ms of it on the game's thread.

A decal is made in two halves (source/effects/decals.c): its shape, where it lies on the level's surfaces and how it looks,
which comes from the level, the decal's tag and, for a decal of the level's own, numbers drawn from its place alone; and its
place, room for its vertices and a number in its cluster's list. The shapes are found by all of the scheduler's threads at
once; then the decals are placed by the game's thread one after another, in the order they were asked for, with the clusters
that go out of view let go between them, as before. The decals are the same.
*/
#ifndef __DECALS_PERMANENT_H
#define __DECALS_PERMANENT_H

/* in place of decal_new and decals_delete_permanent_from_cluster; end: what was asked for is done when it returns */
void decals_permanent_new(long definition_index, real_point3d const *position, real_vector3d const *normal);
void decals_permanent_delete(short cluster_index);
void decals_permanent_end(void);

/* ---------- the two halves (decals.c) */

enum
{
	DECAL_CHAIN_MOST = 4,           /* decals of one chain: a longer one is made as any other decal */
	DECAL_QUAD_BYTES = 64
};

struct decal_shape
{
	long definition_index, next_definition_index;   /* NONE: the chain's last */
	real_point3d position;
	real lifetime, decay_time;
	pixel32 color;
	short cluster_index, quad_count;
	short sequence_index, bitmap_index;
};

/* the quads of the shapes made at once, taken by the threads as they need them */
struct decal_quad_room
{
	volatile long used;
	long count;
	byte (*quads)[DECAL_QUAD_BYTES];
};

struct decal_shapes
{
	short count;                    /* the chain's; NONE: it is to be made as any other decal */
	long first_quad[DECAL_CHAIN_MOST];
	struct decal_shape chain[DECAL_CHAIN_MOST];
};

/* any thread's, in a block of the scheduler; the game's thread's */
void decal_shapes_make(long definition_index, real_point3d const *position, real_vector3d const *normal,
	struct decal_quad_room *room, struct decal_shapes *shapes);
void decal_shapes_place(struct decal_shapes *shapes, struct decal_quad_room const *room);
real decal_reach(long definition_index);

#endif
