/*
DECALS_PERMANENT.C: see decals_permanent.h.
*/
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "cseries.h"
#include "effects/decals.h"
#include "scheduler/job_sched.h"
#include "decals_permanent.h"

#define ASKED_MOST 256             /* a longer list is done in pieces */
#define QUADS_MOST 4096            /* a decal has 1 to 6 as a rule, a large one up to 512; one that finds none left is made as any
	                              other, by the game's thread alone (1,024 were too few in The Pillar of Autumn) */
#define COST_NS 30000              /* a small decal's shape; a large one's goes by its area (some 5 ms at the most: 2026-12-22) */
#define COST_AREA_NS 100000.0f
#define WORTH_SHARING 8            /* decals: below this, one after another */
#define DECALS_KIND 14             /* (the scheduler's kinds: with the objects' places, objects_rejoin.c) */

void platform_log(char const *format, ...);
void tick_draw_blocks_phase(int begin);        /* (tick_jobs.c: each thread its own state while blocks run) */

struct asked
{
	long definition_index;         /* NONE: the cluster's decals go */
	short cluster_index;
	real_point3d position;
	real_vector3d normal;
};

static struct
{
	long count, decals;
	struct asked list[ASKED_MOST];
	struct decal_shapes shapes[ASKED_MOST];
	struct decal_quad_room room;
	struct sched_block blocks[ASKED_MOST];
	unsigned long alone, alone_told;        /* made by the game's thread alone for want of room, and of those what the log said */
} permanent;

/* room for the quads, made once on the game's thread, on the heap: the console's program has little */
static byte (*quads_room(void))[DECAL_QUAD_BYTES]
{
	static byte (*quads)[DECAL_QUAD_BYTES];
	static byte *memory;

	if (!memory && (memory = calloc(QUADS_MOST + 1, DECAL_QUAD_BYTES)) != NULL)
		quads = (byte (*)[DECAL_QUAD_BYTES])(((uintptr_t)memory + 15) & ~(uintptr_t)15);
	return quads;
}

/* one decal a block: a large one takes a hundred times as long as a small one, and two such in one block kept five threads
waiting for the sixth */
static void shapes_block(struct sched_block *block, struct sched_thread *self)
{
	struct asked const *asked = &permanent.list[block->first];

	(void)self;
	decal_shapes_make(asked->definition_index, &asked->position, &asked->normal, &permanent.room, &permanent.shapes[block->first]);
}

static void shapes_make_all(void)
{
	struct sched_graph graph;
	long index;

	permanent.room.used = 0;
	permanent.room.count = QUADS_MOST;
	graph.blocks = permanent.blocks;
	graph.count = 0;
	memset(permanent.blocks, 0, sizeof(permanent.blocks[0]) * permanent.decals);
	for (index = 0; index < permanent.count; index++)
	{
		struct sched_block *block;
		real reach;

		if (permanent.list[index].definition_index == NONE)
			continue;
		/* (the longest first, so that none of them is left for the end) */
		reach = decal_reach(permanent.list[index].definition_index);
		block = &permanent.blocks[graph.count++];
		block->proc = shapes_block;
		block->first = (int)index;
		block->count = 1;
		block->kind = DECALS_KIND;
		block->cost_ns = COST_NS + (unsigned int)(COST_AREA_NS * MIN(reach * reach, 100.0f));
	}
	job_sched_priorities(&graph);
	tick_draw_blocks_phase(1);
	job_sched_run(&graph, 0);
	tick_draw_blocks_phase(0);
}

static void asked_do(void)
{
	const boolean shared = decals_enabled && permanent.decals >= WORTH_SHARING && job_sched_made() > 1 &&
		(permanent.room.quads = quads_room()) != NULL;
	long index;

	if (shared)
		shapes_make_all();
	for (index = 0; index < permanent.count; index++)
	{
		struct asked const *asked = &permanent.list[index];

		if (asked->definition_index == NONE)
			decals_delete_permanent_from_cluster(asked->cluster_index);
		else if (shared && permanent.shapes[index].count != NONE)
			decal_shapes_place(&permanent.shapes[index], &permanent.room);
		else
		{
			permanent.alone += shared && permanent.room.used > permanent.room.count;
			decal_new(asked->definition_index, &asked->position, &asked->normal, 1.0f, 1, NONE, FALSE);
		}
	}
	if (permanent.alone != permanent.alone_told)
	{
		permanent.alone_told = permanent.alone;
		platform_log("decals: no room for the shapes of %lu of the level's markings so far (%ld pieces asked for at once, there are %ld): "
			"made one after another", permanent.alone, permanent.room.used, permanent.room.count);
	}
	permanent.count = permanent.decals = 0;
}

static struct asked *asked_new(void)
{
	if (permanent.count == ASKED_MOST)
		asked_do();
	return &permanent.list[permanent.count++];
}

void decals_permanent_new(long definition_index, real_point3d const *position, real_vector3d const *normal)
{
	struct asked *asked = asked_new();

	asked->definition_index = definition_index;
	asked->position = *position;
	asked->normal = *normal;
	permanent.decals++;
}

void decals_permanent_delete(short cluster_index)
{
	struct asked *asked = asked_new();

	asked->definition_index = NONE;
	asked->cluster_index = cluster_index;
}

void decals_permanent_end(void)
{
	asked_do();
}
