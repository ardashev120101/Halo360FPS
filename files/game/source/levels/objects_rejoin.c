/*
OBJECTS_REJOIN.C: see objects_rejoin.h.
*/

#include <stdlib.h>
#include <string.h>

#include "cseries.h"
#include "objects/objects.h"
#include "scheduler/job_sched.h"
#include "objects_rejoin.h"

#define A_BLOCK 16                 /* objects: some 100 us of work, against 1.3 us to hand a block out */
#define BLOCKS 128                 /* at most: more objects than fill them make the blocks longer */
#define REJOIN_KIND 14             /* (the scheduler's kinds: with the copies of state_copy.c) */

static struct { struct object_rejoin *rejoins; long count, a_block; } job;
static struct sched_block blocks[BLOCKS];

/* (as much as the level has needed; until 2026-12-22 room for 2,048, a quarter of what the game's table holds. The system's
memory: the brackets keep the game's own names out) */
struct object_rejoin *objects_rejoin_room(
	long count)
{
	static struct object_rejoin *room;
	static long room_for;

	if (count > room_for)
	{
		(free)(room);
		room_for = (count + 1023) & ~1023L;
		room = (malloc)((unsigned long)room_for * sizeof(*room));
	}
	match_assert("objects_rejoin.c", 1, room);
	return room;
}

static void locate_block(struct sched_block *block, struct sched_thread *self)
{
	long index = (long)block->first * job.a_block, end = MIN(index + job.a_block, job.count);

	(void)self;
	for (; index < end; index++)
		object_rejoin_locate(&job.rejoins[index]);
}

void objects_rejoin_locate_all(
	struct object_rejoin *rejoins,
	long count)
{
	struct sched_graph graph;
	long index;

	if (count <= 2 * A_BLOCK || job_sched_made() < 2)
	{
		for (index = 0; index < count; index++)
			object_rejoin_locate(&rejoins[index]);
		return;
	}
	job.rejoins = rejoins;
	job.count = count;
	job.a_block = MAX(A_BLOCK, (count + BLOCKS - 1) / BLOCKS);
	graph.blocks = blocks;
	graph.count = (int)((count + job.a_block - 1) / job.a_block);
	memset(blocks, 0, sizeof(blocks[0]) * graph.count);
	for (index = 0; index < graph.count; index++)
	{
		blocks[index].proc = locate_block;
		blocks[index].first = (int)index;
		blocks[index].count = 1;
		blocks[index].kind = REJOIN_KIND;
		blocks[index].cost_ns = 100000;
	}
	job_sched_priorities(&graph);
	job_sched_run(&graph, 0);
}
