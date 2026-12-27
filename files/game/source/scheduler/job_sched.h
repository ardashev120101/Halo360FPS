/*
JOB_SCHED.H

Halo 360 FPS (2026-12-17, step 2 of its path): the core of the
frame's scheduler. A graph of small blocks; each block runs once all its predecessors are done. Every thread runs the
same loop: take a block from its own deque (newest first), else steal one (oldest first) from another thread's, else
poll at low priority. No joins and no lock: each block has a dependency counter, and the thread that brings a
successor's counter to 0 runs it next itself (the ready successor with the longest chain left; the others go to its
deque, longest last, so it takes them first). Each thread has its own list of changes (key, value), merged after the
graph in key order, never in finish order: one thread and six give the same result.

THE API (phase 1, 2026-12-19): this
header is the one thing the levels above (the tick's blocks, the drawing's blocks, our drawing layer, xbox360/graphics,
the console's start and stop) may use. Before changing a call, find every caller (that page's search) and change them
with their tests in the same commit. What a caller may assume:
- slot 0 is the caller (the game's thread): only it opens, adds to, signals, waits for and closes the frame's graph and
  runs job_sched_run; a block's proc may run on any slot that takes blocks, the caller's included, so per-slot state
  goes through job_sched_current_slot, never a fixed thread;
- a block starts only after every predecessor's proc returned and sees their writes; it runs exactly once; nothing
  else is ordered;
- every wait is bounded or says a FAULT line (2 s without progress);
- job_sched_stop at the program's end only, with no graph open.
Fields of struct sched_block a caller sets: proc, data, first, count, kind, cost_ns, successors, successor_count,
predecessors; the scheduler's own: priority (job_sched_priorities), pending, group, ready_at, ran_ticks.
*/

#ifndef __JOB_SCHED_H
#define __JOB_SCHED_H

/* (the small tests on the Mac compile these files without the game's prefix, which says it for the game) */

#include <stdlib.h>

#define SCHED_SLOTS 6              /* one per hardware thread; slot 0 is the caller's (the game's thread) */
#define SCHED_SUCCESSORS 8         /* a block's successors at most (more: put a block between) */
#define SCHED_KINDS 16

struct sched_thread;

struct sched_block
{
	void (*proc)(struct sched_block *block, struct sched_thread *self);
	void *data;
	int first, count;
	int successors[SCHED_SUCCESSORS];
	unsigned char successor_count;
	unsigned char kind;               /* 0 .. SCHED_KINDS - 1: its measured cost is kept by kind */
	unsigned short predecessors;      /* how many blocks it comes after (set by the graph's maker) */
	unsigned int cost_ns;             /* expected cost (from the kind's measured means) */
	unsigned int priority;            /* its cost plus its longest successor chain (job_sched_priorities) */
	int pending;                      /* predecessors not done yet (atomic; set by job_sched_run) */
	int group;                        /* (the frame's graph: its group, set by job_sched_frame_add; 0 none) */
	/* (the scheduler's own, never set by a caller; phase 1 measurement, 2026-12-19: when the block became ready and how
	long its proc ran, in the scheduler's clock's lower 32 bits) */
	unsigned int ready_at, ran_ticks;
};

struct sched_graph
{
	struct sched_block *blocks;
	int count;
};

/* makes the loops of slots 1 .. threads - 1 (each on its own hardware thread on the console); the number made */
int job_sched_start(int threads);
/* ends them and waits until each has left */
void job_sched_stop(void);

/* runs the graph and returns when every block is done. The calling thread is slot 0. allowed: a mask of the slots
that take blocks (bit 0: the caller; 0 means all made). The caller takes blocks only if bit 0 is in allowed. */
void job_sched_run(struct sched_graph *graph, unsigned int allowed);

/* priorities: each block's cost plus its longest chain of successors (bottom level). Successors must have higher
indices than their predecessors (the maker's order) */
void job_sched_priorities(struct sched_graph *graph);

/* the calling thread's slot (0 .. SCHED_SLOTS - 1) in a block's proc */
int job_sched_slot(const struct sched_thread *self);

/* the calling thread's slot while it runs a block (-1 outside one): for code a block calls that has no `self` */
int job_sched_current_slot(void);
/* whether the loops are made (job_sched_start) */
int job_sched_made(void);

/* the change lists' memory, made when first asked for (1 made); without it posts are dropped and the merge is empty */
int job_sched_changes_make(void);

/* a change for the merge (a block's write to shared state, done later in key order) */
void job_sched_post(struct sched_thread *self, unsigned int key, unsigned int value);
/* every thread's changes, in key order (equal keys: the slot's order is not used; keys must be unique), to apply();
the lists are emptied. Returns the number applied */
unsigned long job_sched_merge(void (*apply)(unsigned int key, unsigned int value, void *data), void *data);

/* ---------- block sizes from measurements (redesign section 4): not one block per object or character; small items
are merged into one block and an item much longer than the target is split into its kind's sub-blocks */

#define SCHED_OVERHEAD_SHARE 20   /* a block at least 20 times its overhead: overhead at most 5% (the tuning rule) */

struct sched_range { int first, count; unsigned int cost_ns; int split; };

/* a kind's measured time: items done in ns (from the blocks' own times); its mean an item, recent ones weighing more */
void job_sched_kind_measured(int kind, unsigned long items, unsigned long ns);
float job_sched_kind_ns(int kind);
/* the measured overhead a block (take, successors' counters, pushes, count), mean over every block run */
unsigned int job_sched_overhead_ns(void);
/* the target block time: SCHED_OVERHEAD_SHARE x the overhead, at most a quarter of the critical chain's slack (0: none) */
unsigned int job_sched_target_ns(unsigned int overhead_ns, unsigned int chain_slack_ns);
/* items [0, count) with their expected costs cut into ranges of about target_ns, in order: consecutive small items
merged; an item over 2 x target alone, with split set. Returns the ranges made (at most `most`) */
int job_sched_cut(const unsigned int *cost_ns, int count, unsigned int target_ns, struct sched_range *out, int most);

/* ---------- the frame's graph (draw-blocks, 2026-12-18): one graph open for the
whole frame, so that the tick's blocks and the drawing's are in one graph and a drawing block waits only for what it
reads. Only the caller (slot 0, the game's thread) opens, adds, signals, waits and closes. While it is open,
job_sched_run adds its graph as a group and waits for that group only. An event is a block with no work that the
caller completes at a point of its serial code (job_sched_frame_signal); blocks added after it can name it. */

/* opens the frame's graph (the loops made): 1, else 0 (then nothing is open and job_sched_run is as before) */
int job_sched_frame_open(void);
int job_sched_frame_is_open(void);
/* a new event: its block number (pending until signalled), or -1 (no room) */
int job_sched_frame_event(void);
/* the graph's blocks join the frame's graph as a new group (successors numbered within the graph, as for
job_sched_run); its blocks with no predecessor wait for `after_event` if it is >= 0 (an event not yet signalled).
Returns the group (>= 1), or 0 when there is no room: the caller then runs the blocks itself (job_sched_frame_inline) */
int job_sched_frame_add(const struct sched_graph *graph, int after_event);
/* the caller's way out when job_sched_frame_add found no room: the graph's blocks in order on this thread */
void job_sched_frame_inline(const struct sched_graph *graph);
/* the caller reached the event's point */
void job_sched_frame_signal(int event);
/* the caller helps (takes blocks) until the group is done; 1 done, 0 not in limit_us (a FAULT line; 0: 2 s) */
int job_sched_frame_wait(int group, unsigned long limit_us);
/* every block added is done (the caller helps), the graph closed */
void job_sched_frame_close(void);
/* the block the calling thread runs (any slot, the caller included), or NULL */
struct sched_block *job_sched_current_block(void);
/* no block was done for two seconds while the caller waited: proc is called for every block that still runs, after its line and
with its thread's slot, and once more with NULL after all of them, for what else is to be said then. Four such at most */
void job_sched_on_hang(void (*proc)(const struct sched_block *block, int slot));
/* those lines now, for whoever finds that the game stands still in another way (xbox360/crash/xenon_stands.c) */
void job_sched_hang_tell(void);
/* the scheduler's clock in microseconds (for timing blocks against the frame's points) */
double job_sched_now_us(void);
/* the frame's counts since the last call, as a line (groups, events, blocks, the caller's helping and waiting) */
void job_sched_frame_line(void);

/* counts: blocks and microseconds by kind and slot since the last call, steals, polls */
void job_sched_lines(void);

#endif
