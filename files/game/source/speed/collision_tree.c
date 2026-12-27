/*
COLLISION_TREE.C: see collision_tree.h.
*/
#include <stdlib.h>
#include <string.h>

#include "cseries/cseries.h"
#include "math/real_math.h"
#include "tag_files/tag_groups.h"
#include "physics/bsp3d.h"
#include "collision_tree.h"

void platform_log(char const *format, ...);

#define LINE_NODES 4
#define LINE_BYTES 128
typedef char collision_tree_line_assert[sizeof(struct collision_tree_node) * LINE_NODES == LINE_BYTES ? 1 : -1];

struct collision_tree collision_tree;
static void *collision_tree_memory;

void collision_tree_dispose(
	void)
{
	memset(&collision_tree, 0, sizeof(collision_tree));
	/* (the system's memory, as path_edges.c) */
	(free)(collision_tree_memory);
	collision_tree_memory = NULL;
}

/* how many nodes are under each, itself among them, into `sizes`; the nodes in an order that has every node before those
under it, into `order`. 0: it is no tree of the bsp's nodes, or too deep for the tests */
static long tree_measure(
	struct bsp3d_node const *nodes,
	long node_count,
	long plane_count,
	long *order,
	long *sizes,
	short *depths)
{
	long count = 1, index;

	memset(sizes, 0, sizeof(*sizes) * (size_t)node_count);
	order[0] = 0;
	sizes[0] = 1;
	depths[0] = 0;
	for (index = 0; index < count; index++)
	{
		struct bsp3d_node const *node = &nodes[order[index]];
		int side;

		if (node->plane_designator < 0 || node->plane_designator >= plane_count || depths[index] + 1 >= MAXIMUM_BSP3D_TRAVERSAL_DEPTH)
			return 0;
		for (side = 0; side < 2; side++)
		{
			const long child = node->children[side];

			if (child < 0)
				continue;
			/* (seen before: sizes says so. As many as there are nodes, so the lists hold them) */
			if (child >= node_count || sizes[child])
				return 0;
			sizes[child] = 1;
			depths[count] = (short)(depths[index] + 1);
			order[count++] = child;
		}
	}
	for (index = count - 1; index >= 0; index--)
	{
		struct bsp3d_node const *node = &nodes[order[index]];
		int side;

		for (side = 0; side < 2; side++)
			if (node->children[side] >= 0)
				sizes[order[index]] += sizes[node->children[side]];
	}
	return count;
}

/* each node's new place, into `places`: lines of four, each a node and the likeliest three after it (of what can come next,
always the one with the most nodes under it). The line after a line is where its likeliest way on goes. What is left of a
line when a branch ends takes the next small branch. How many places were used */
static long tree_places(
	struct bsp3d_node const *nodes,
	long const *sizes,
	long *places,
	long *waiting,
	long room)
{
	long waiting_count = 1, used = 0, open_place = 0, open_left = 0;

	waiting[0] = 0;
	while (waiting_count)
	{
		const long root = waiting[--waiting_count];
		long next[LINE_NODES + 1], next_count = 1, place, left;

		if (sizes[root] <= open_left)
			place = open_place, left = open_left;
		else
		{
			place = used, left = LINE_NODES;
			used += LINE_NODES;
			if (used > room)
				return 0;
		}
		next[0] = root;
		while (left && next_count)
		{
			long most = 0, index;
			int side;

			for (index = 1; index < next_count; index++)
				if (sizes[next[index]] > sizes[next[most]])
					most = index;
			index = next[most];
			next[most] = next[--next_count];
			places[index] = place++;
			left--;
			for (side = 0; side < 2; side++)
				if (nodes[index].children[side] >= 0)
					next[next_count++] = nodes[index].children[side];
		}
		/* (the branches that go on elsewhere: the smallest is laid out last) */
		while (next_count)
		{
			long least = 0, index;

			for (index = 1; index < next_count; index++)
				if (sizes[next[index]] < sizes[next[least]])
					least = index;
			waiting[waiting_count++] = next[least];
			next[least] = next[--next_count];
		}
		if (left > open_left || place > open_place)
			open_place = place, open_left = left;
	}
	return used;
}

void collision_tree_make(
	struct bsp3d const *bsp,
	struct collision_tree_made *made,
	void (*breathe)(void))
{
	struct bsp3d_node const *const nodes = bsp ? bsp->nodes.address : NULL;
	real_plane3d const *const planes = bsp ? bsp->planes.address : NULL;
	const long node_count = bsp ? bsp->nodes.count : 0;
	long *order, *sizes, *places, *waiting, room, index;
	struct collision_tree_node *tree;
	short *depths;

	memset(made, 0, sizeof(*made));
	if (node_count <= 0 || !nodes || !planes)
		return;
	made->node_count = node_count;
	order = (malloc)(sizeof(long) * 4 * (size_t)node_count + sizeof(short) * (size_t)node_count);
	if (!order)
	{
		platform_log("collision tree: no memory to lay %ld nodes out: they are walked as the map has them", node_count);
		return;
	}
	sizes = order + node_count;
	places = sizes + node_count;
	waiting = places + node_count;
	depths = (short *)(waiting + node_count);
	made->count = tree_measure(nodes, node_count, bsp->planes.count, order, sizes, depths);
	if (breathe)
		breathe();
	/* (the lines that are not full: a tenth of them in the shipped maps) */
	room = made->count + made->count / 2 + LINE_NODES;
	if (made->count)
		made->memory = (malloc)(sizeof(struct collision_tree_node) * (size_t)room + LINE_BYTES);
	if (made->memory)
		made->used = tree_places(nodes, sizes, places, waiting, room);
	if (breathe)
		breathe();
	if (!made->used)
	{
		platform_log("collision tree: %ld nodes not laid out (%s): they are walked as the map has them", node_count,
			!made->count ? "they make no tree" : !made->memory ? "no memory" : "no room");
		(free)(made->memory);
		made->memory = NULL;
		(free)(order);
		return;
	}
	tree = (struct collision_tree_node *)(((size_t)made->memory + LINE_BYTES - 1) & ~(size_t)(LINE_BYTES - 1));
	memset(tree, 0, sizeof(*tree) * (size_t)made->used);
	for (index = 0; index < made->count; index++)
	{
		struct bsp3d_node const *node = &nodes[order[index]];
		struct collision_tree_node *to = &tree[places[order[index]]];
		int side;

		if (breathe && !(index & 127))
			breathe();
		to->plane = planes[node->plane_designator];
		to->plane_index = node->plane_designator;
		for (side = 0; side < 2; side++)
			to->children[side] = node->children[side] < 0 ? node->children[side] : places[node->children[side]];
	}
	(free)(order);
	made->nodes = tree;
}

void collision_tree_use(
	struct collision_tree_made const *made,
	struct bsp3d const *bsp)
{
	collision_tree_dispose();
	if (!made->memory)
		return;
	collision_tree_memory = made->memory;
	collision_tree.nodes = made->nodes;
	__sync_synchronize();
	collision_tree.of = bsp->nodes.address;
	platform_log("collision tree: %ld nodes of %ld laid out in %lu KB, %.0f%% of it full", made->count, made->node_count,
		(unsigned long)made->used * sizeof(struct collision_tree_node) >> 10, 100.0 * made->count / made->used);
}

void collision_tree_bsp_loaded(
	struct bsp3d const *bsp)
{
	struct collision_tree_made made;

	collision_tree_dispose();
	collision_tree_make(bsp, &made, NULL);
	collision_tree_use(&made, bsp);
}
