/*
FRAME_LOOPS.C: see frame_loops.h.
*/
#include <string.h>

#include "frame_loops.h"
#include "job_sched.h"
#include "drawing/draw_blocks.h"

#define PIECES_A_THREAD 3
#define PIECES (SCHED_SLOTS * PIECES_A_THREAD)

/* a loop that is out, or the last one: one of each kind */
struct frame_loop
{
	const char *name;
	frame_loop_proc proc;
	void *data;
	long count;            /* its items; 0: none is out */
	unsigned long ns;      /* the pieces' time in all, added to by each */
	int group;             /* the scheduler's, 0: nothing to wait for */
	struct sched_block blocks[PIECES];
};
static struct frame_loop loops[4];

static struct frame_loop *loop_of(int loop)
{
	return &loops[loop == _frame_loop_poses ? 0 : loop == _frame_loop_particles ? 1 : loop == _frame_loop_lights ? 2 : 3];
}

static void piece_run(struct frame_loop *l, long first, long count)
{
	const double began = job_sched_now_us();
	double us;

	l->proc(l->data, first, count);
	us = job_sched_now_us() - began;
	/* (the console's clock goes round every 86 seconds: a piece across that counts nothing) */
	if (us > 0.0 && us < 1e6)
		__atomic_add_fetch(&l->ns, (unsigned long)(us * 1000.0), __ATOMIC_RELAXED);
}

static void piece_block(struct sched_block *block, struct sched_thread *self)
{
	struct frame_loop *l = block->data;

	(void)self;
	piece_run(l, block->first, block->count);
}

int frame_loop_can(void)
{
	return job_sched_frame_is_open() && job_sched_made() > 1;
}

int frame_loop_start(int loop, const char *name, frame_loop_proc proc, void *data, long count)
{
	struct frame_loop *l = loop_of(loop);
	const int most = job_sched_made() * PIECES_A_THREAD;
	const float item_ns = job_sched_kind_ns(loop);
	long piece = count;

	if (!frame_loop_can())
		return 0;
	frame_loop_finish(loop);
	if (count <= 0)
		return 1;
	/* (each thread's state is looked up by its slot from here to the frame's end, as while the drawing's blocks run) */
	draw_blocks_drawing_begin();
	l->name = name, l->proc = proc, l->data = data, l->count = count, l->ns = 0, l->group = 0;
	if (item_ns > 0.0f)
	{
		piece = (long)((float)job_sched_target_ns(job_sched_overhead_ns(), 0) / item_ns) + 1;
		if (piece < (count + most - 1) / most)
			piece = (count + most - 1) / most;
	}
	/* (too little to share, or not measured yet: here) */
	if (piece * 2 > count)
		piece_run(l, 0, count);
	else
	{
		struct sched_graph graph = { l->blocks, 0 };
		long first;

		memset(l->blocks, 0, sizeof(l->blocks));
		for (first = 0; first < count; first += piece)
		{
			struct sched_block *block = &l->blocks[graph.count++];

			block->proc = piece_block;
			block->data = l;
			block->first = (int)first;
			block->count = (int)(first + piece < count ? piece : count - first);
			block->kind = (unsigned char)loop;
			block->cost_ns = (unsigned int)((float)block->count * item_ns);
		}
		job_sched_priorities(&graph);
		l->group = job_sched_frame_add(&graph, -1);
		if (!l->group)
			job_sched_frame_inline(&graph);   /* (no room in the frame's graph: here, in order) */
	}
	return 1;
}

void frame_loop_finish(int loop)
{
	struct frame_loop *l = loop_of(loop);

	if (!l->count)
		return;
	/* (each try says a FAULT line when no block of the frame was done for two seconds; the pieces write what is read next) */
	while (l->group && !job_sched_frame_wait(l->group, 0))
		;
	job_sched_kind_measured(loop, (unsigned long)l->count, l->ns);
	l->count = 0;
	l->group = 0;
}

int frame_loop_run(int loop, const char *name, frame_loop_proc proc, void *data, long count)
{
	if (!frame_loop_start(loop, name, proc, data, count))
		return 0;
	frame_loop_finish(loop);
	return 1;
}
