/*
PATH_EDGES.H

Halo 360 FPS (2026-12-21): the ways out of each surface an actor can walk on, laid out side by side when a structure bsp is
loaded, for the path search (source/ai/path.c, path_state_traverse).

The search floods over up to 1,024 surfaces. For each it walked the ring of the surface's edges through the bsp's tables:
the surface, three to eight edges, two vertices and a neighbour's flags for each, all over a few megabytes, and this
processor waits some 500 cycles for each that is not in its cache. An actor that chose a firing position ran two or three
such floods in one think: up to 8.9 ms of one hardware thread in a30's fight, and the step waits for every think.

What the walk gathers (struct path_edge) never changes while the bsp is loaded: whether a breakable surface is broken is
asked separately. So it is gathered once, by the same function (build_path_edges_for_surface), and kept surface by
surface, a surface's edges on lines of their own. The search's results are the same bit for bit.
*/
#ifndef __PATH_EDGES_H
#define __PATH_EDGES_H

struct path_edge
{
	long adjacent_surface_index;
	byte adjacent_pathfinding_surface;
	byte pad05[3];
	real_point3d base_point;
	real_vector3d edge_vector;
};

/* path.c: the walk itself; how many edges it found */
short build_path_edges_for_surface(
	struct structure_bsp const *structure,
	long surface_index,
	struct path_edge *edges);

/* (scenario.c) the bsp is loaded: its table made, the one before given back; and none, before its tags go away */
void path_edges_structure_bsp_loaded(
	struct structure_bsp const *structure);
void path_edges_dispose(
	void);

/* the two halves of it, for a bsp prepared before it is in its place (level_part_ahead.c): the table made, on any thread, one
at a time; and put to use on the game's thread, for the bsp at `structure`, the one before given back */
struct path_edges_made
{
	void *memory;                 /* the system's; NULL: none was made */
	unsigned int *places;
	void *lines;
	long surfaces, walkable, left_out;
	unsigned long bytes, places_bytes, line_count;
};
void path_edges_make(
	struct structure_bsp const *structure,
	struct path_edges_made *made,
	void (*breathe)(void));
void path_edges_use(
	struct path_edges_made const *made,
	struct structure_bsp const *structure);

/* the table: `lines` of four edges, and for each surface where its first is with how many edges it has (3 to 8 in the
shipped maps, 64 at the most): line << 7 | count. PATH_EDGES_NOT_KEPT: a surface nobody walks on */
#define PATH_EDGES_A_LINE 4
#define PATH_EDGES_COUNT_BITS 7
#define PATH_EDGES_NOT_KEPT 0xFFFFFFFFu
struct path_edges_table
{
	struct structure_bsp const *structure;   /* NULL: none is made */
	unsigned int *places;
	struct path_edge (*lines)[PATH_EDGES_A_LINE];
};
extern struct path_edges_table path_edges_table;

/* a surface's edges. `room`: for the walk, where the table has none (another structure, no memory for it, a start nobody
walks on) */
static __inline__ struct path_edge const *path_edges_of(
	struct structure_bsp const *structure,
	long surface_index,
	struct path_edge *room,
	short *count)
{
	if (structure == path_edges_table.structure)
	{
		unsigned int place = path_edges_table.places[surface_index];

		if (place != PATH_EDGES_NOT_KEPT)
		{
			*count = (short)(place & ((1u << PATH_EDGES_COUNT_BITS) - 1));
			return path_edges_table.lines[place >> PATH_EDGES_COUNT_BITS];
		}
	}
	*count = build_path_edges_for_surface(structure, surface_index, room);
	return room;
}

/* asked for ahead: where a surface's edges are (when it joins the search), then the edges (when its turn is next) */
static __inline__ void path_edges_place_ahead(
	struct structure_bsp const *structure,
	long surface_index)
{
	if (structure == path_edges_table.structure)
		__builtin_prefetch(&path_edges_table.places[surface_index]);
}
static __inline__ void path_edges_ahead(
	struct structure_bsp const *structure,
	long surface_index)
{
	if (structure == path_edges_table.structure)
	{
		unsigned int place = path_edges_table.places[surface_index];

		if (place != PATH_EDGES_NOT_KEPT)
		{
			__builtin_prefetch(path_edges_table.lines[place >> PATH_EDGES_COUNT_BITS]);
			if ((place & ((1u << PATH_EDGES_COUNT_BITS) - 1)) > PATH_EDGES_A_LINE)
				__builtin_prefetch(path_edges_table.lines[(place >> PATH_EDGES_COUNT_BITS) + 1]);
		}
	}
}

#endif
