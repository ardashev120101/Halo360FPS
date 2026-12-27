/*
JOB_SCHED_FRAME.INC (included by job_sched.c, whose statics it uses)

Halo 360 FPS draw-blocks (2026-12-18, design G1): the frame's one graph. Open from
the frame's start to the end of its drawing; the tick's graphs (job_sched_run) join it as groups and are waited for
by group, so the game's thread goes on with its serial steps while blocks added for later (the drawing's) still wait
or run. Blocks never move: an index is a block's name for the whole frame.

An event is a list of blocks held back until the caller reaches a point of its serial code (the portal walk done, the
window's camera set): job_sched_frame_add puts a graph's first blocks on it, job_sched_frame_signal pushes them. A
held block is not counted as done, so the close (which must not wait for ever) first lets every event go, said in a
FAULT line: an event never signalled is a caller that skipped its point.

When the array is full and every block added so far is done (no event holds any), the array starts again from 0 (the
frame's tick graphs before any drawing block). Otherwise job_sched_run's graph runs in order on the caller
(job_sched_frame_inline), counted.
*/

#define FRAME_BLOCKS DEQUE          /* (block numbers live in the deques: at most DEQUE) */
#define FRAME_GROUPS 64
#define FRAME_EVENTS 16
#define FRAME_EVENT_ITEMS 64

static struct
{
	int open;
	struct sched_block *blocks;      /* FRAME_BLOCKS, on lines of their own */
	int count;                       /* blocks added since the array (re)started */
	unsigned long base;              /* the slots' done counts summed when the array (re)started */
	int groups;
	struct { volatile int left; char room[LINE - sizeof(int)]; } *group_left;   /* FRAME_GROUPS lines */
	int events;
	struct { int signalled, count; int items[FRAME_EVENT_ITEMS]; } event[FRAME_EVENTS];
	/* the caller's counts since the last line */
	unsigned long frames, groups_added, blocks_added, events_made, restarts, inlined, caller_blocks, faults;
	tick_t waited, helped;
	/* (phase 1 measurement, 2026-12-19) each group's blocks, kind (its first block's), when it was added; when its last
	block ended (written by that block's thread before the count that ends the group) */
	int group_base[FRAME_GROUPS], group_count[FRAME_GROUPS];
	unsigned char group_kind[FRAME_GROUPS];
	unsigned int group_added_at[FRAME_GROUPS];
	volatile unsigned int group_done_at[FRAME_GROUPS];
	/* the caller's waits by cause: the kind of the group waited for (0 .. SCHED_KINDS - 1), the close (CAUSE_CLOSE):
	waits, the wait's time in all, in its own blocks, idle (the rest), idle after the word moved (its own
	wake latency); for the groups: from added to the last block's end (span), the longest chain of measured block times
	(chain), the blocks' time summed (work) */
	struct
	{
		unsigned long waits;
		tick_t wall, own, idle, wake, span, chain, work;
	} cause[SCHED_KINDS + 1];
} fg;
#define CAUSE_CLOSE SCHED_KINDS

static void frame_block_done(struct sched_block *block)
{
	if (block->group > 0 && block->group < FRAME_GROUPS && fg.group_left)
	{
		/* (each block's end time before its count, so the caller that sees the group done (acquire) reads the last
		count's, or one written a moment before it: a measure, not a rule) */
		__atomic_store_n(&fg.group_done_at[block->group], (unsigned int)ticks(), __ATOMIC_RELAXED);
		if (__atomic_sub_fetch(&fg.group_left[block->group].left, 1, __ATOMIC_ACQ_REL) == 0 && sc.word_mode == 2)
		{
			/* (the group is done: the caller may be waiting for it, and this loop may go on to other blocks for long) */
			SAID_BEFORE_LOOKING();
			if (__atomic_load_n(&sc.caller_waits, __ATOMIC_RELAXED))
				epoch_move();
		}
	}
}

int job_sched_frame_is_open(void) { return fg.open; }

double job_sched_now_us(void) { return (double)ticks() / TICKS_PER_US; }

struct sched_block *job_sched_current_block(void)
{
	return current_block;
}

int job_sched_frame_open(void)
{
	if (!sc.lanes || fg.open)
		return fg.open;
	if (!fg.blocks)
	{
		void *memory = malloc(sizeof(struct sched_block) * FRAME_BLOCKS + LINE);
		void *lines = malloc((size_t)LINE * (FRAME_GROUPS + 1));

		if (!memory || !lines)
		{
			free(memory), free(lines);
			return 0;
		}
		fg.blocks = (struct sched_block *)(((unsigned long)memory + LINE - 1) & ~(unsigned long)(LINE - 1));
		fg.group_left = (void *)(((unsigned long)lines + LINE - 1) & ~(unsigned long)(LINE - 1));
		memset(fg.group_left, 0, (size_t)LINE * FRAME_GROUPS);
	}
	fg.count = 0;
	fg.groups = 0;
	fg.events = 0;
	fg.base = done_sum();
	fg.frames++;
	__atomic_store_n(&sc.allowed, (1u << sc.made) - 1, __ATOMIC_RELAXED);
	__atomic_store_n(&sc.blocks, fg.blocks, __ATOMIC_RELEASE);
	__atomic_store_n(&sc.active, 1, __ATOMIC_RELEASE);
	if (word_mode())
		epoch_move();
	fg.open = 1;
	return 1;
}

int job_sched_frame_event(void)
{
	if (!fg.open || fg.events >= FRAME_EVENTS)
		return -1;
	fg.event[fg.events].signalled = 0;
	fg.event[fg.events].count = 0;
	fg.events_made++;
	return fg.events++;
}

/* (the caller) blocks ready now onto its own deque, the longest chain first: a deque's oldest is taken
first, by the loops and by the caller while it waits (take_up_to) */
static void frame_push(const int *items, int count)
{
	int order[FRAME_EVENT_ITEMS > 256 ? FRAME_EVENT_ITEMS : 256], n = 0, i;

	for (i = 0; i < count && n < (int)(sizeof(order) / sizeof(order[0])); i++)
	{
		int item = items[i], at = n++;

		while (at > 0 && fg.blocks[order[at - 1]].priority < fg.blocks[item].priority)
		{
			order[at] = order[at - 1];
			at--;
		}
		order[at] = item;
	}
	for (i = 0; i < n; i++)
	{
		fg.blocks[order[i]].ready_at = (unsigned int)ticks();
		push(&sc.lanes[0], order[i]);
	}
	if (n && word_mode())
		wake_idlers();
}

/* every block added so far done and none held: the array can start again */
static int frame_idle(void)
{
	int e;

	for (e = 0; e < fg.events; e++)
		if (!fg.event[e].signalled && fg.event[e].count)
			return 0;
	return done_sum() - fg.base >= (unsigned long)fg.count;
}

int job_sched_frame_add(const struct sched_graph *graph, int after_event)
{
	int i, base, group, roots[256], root_count = 0;

	if (!fg.open || graph->count <= 0 || graph->count > FRAME_BLOCKS)
		return 0;
	if (fg.count + graph->count > FRAME_BLOCKS || fg.groups + 1 >= FRAME_GROUPS)
	{
		if (!frame_idle())
			return 0;
		/* (everything before is done: numbers and groups start again) */
		fg.count = 0;
		fg.groups = 0;
		fg.base = done_sum();
		fg.restarts++;
	}
	base = fg.count;
	group = ++fg.groups;
	__atomic_store_n(&fg.group_left[group].left, graph->count, __ATOMIC_RELAXED);
	fg.group_base[group] = base, fg.group_count[group] = graph->count;
	fg.group_kind[group] = graph->blocks[0].kind & (SCHED_KINDS - 1);
	fg.group_added_at[group] = (unsigned int)ticks();
	for (i = 0; i < graph->count; i++)
	{
		struct sched_block *block = &fg.blocks[base + i];
		int k;

		*block = graph->blocks[i];
		for (k = 0; k < block->successor_count; k++)
			block->successors[k] += base;
		block->group = group;
		block->pending = block->predecessors;
	}
	fg.count += graph->count;
	fg.groups_added++;
	fg.blocks_added += (unsigned long)graph->count;
	for (i = 0; i < graph->count; i++)
	{
		if (graph->blocks[i].predecessors)
			continue;
		if (after_event >= 0 && after_event < fg.events && !fg.event[after_event].signalled)
		{
			if (fg.event[after_event].count < FRAME_EVENT_ITEMS)
			{
				fg.event[after_event].items[fg.event[after_event].count++] = base + i;
				continue;
			}
			/* (no room on the event: this block waits for nothing; a FAULT, as the plant would show it) */
			if (fg.faults++ < 20)
				platform_log("jobs: sched: frame: FAULT: event %d full, block %d not held", after_event, base + i);
		}
		if (root_count == (int)(sizeof(roots) / sizeof(roots[0])))
		{
			frame_push(roots, root_count);
			root_count = 0;
		}
		roots[root_count++] = base + i;
	}
	frame_push(roots, root_count);
	return group;
}

void job_sched_frame_inline(const struct sched_graph *graph)
{
	int i;

	fg.inlined++;
	for (i = 0; i < graph->count; i++)
		if (graph->blocks[i].proc)
		{
			/* (as execute: the caller's slot and its current block, for code that asks which block it is) */
			int was = current_slot;

			current_slot = 0;
			frame_current[0] = &graph->blocks[i];
			current_block = &graph->blocks[i];
			graph->blocks[i].proc(&graph->blocks[i], &sc.lanes[0]);
			current_block = NULL;
			frame_current[0] = NULL;
			current_slot = was;
		}
}

void job_sched_frame_signal(int event)
{
	if (!fg.open || event < 0 || event >= fg.events || fg.event[event].signalled)
		return;
	fg.event[event].signalled = 1;
	frame_push(fg.event[event].items, fg.event[event].count);
}

/* the caller has waited in vain: which blocks run, since when, and the calls they are inside of (Halo 360 FPS, 2026-12-22: a
block that never ended was only seen by what its data did to it once the step had gone on without it, The Pillar of Autumn) */
#ifdef HALO_XENON
int xenon_thread_calls(const char *role, unsigned long *calls, int most, int *moves);   /* xbox360/system/xenon_threads.c */
#endif
#define HANG_PROCS 4
static void (*hang_procs[HANG_PROCS])(const struct sched_block *block, int slot);

void job_sched_on_hang(void (*proc)(const struct sched_block *block, int slot))
{
	int index;

	for (index = 0; index < HANG_PROCS && hang_procs[index]; index++)
		;
	if (index < HANG_PROCS)
		hang_procs[index] = proc;
}

static void hang_procs_call(const struct sched_block *block, int slot)
{
	int index;

	for (index = 0; index < HANG_PROCS && hang_procs[index]; index++)
		hang_procs[index](block, slot);
}

static void hang_lines(void)
{
	int slot;

	for (slot = 1; slot < job_sched_made(); slot++)
	{
		const struct sched_block *block = __atomic_load_n(&frame_current[slot], __ATOMIC_RELAXED);
		char text[260];
		int at = 0, moves = 1;

		if (!block)
			continue;
#ifdef HALO_XENON
		{
			unsigned long calls[22];
			char role[16];
			int count, index;

			snprintf(role, sizeof(role), "job worker %d", slot);
			count = xenon_thread_calls(role, calls, 22, &moves);
			for (index = 0; index < count && at < (int)sizeof(text) - 12; index++)
				at += snprintf(text + at, sizeof(text) - (size_t)at, " %08lx", calls[index]);
		}
#endif
		text[at] = 0;
		platform_log("jobs: sched: thread %d is in a block of kind %d, items %d and %d more, data %p, for %.0f ms; its calls%s:%s", slot,
			(int)block->kind, block->first, block->count, block->data,
			(double)(ticks() - frame_current_began[slot]) / TICKS_PER_US / 1000.0,
			moves ? "" : " (nothing moves on its stack: perhaps those of earlier work)", at ? text : " not known");
		hang_procs_call(block, slot);
	}
	hang_procs_call(NULL, 0);
}

/* (xbox360/crash/xenon_stands.c: no picture for seconds, whoever waits) the same lines */
void job_sched_hang_tell(void)
{
	hang_lines();
}

/* (the caller) helps until `done()` says so or limit_us passes, with blocks of groups up to `group`; its time counted under
`cause` */
static int frame_help_until(int (*done)(int), int argument, int group, unsigned long limit_us, int cause)
{
	struct sched_thread *self = &sc.lanes[0];
	tick_t began = ticks(), last_change = began, own = 0, wake_before = self->sleep_ready_ticks;
	unsigned long last = done_sum();
	int low = 0, result = 1;

	if (!limit_us)
		limit_us = (unsigned long)FAULT_US;
	for (;;)
	{
		unsigned int seen = __atomic_load_n(&sc.epoch, __ATOMIC_ACQUIRE);
		unsigned long now_done;
		int item;

		if (done(argument))
			break;
		item = take_up_to(self, group);
		if (item >= 0)
		{
			tick_t at = ticks();

			if (low)
				priority_own(), low = 0;
			execute(self, item);
			fg.caller_blocks++;
			fg.helped += ticks() - at;
			own += ticks() - at;
			continue;
		}
		now_done = done_sum();
		if (now_done != last)
			last = now_done, last_change = ticks();
		else if ((double)(ticks() - last_change) / TICKS_PER_US > (double)limit_us)
		{
			sc.faults++;
			if (fg.faults++ < 20)
			{
				platform_log("jobs: sched: frame: FAULT: no block done for %lu us while the caller waited", limit_us);
				hang_lines();
			}
			result = 0;
			break;
		}
		if (sc.word_mode == 2)
		{
			/* (also as one of the idle: a loop that makes blocks ready wakes those) */
			__atomic_store_n(&sc.caller_waits, 1, __ATOMIC_SEQ_CST);
			__atomic_add_fetch(&sc.idlers, 1, __ATOMIC_SEQ_CST);
			SAID_BEFORE_LOOKING();
			item = done(argument) ? -1 : take_up_to(self, group);
			if (item < 0 && !done(argument))
			{
				self->polls++;
				word_wait_timed(self, seen, 100000);
			}
			__atomic_sub_fetch(&sc.idlers, 1, __ATOMIC_SEQ_CST);
			__atomic_store_n(&sc.caller_waits, 0, __ATOMIC_SEQ_CST);
			if (item >= 0)
			{
				tick_t at = ticks();

				execute(self, item);
				fg.caller_blocks++;
				fg.helped += ticks() - at;
				own += ticks() - at;
			}
			continue;
		}
		if (!low)
			priority_low(), low = 1;
		self->polls++;
		nap(NAP_POLL);
	}
	if (low)
		priority_own();
	{
		tick_t wall = ticks() - began;

		fg.waited += wall;
		fg.cause[cause].waits++;
		fg.cause[cause].wall += wall;
		fg.cause[cause].own += own;
		fg.cause[cause].idle += wall > own ? wall - own : 0;
		fg.cause[cause].wake += self->sleep_ready_ticks - wake_before;
	}
	return result;
}

/* (a group done: its span, its longest chain of measured block times, its work, under its kind. Successors come after
their predecessors in the group (job_sched_priorities' rule), so one pass from the end) */
static void frame_group_measure(int group)
{
	static unsigned int longest[FRAME_BLOCKS];
	int base = fg.group_base[group], count = fg.group_count[group], i, k;
	unsigned int chain = 0;
	tick_t work = 0;
	int cause = fg.group_kind[group];

	for (i = base + count - 1; i >= base; i--)
	{
		struct sched_block *block = &fg.blocks[i];
		unsigned int after = 0;

		for (k = 0; k < block->successor_count; k++)
		{
			int s = block->successors[k];

			if (s > i && s < base + count && longest[s] > after)
				after = longest[s];
		}
		longest[i] = block->ran_ticks + after;
		if (longest[i] > chain)
			chain = longest[i];
		work += block->ran_ticks;
	}
	fg.cause[cause].chain += chain;
	fg.cause[cause].work += work;
	fg.cause[cause].span += (unsigned int)(__atomic_load_n(&fg.group_done_at[group], __ATOMIC_RELAXED) -
		fg.group_added_at[group]);
}

static int group_done(int group)
{
	return __atomic_load_n(&fg.group_left[group].left, __ATOMIC_ACQUIRE) <= 0;
}

int job_sched_frame_wait(int group, unsigned long limit_us)
{
	int result;

	if (!fg.open || group <= 0 || group >= FRAME_GROUPS)
		return 1;
	result = frame_help_until(group_done, group, group, limit_us, fg.group_kind[group]);
	if (result)
		frame_group_measure(group);
	return result;
}

static int all_done(int unused)
{
	(void)unused;
	return done_sum() - fg.base >= (unsigned long)fg.count;
}

void job_sched_frame_close(void)
{
	int e;

	if (!fg.open)
		return;
	for (e = 0; e < fg.events; e++)
		if (!fg.event[e].signalled && fg.event[e].count)
		{
			if (fg.faults++ < 20)
				platform_log("jobs: sched: frame: FAULT: event %d never signalled (%d blocks held): let go at the close",
					e, fg.event[e].count);
			job_sched_frame_signal(e);
		}
	/* (nothing goes on without a block that still runs: it would find its data moved under it, Halo 360 FPS 2026-12-22) */
	while (!frame_help_until(all_done, 0, FRAME_GROUPS, 0, CAUSE_CLOSE))
		;
	__atomic_store_n(&sc.active, 0, __ATOMIC_RELEASE);
	fg.open = 0;
}

/* job_sched_run's way into the open graph: 1 done so */
static int frame_graph_run(struct sched_graph *graph)
{
	int group;

	if (!fg.open)
		return 0;
	group = job_sched_frame_add(graph, -1);
	if (!group)
		job_sched_frame_inline(graph);
	else
		while (!job_sched_frame_wait(group, 0))
			;
	return 1;
}

void job_sched_frame_line(void)
{
	if (!fg.frames)
		return;
	platform_log("jobs: sched: frame graph: %lu frames, %lu groups, %lu blocks, %lu events, restarts %lu, run in order %lu; "
		"the caller ran %lu blocks (%.0f us a frame) and waited %.0f us a frame in all; faults %lu",
		fg.frames, fg.groups_added, fg.blocks_added, fg.events_made, fg.restarts, fg.inlined, fg.caller_blocks,
		(double)fg.helped / TICKS_PER_US / fg.frames, (double)fg.waited / TICKS_PER_US / fg.frames, fg.faults);
	{
		/* (phase 1: the caller's waits by cause, us a frame; for groups also their span, chain and work a frame) */
		int c;
		double per = TICKS_PER_US * (double)fg.frames;

		for (c = 0; c <= CAUSE_CLOSE; c++)
			if (fg.cause[c].waits)
			{
				if (c == CAUSE_CLOSE)
					platform_log("jobs: sched: frame wait at the close: %.2f a frame, us a frame: in all %.0f, own blocks %.0f, "
						"idle %.0f (after the word moved %.0f)", (double)fg.cause[c].waits / fg.frames,
						fg.cause[c].wall / per, fg.cause[c].own / per, fg.cause[c].idle / per, fg.cause[c].wake / per);
				else
					platform_log("jobs: sched: frame wait for kind %d: %.2f a frame, us a frame: in all %.0f, own blocks %.0f, "
						"idle %.0f (after the word moved %.0f); its groups: span %.0f, chain %.0f, work %.0f",
						c, (double)fg.cause[c].waits / fg.frames, fg.cause[c].wall / per, fg.cause[c].own / per,
						fg.cause[c].idle / per, fg.cause[c].wake / per, fg.cause[c].span / per,
						fg.cause[c].chain / per, fg.cause[c].work / per);
			}
		memset(fg.cause, 0, sizeof(fg.cause));
	}
	fg.frames = fg.groups_added = fg.blocks_added = fg.events_made = fg.restarts = fg.inlined = fg.caller_blocks = 0;
	fg.helped = fg.waited = 0;
}
