/*
STATE_COPY.C: see state_copy.h.
*/

#include <string.h>

#include "scheduler/job_sched.h"
#include "state_copy.h"

#define LINE 128UL
#define CHUNK (128UL * 1024)
#define CHUNKS 256                 /* 32 MB at most a round */
#define ONE_THREAD_A_CORE 0x15     /* slots 0, 2 and 4 */
#define COPY_KIND 14               /* (the scheduler's kinds: the tick 3 and 4, the drawing 9 to 13, the layer's chunks 15) */

static struct { unsigned char *to; unsigned char const *from; unsigned long bytes; } job;
static struct sched_block blocks[CHUNKS];

static void copy_lines(unsigned char *to, unsigned char const *from, unsigned long bytes)
{
	unsigned long at = 0;

#ifdef HALO_XENON
	if (!(((unsigned long)to | (unsigned long)from) & (LINE - 1)))
	{
		for (; at < 16 * LINE && at < bytes; at += LINE)
			__asm__ volatile("dcbt 0,%0" : : "r"(from + at));
		for (at = 0; at + LINE <= bytes; at += LINE)
		{
			unsigned char const *in = from + at;
			unsigned char *out = to + at;

			/* (past the end too: it asks for a line and never faults) */
			__asm__ volatile("dcbt 0,%0" : : "r"(in + 16 * LINE));
			__asm__ volatile(
				"dcbz 0,%1\n\t"
				"lfd 0,0(%0)\n\tlfd 1,8(%0)\n\tlfd 2,16(%0)\n\tlfd 3,24(%0)\n\t"
				"lfd 4,32(%0)\n\tlfd 5,40(%0)\n\tlfd 6,48(%0)\n\tlfd 7,56(%0)\n\t"
				"stfd 0,0(%1)\n\tstfd 1,8(%1)\n\tstfd 2,16(%1)\n\tstfd 3,24(%1)\n\t"
				"stfd 4,32(%1)\n\tstfd 5,40(%1)\n\tstfd 6,48(%1)\n\tstfd 7,56(%1)\n\t"
				"lfd 0,64(%0)\n\tlfd 1,72(%0)\n\tlfd 2,80(%0)\n\tlfd 3,88(%0)\n\t"
				"lfd 4,96(%0)\n\tlfd 5,104(%0)\n\tlfd 6,112(%0)\n\tlfd 7,120(%0)\n\t"
				"stfd 0,64(%1)\n\tstfd 1,72(%1)\n\tstfd 2,80(%1)\n\tstfd 3,88(%1)\n\t"
				"stfd 4,96(%1)\n\tstfd 5,104(%1)\n\tstfd 6,112(%1)\n\tstfd 7,120(%1)\n\t"
				: : "b"(in), "b"(out) : "fr0", "fr1", "fr2", "fr3", "fr4", "fr5", "fr6", "fr7", "memory");
		}
	}
#endif
	if (at < bytes)
		memcpy(to + at, from + at, bytes - at);
}

static void copy_chunk(struct sched_block *block, struct sched_thread *self)
{
	unsigned long at = block->first * CHUNK, bytes = job.bytes - at;

	(void)self;
	copy_lines(job.to + at, job.from + at, bytes < CHUNK ? bytes : CHUNK);
}

void *state_copy_place(void *room, void const *from)
{
	unsigned long place = ((unsigned long)room + 0xFFFF) & ~0xFFFFUL;

	place += ((unsigned long)from + 0x8000) & 0xFFFF & ~(LINE - 1);
	return (void *)place;
}

void state_copy(void *to, void const *from, unsigned long bytes)
{
	int count = (int)((bytes + CHUNK - 1) / CHUNK), index;
	struct sched_graph graph = { blocks, count };

	if (count > CHUNKS || job_sched_made() < 3)
	{
		copy_lines(to, from, bytes);
		return;
	}
	job.to = to, job.from = from, job.bytes = bytes;
	memset(blocks, 0, count * sizeof(blocks[0]));
	for (index = 0; index < count; index++)
	{
		blocks[index].proc = copy_chunk;
		blocks[index].first = index;
		blocks[index].count = 1;
		blocks[index].kind = COPY_KIND;
		blocks[index].cost_ns = 50000;
	}
	job_sched_priorities(&graph);
	job_sched_run(&graph, ONE_THREAD_A_CORE);
}
