/*
COLLISION_TREE.H

Halo 360 FPS (2026-12-21): the level's collision tree laid out for this processor's cache, when a structure bsp is loaded,
for the tests that go down it: a line (source/physics/collision_bsp.c, collision_bsp_test_vector), a ball
(collision_bsp_test_sphere) and a point (bsp3d.c, bsp3d_test_point). The enemies' sight, every shot, every step of a biped
and the camera ask them: 4.7 ms of the threads' time a frame in a30's fight, and the longest chain of a step is made of
them.

In the map a node is twelve bytes in one table and its plane sixteen in another: two reads from memory a node, some 500
cycles each when they are not in the cache, 25 nodes deep. Here a node has its plane beside it, 32 bytes, and four nodes
that follow one another down the tree share a line of 128.

What the tests find is the same bit for bit: the same nodes in the same order, the same arithmetic. A tree that is not one
(a map's own nodes that go in a circle, or deeper than the tests allow) is not laid out, and is walked as before; so are the
models' small trees.
*/
#ifndef __COLLISION_TREE_H
#define __COLLISION_TREE_H

struct collision_tree_node
{
	real_plane3d plane;
	long children[2];             /* below zero: as in the map, a leaf's number with the sign bit, or NONE */
	long plane_index;
	long unused;
};

struct collision_tree
{
	void const *of;               /* the map's nodes it was made of (bsp3d.nodes.address); NULL: none is made */
	struct collision_tree_node const *nodes;
};
extern struct collision_tree collision_tree;

/* (scenario.c) the bsp is loaded: its tree laid out, the one before given back; and none, before its tags go away */
void collision_tree_bsp_loaded(
	struct bsp3d const *bsp);
void collision_tree_dispose(
	void);

/* the two halves of it, for a bsp prepared before it is in its place (level_part_ahead.c): laid out, on any thread, one at a
time; and put to use on the game's thread, for the tree whose nodes are at `of`, the one before given back */
struct collision_tree_made
{
	void *memory;                 /* the system's; NULL: none was made */
	struct collision_tree_node *nodes;
	long count, node_count, used;
};
void collision_tree_make(
	struct bsp3d const *bsp,
	struct collision_tree_made *made,
	void (*breathe)(void));
void collision_tree_use(
	struct collision_tree_made const *made,
	struct bsp3d const *bsp);

/* the tree laid out, its root the first; NULL: this one is not */
static __inline__ struct collision_tree_node const *collision_tree_of(
	struct bsp3d const *bsp)
{
	return collision_tree.of && collision_tree.of == bsp->nodes.address ? collision_tree.nodes : NULL;
}

#endif
