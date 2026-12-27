/*
PATH_EDGES.C: see path_edges.h.
*/
#include <stdlib.h>
#include <string.h>

#include "cseries/cseries.h"
#include "math/real_math.h"
#include "physics/collision_bsp_definitions.h"
#include "structures/structure_bsp_definitions.h"
#include "ai/path.h"
#include "tag_files/tag_groups.h"
#include "path_edges.h"

void platform_log(char const *format, ...);

#define LINE_BYTES 128
typedef char path_edge_line_assert[sizeof(struct path_edge) * PATH_EDGES_A_LINE == LINE_BYTES ? 1 : -1];

/* (path.h's _pathfinding_surface_walkable_bit) */
#define PATHFINDING_SURFACE_WALKABLE 6

struct path_edges_table path_edges_table;
static void *path_edges_memory;

/* (the system's memory, not the game's, whose free takes only its own: the table can be made on a thread that is not the
game's. The brackets keep the game's names out) */
void path_edges_dispose(
	void)
{
	memset(&path_edges_table, 0, sizeof(path_edges_table));
	(free)(path_edges_memory);
	path_edges_memory = NULL;
}

void path_edges_make(
	struct structure_bsp const *structure,
	struct path_edges_made *made,
	void (*breathe)(void))
{
	struct path_edge edges[MAXIMUM_PATH_EDGES_PER_COLLISION_SURFACE];
	struct path_edge (*table_lines)[PATH_EDGES_A_LINE];
	byte const *flags;
	long surface_index;
	unsigned long most;
	unsigned char *at;

	memset(made, 0, sizeof(*made));
	if (!structure || structure->collision_bsp.count <= 0)
		return;
	flags = structure->pathfinding_surfaces.address;
	made->surfaces = MIN(structure->pathfinding_surfaces.count,
		TAG_BLOCK_GET_ELEMENT(&structure->collision_bsp, 0, struct collision_bsp)->surfaces.count);
	for (surface_index = 0; surface_index < made->surfaces; surface_index++)
		made->walkable += TEST_FLAG(flags[surface_index], PATHFINDING_SURFACE_WALKABLE) != 0;
	if (!made->walkable)
		return;
	/* (two lines a surface, up to eight edges, on average: more than the shipped maps' take. A surface that finds no room
	is walked each time) */
	most = 2ul * (unsigned long)made->walkable;
	made->places_bytes = ((unsigned long)TAG_BLOCK_GET_ELEMENT(&structure->collision_bsp, 0, struct collision_bsp)->surfaces.count *
		sizeof(unsigned int) + LINE_BYTES - 1) & ~(unsigned long)(LINE_BYTES - 1);
	made->bytes = made->places_bytes + most * LINE_BYTES + LINE_BYTES;
	made->memory = (malloc)(made->bytes);
	if (!made->memory)
	{
		platform_log("path edges: no memory for %lu KB: every search walks the edges itself", made->bytes >> 10);
		return;
	}
	at = (unsigned char *)(((size_t)made->memory + LINE_BYTES - 1) & ~(size_t)(LINE_BYTES - 1));
	made->places = (unsigned int *)at;
	made->lines = at + made->places_bytes;
	table_lines = made->lines;
	memset(made->places, 0xff, made->places_bytes);
	/* (the places of a line no edge is in too: two tables of the same bsp are the same bytes) */
	memset(made->lines, 0, most * LINE_BYTES);
	for (surface_index = 0; surface_index < made->surfaces; surface_index++)
	{
		short count;
		unsigned long needed;

		if (!TEST_FLAG(flags[surface_index], PATHFINDING_SURFACE_WALKABLE))
			continue;
		if (breathe && !(surface_index & 31))
			breathe();
		memset(edges, 0, sizeof(edges));
		count = build_path_edges_for_surface(structure, surface_index, edges);
		needed = ((unsigned long)count + PATH_EDGES_A_LINE - 1) / PATH_EDGES_A_LINE;
		if (made->line_count + needed > most)
		{
			made->left_out++;
			continue;
		}
		memcpy(table_lines[made->line_count], edges, sizeof(struct path_edge) * (unsigned long)count);
		made->places[surface_index] = (unsigned int)(made->line_count << PATH_EDGES_COUNT_BITS) | (unsigned int)count;
		made->line_count += needed;
	}
}

void path_edges_use(
	struct path_edges_made const *made,
	struct structure_bsp const *structure)
{
	path_edges_dispose();
	if (!made->memory)
		return;
	path_edges_memory = made->memory;
	path_edges_table.places = made->places;
	path_edges_table.lines = made->lines;
	path_edges_table.structure = structure;
	platform_log("path edges: %ld surfaces, %ld to walk on, their edges in %lu of %lu KB; %ld without room", made->surfaces,
		made->walkable, made->line_count * LINE_BYTES >> 10, made->bytes >> 10, made->left_out);
}

void path_edges_structure_bsp_loaded(
	struct structure_bsp const *structure)
{
	struct path_edges_made made;

	path_edges_dispose();
	path_edges_make(structure, &made, NULL);
	path_edges_use(&made, structure);
}
