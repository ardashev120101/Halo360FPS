/*
VEC_BOXES.H

Halo 360 FPS (2026-12-28): the level's surfaces that a dynamic light or a shadow falls on, found by the 360's vector unit (vec_boxes.c), beside
structure_visibility_build_surfaces_traverse_node and _traverse_leaf (source/structures/structure_visibility.c).

That walk goes down the level's tree. At every node and leaf it makes the box out of six bytes, which say where it lies in its parent's box, and tests it
against the light's or shadow's own box and, corner by corner, against up to six planes. A box takes six whole numbers through memory into the float
unit, six divisions, up to twelve compares and eight more a plane, each compare with a branch. The vector unit does a box in some seventy
instructions and one branch. The walk's order is the game's, and so are the surfaces and their order (vec_boxes.c says why).
*/
#ifndef __VEC_BOXES_H
#define __VEC_BOXES_H

struct bsp3d_node;
struct structure_leaf;

/* the level, as the walk reads it, and what is asked */
struct vec_boxes_walk
{
	byte const *node_boxes;                 /* structure->nodes: six bytes each */
	struct bsp3d_node const *nodes;         /* the collision bsp's, by the same index */
	real_plane3d const *planes;             /* the collision bsp's */
	struct structure_leaf const *leaves;
	long const *references;                 /* structure->surface_references: two longs each, the first the surface */
	unsigned long const *drawn;             /* render.environment_surface_flags */
	long node_count;                        /* the lesser of the two counts of nodes */
	long plane_count;
	long leaf_count;
	long reference_count;
	long surface_count;

	real_point3d const *center;
	real radius;
	real_rectangle3d const *bounds;         /* the light's or shadow's box */
	real_plane3d const *cull_planes;
	long cull_plane_count;

	unsigned long *flags;                   /* the surfaces found, a bit each */
	long *indices;                          /* and in the order they were found */
	long maximum_count;

	/* the game's own walk for a child (a node, or a leaf with its highest bit set) that this one leaves to it: how many surfaces it found, put after the
	`found` ones that there are */
	long (*game)(struct vec_boxes_walk const *walk, long child, real_rectangle3d const *parent_bounds, long depth, long found);
	long left;                              /* counted, for the tests: the children left to it, and the boxes looked at */
	long boxes;
};

/* the walk from node 0, whose parent's box is `world`: how many surfaces were found; -1: not for the vector unit, nothing was done */
long vec_boxes_surfaces(struct vec_boxes_walk *walk, real_rectangle3d const *world);

#endif
