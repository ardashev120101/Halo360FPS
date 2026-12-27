/*
JOB_SCHED.C

Halo 360 FPS (2026-12-17): job_sched.h, the frame scheduler's core.

Per-thread deques of block numbers (Chase and Lev, with the memory orders of Le, Pop, Cohen and Zappa Nardelli for
POWER): the owner pushes and takes the newest, a thief takes the oldest. A deque's top and bottom are
never reset, so a thief's stale compare-and-swap always fails. Each slot's state is on lines of its own (the Xbox
360's 128-byte lines): the deque's two ends, its items, and the owner's counts and change list.

A block's end: one atomic decrement of each successor's counter; the successors that reach 0 are ready: the one with
the longest chain left runs next on this thread (no hand-out, no wake-up), the others go to its deque in rising
priority (the newest, taken first by the owner, is the longest). Completion is counted per slot (each owner writes
its own count, released after its block's writes) and summed by the caller: no line written by every thread.

Waiting: a thread with nothing to take polls at low priority (console: "or 1,1,1" and a nap of a few "or 31,31,31"
turns, which leaves the core to its partner thread) and goes back to its
own priority only once it holds a block. With no graph running it naps long. Every wait has a bound: a graph with no
block done for 2 s ends the wait with a FAULT line.

The change lists: each slot's (key, value) pairs, merged after the graph by a radix sort on the key (two 16-bit
passes, stable), so the order applied is the keys' whatever thread made them.

Not yet: co-threads (the console's services sharing a hardware thread) are not given turns here; nothing in the
game calls this yet (step 3 of the redesign's path).
*/
#ifndef HALO_XENON
#define _POSIX_C_SOURCE 200112L
#endif
#ifdef __APPLE__
#define _DARWIN_C_SOURCE   /* (clock_gettime_nsec_np) */
#endif
#include <pthread.h>
#include <sched.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "job_sched.h"

void platform_log(char const *format, ...);

#ifdef HALO_XENON
#include "xbox360/graphics/xenon_split_draw_asm.h"
extern void xenon_thread_next(const char *role);
extern void xenon_thread_own_priority(void);
#define TICKS_PER_US 49.875
typedef unsigned long tick_t;      /* (the time base's lower 32 bits: differences only) */
static tick_t ticks(void) { return ticks_now(); }
static void priority_low(void) { __asm__ volatile("or 1,1,1"); }
static void priority_own(void) { xenon_thread_own_priority(); }
static void nap(int turns)
{
	for (; turns > 0; turns--)
		__asm__ volatile("or 31,31,31");
}
static void nap_between(void)
{
	/* (a wait in the console's thread code: gives the game's thread its network hook on hardware thread 0) */
	struct timespec t = { 0, 1000000 };

	nanosleep(&t, NULL);
}
/* the word wait (HALO_XENON_SCHED_WAIT=word): at low priority, looking at one word; the threads sharing this
hardware thread (sound, loader, T1) get their turns when their own words change (xenon_waits.c). Returns when the
word is not `seen`, or after `limit_us` (0: no limit) */
#include "xbox360/system/xenon_waits.h"
static void word_wait(const volatile unsigned int *word, unsigned int seen, unsigned long limit_us)
{
	unsigned long long deadline = 0;

	if (limit_us)
	{
		unsigned int upper, lower, again;

		do
		{
			__asm__ volatile("mftbu %0" : "=r"(upper));
			__asm__ volatile("mftbl %0" : "=r"(lower));
			__asm__ volatile("mftbu %0" : "=r"(again));
		} while (upper != again);
		deadline = (((unsigned long long)upper << 32) | lower) + (unsigned long long)((double)limit_us * TICKS_PER_US);
	}
	xenon_wait_word(XW_SCHED, (const volatile uint32_t *)word, seen, deadline);
}
#else
#define TICKS_PER_US 1000.0
typedef unsigned long long tick_t;
#ifdef __APPLE__
/* (macOS's CLOCK_MONOTONIC counts whole microseconds; this one nanoseconds) */
static tick_t ticks(void) { return (tick_t)clock_gettime_nsec_np(CLOCK_UPTIME_RAW); }
#else
static tick_t ticks(void)
{
	struct timespec t;

	clock_gettime(CLOCK_MONOTONIC, &t);
	return (tick_t)t.tv_sec * 1000000000ull + (tick_t)t.tv_nsec;
}
#endif
static void priority_low(void) { }
static void priority_own(void) { }
static void nap(int turns) { (void)turns; sched_yield(); }
static void word_wait(const volatile unsigned int *word, unsigned int seen, unsigned long limit_us)
{
	struct timespec began, now;

	clock_gettime(CLOCK_MONOTONIC, &began);
	while (__atomic_load_n(word, __ATOMIC_ACQUIRE) == seen)
	{
		sched_yield();
		if (limit_us)
		{
			clock_gettime(CLOCK_MONOTONIC, &now);
			if ((now.tv_sec - began.tv_sec) * 1000000L + (now.tv_nsec - began.tv_nsec) / 1000L > (long)limit_us)
				return;
		}
	}
}
static void nap_between(void)
{
	struct timespec t = { 0, 1000000 };

	nanosleep(&t, NULL);
}
#endif

#define LINE 128
#define DEQUE 4096                  /* block numbers a deque holds (a graph's blocks at most) */
#define CHANGES 16384               /* entries in a slot's change list */
#define NAP_POLL 4                  /* turns a poll naps while a graph runs: pick-up 60-80 ns (threadbench) */
#define NAP_IDLE 16384              /* and with no graph */
#define FAULT_US 2000000.0
#define PICK_BUCKETS 12             /* pick-up: < 1, 2, 4 ... 1024 us, longer */

struct change { unsigned int key, value; };

struct sched_thread
{
	/* the deque: thieves' end, owner's end, items */
	volatile long top __attribute__((aligned(LINE)));
	volatile long bottom __attribute__((aligned(LINE)));
	int items[DEQUE] __attribute__((aligned(LINE)));
	/* the owner's count of blocks done (read by the caller), alone on its line */
	volatile unsigned long done __attribute__((aligned(LINE)));
	/* the owner's own counts and list */
	unsigned long pops __attribute__((aligned(LINE)));
	unsigned long steals, polls, continued, overflow;
	unsigned long kind_blocks[SCHED_KINDS];
	tick_t kind_ticks[SCHED_KINDS];
	/* a block's cost beyond its proc: from the proc's end to its count (successors' counters, pushes) and the take
	that found it; with the blocks counted, the overhead a block the cutting rule uses */
	tick_t overhead_ticks;
	unsigned long overhead_blocks;
	/* (phase 1 measurement, 2026-12-19, the owner's, reset by job_sched_lines: the blocks' time; word waits ended by a
	change and the time from the change to the wake (asleep with work ready), and the rest of the time asleep (asleep
	with none); pick-up of taken blocks, from ready to start, by power-of-two microseconds) */
	tick_t sleep_ready_ticks, sleep_none_ticks, pick_ticks, window_block_ticks;
	unsigned long sleeps, picks, pick_hist[PICK_BUCKETS];
	struct change *changes;
	unsigned int change_count;
	int slot;
	volatile int left;
} __attribute__((aligned(LINE)));

static struct
{
	/* read by every loop, written only between graphs */
	struct sched_block *volatile blocks __attribute__((aligned(LINE)));
	volatile int active, stop;
	volatile unsigned int allowed;
	int made;
	struct sched_thread *lanes;
	void *lanes_memory;
	struct change *merge_a, *merge_b;
	unsigned int *radix_counts;      /* (65,536: kept off the program's static data) */
	unsigned long faults;
	/* the word wait (HALO_XENON_SCHED_WAIT=word): a thread with nothing to take waits for `epoch` to change instead
	of polling the deques. Whoever pushes blocks others could take, starts a graph or stops the loops adds one to it
	if anyone waits (`idlers`); a loop that runs out of blocks adds one if the caller waits for the graph's end.
	Each on its own line: read by all, written seldom */
	volatile unsigned int epoch __attribute__((aligned(LINE)));
	volatile int idlers __attribute__((aligned(LINE)));
	volatile int caller_waits __attribute__((aligned(LINE)));
	int word_mode __attribute__((aligned(LINE)));
	unsigned long wakes;
	/* the hardware thread of each loop slot */
	unsigned char place[SCHED_SLOTS];
	/* (when the word last moved: the wake latency's start; read by waking threads, written by movers) */
	volatile unsigned int epoch_at __attribute__((aligned(LINE)));
} sc;

/* (read once in job_sched_start, before the loops are made) */
static void word_mode_read(void)
{
	const char *text = getenv("HALO_XENON_SCHED_WAIT");

	sc.word_mode = text && !strcmp(text, "word") ? 2 : 1;
}
static int word_mode(void) { return sc.word_mode == 2; }

/* the word moves (a push, a graph, the stop): its time, for the waiters' wake latency */
static void epoch_move(void)
{
	__atomic_store_n(&sc.epoch_at, (unsigned int)ticks(), __ATOMIC_RELAXED);
	__atomic_add_fetch(&sc.epoch, 1, __ATOMIC_SEQ_CST);
}

/* A thread about to wait says so (idlers, caller_waits), then looks a last time for what it waits for; the other side makes
that true, then looks whether anyone said it waits. One of the two must see the other's word, so each needs a full barrier
between its store and its look: this processor lets a later load go before an earlier store is seen, sequentially
consistent or not on the store alone. Without it a wake was lost now and then and the wait lasted until something else
moved the word: the game's thread stood 34 ms at a culling done long before (the timeline of halo_dd9, a30, 2026-12-21) */
#define SAID_BEFORE_LOOKING() __atomic_thread_fence(__ATOMIC_SEQ_CST)

/* blocks were made takeable (or a graph began, or the loops stop): the waiting threads look again */
static void wake_idlers(void)
{
	__atomic_thread_fence(__ATOMIC_SEQ_CST);
	if (__atomic_load_n(&sc.idlers, __ATOMIC_RELAXED) > 0)
	{
		epoch_move();
		__atomic_add_fetch(&sc.wakes, 1, __ATOMIC_RELAXED);
	}
}

/* a word wait, timed: the part after the word moved counts as asleep with work ready, the rest as asleep with none */
static void word_wait_timed(struct sched_thread *self, unsigned int seen, unsigned long limit_us)
{
	tick_t began = ticks(), ended;

	word_wait(&sc.epoch, seen, limit_us);
	ended = ticks();
	self->sleeps++;
	if (__atomic_load_n(&sc.epoch, __ATOMIC_ACQUIRE) != seen)
	{
		unsigned int late = (unsigned int)ended - __atomic_load_n(&sc.epoch_at, __ATOMIC_RELAXED);

		/* (a move older than the wait's start, or a later one than the one that woke it: the whole wait or none) */
		if ((tick_t)late > ended - began)
			late = (unsigned int)(ended - began);
		self->sleep_ready_ticks += late;
		self->sleep_none_ticks += ended - began - late;
	}
	else
		self->sleep_none_ticks += ended - began;
}

static void pick_note(struct sched_thread *self, unsigned int late)
{
	double us = (double)late / TICKS_PER_US;
	int bucket = 0;

	while (bucket < PICK_BUCKETS - 1 && us >= (double)(1u << bucket))
		bucket++;
	self->pick_hist[bucket]++;
	self->pick_ticks += late;
	self->picks++;
}

/* ---------- the deque (owner: push, pop; anyone: steal). Its two counters never start again and go round after days of play:
only their difference is asked */

static void push(struct sched_thread *q, int item)
{
	long b = __atomic_load_n(&q->bottom, __ATOMIC_RELAXED);

	__atomic_store_n(&q->items[b & (DEQUE - 1)], item, __ATOMIC_RELAXED);
	__atomic_store_n(&q->bottom, b + 1, __ATOMIC_RELEASE);
}

static int pop(struct sched_thread *q)
{
	long b = __atomic_load_n(&q->bottom, __ATOMIC_RELAXED) - 1, t;
	int item;

	__atomic_store_n(&q->bottom, b, __ATOMIC_RELAXED);
	__atomic_thread_fence(__ATOMIC_SEQ_CST);
	t = __atomic_load_n(&q->top, __ATOMIC_RELAXED);
	if (b - t < 0)
	{
		__atomic_store_n(&q->bottom, b + 1, __ATOMIC_RELAXED);
		return -1;
	}
	item = __atomic_load_n(&q->items[b & (DEQUE - 1)], __ATOMIC_RELAXED);
	if (t == b)
	{
		/* (the last one: the owner and a thief race for it) */
		if (!__atomic_compare_exchange_n(&q->top, &t, t + 1, 0, __ATOMIC_SEQ_CST, __ATOMIC_RELAXED))
			item = -1;
		__atomic_store_n(&q->bottom, b + 1, __ATOMIC_RELAXED);
	}
	return item;
}

static int steal(struct sched_thread *q)
{
	long t = __atomic_load_n(&q->top, __ATOMIC_ACQUIRE), b;
	int item;

	__atomic_thread_fence(__ATOMIC_SEQ_CST);
	b = __atomic_load_n(&q->bottom, __ATOMIC_ACQUIRE);
	if (b - t <= 0)
		return -1;
	item = __atomic_load_n(&q->items[t & (DEQUE - 1)], __ATOMIC_RELAXED);
	if (!__atomic_compare_exchange_n(&q->top, &t, t + 1, 0, __ATOMIC_SEQ_CST, __ATOMIC_RELAXED))
		return -1;
	return item;
}

/* a block to run: the own deque's newest, else the oldest of the first other deque found with any (from the next
slot round: thieves spread over victims) */
static int take(struct sched_thread *self)
{
	int item = pop(self), step;

	if (item >= 0)
	{
		self->pops++;
		return item;
	}
	/* (a steal that loses its race to another taker says nothing about what is left: the round is made again while
	any deque looked non-empty, so -1 means every deque was seen empty: the word wait sleeps on that) */
	for (;;)
	{
		int lost = 0;

		for (step = 1; step < SCHED_SLOTS; step++)
		{
			struct sched_thread *victim = &sc.lanes[(self->slot + step) % SCHED_SLOTS];

			if (__atomic_load_n(&victim->bottom, __ATOMIC_RELAXED) - __atomic_load_n(&victim->top, __ATOMIC_RELAXED) <= 0)
				continue;
			item = steal(victim);
			if (item >= 0)
			{
				self->steals++;
				return item;
			}
			lost = 1;
		}
		if (!lost)
			return -1;
	}
}

/* the oldest block of a deque if it is of a group up to `group` (block numbers are the frame's array's, whose groups count
up): -1 none, -2 another took it meanwhile (look again) */
static int steal_up_to(struct sched_thread *q, int group)
{
	const struct sched_block *blocks = __atomic_load_n(&sc.blocks, __ATOMIC_ACQUIRE);
	long t = __atomic_load_n(&q->top, __ATOMIC_ACQUIRE), b;
	int item;

	__atomic_thread_fence(__ATOMIC_SEQ_CST);
	b = __atomic_load_n(&q->bottom, __ATOMIC_ACQUIRE);
	if (b - t <= 0)
		return -1;
	item = __atomic_load_n(&q->items[t & (DEQUE - 1)], __ATOMIC_RELAXED);
	/* (the number may be of a block taken meanwhile, whose place in the array is still there: then the exchange fails) */
	if (__atomic_load_n(&blocks[item].group, __ATOMIC_RELAXED) > group)
		return -1;
	return __atomic_compare_exchange_n(&q->top, &t, t + 1, 0, __ATOMIC_SEQ_CST, __ATOMIC_RELAXED) ? item : -2;
}

/* a block for the caller while it waits for a group of the frame's graph: the oldest first, as the loops take them from its
deque (frame_push: group after group, in each the longest chain first), and none of a later group's: such a block, newest
of all and so taken first, kept it 1 to 2 ms past what it waited for (2026-12-21) */
static int take_up_to(struct sched_thread *self, int group)
{
	int step, item, lost;

	do
	{
		lost = 0;
		for (step = 0; step < SCHED_SLOTS; step++)
		{
			item = steal_up_to(&sc.lanes[(self->slot + step) % SCHED_SLOTS], group);
			if (item >= 0)
			{
				step ? self->steals++ : self->pops++;
				return item;
			}
			lost |= item == -2;
		}
	}
	while (lost);
	return -1;
}

/* ---------- running blocks */

/* the calling thread's slot while it runs a block: -1 outside one (halo_side, tick_jobs.c) */
static __thread int current_slot = -1;
int job_sched_current_slot(void) { return current_slot; }
#ifdef HALO_XENON
/* the side a block's thread is on (halo_linux_source_fixups.h, halo_side_of): 1 + the slot, 0 outside a block and on the
game's thread, slot 0 (halo_side_rule.h) */
__thread int halo_side_here;
#define SIDE_HERE_SET(side) (halo_side_here = (side))
#else
#define SIDE_HERE_SET(side) ((void)0)
#endif


/* (the frame's graph, job_sched_frame.inc: the block each slot runs, and a block's group counted down) */
static struct sched_block *frame_current[SCHED_SLOTS];
static tick_t frame_current_began[SCHED_SLOTS];   /* (since when: hang_lines) */
static void frame_block_done(struct sched_block *block);

/* a loop's own sum of what blocks cost beside their work, and how many there were (job_sched_overhead_ns). Before the sum is full both are halved: the
mean stays, and leans to what was measured last. Without that it went over its 32 bits after two to five hours of play, read 0 from then on, and
all work was cut far too fine (Halo 360 FPS 2026-12-22). All loops' sums together still fit into one */
#define OVERHEAD_FULL ((tick_t)1 << 29)
static void overhead_note(struct sched_thread *self, tick_t took, unsigned long blocks)
{
	self->overhead_ticks += took;
	self->overhead_blocks += blocks;
	if (self->overhead_ticks >= OVERHEAD_FULL)
	{
		self->overhead_ticks /= 2;
		self->overhead_blocks /= 2;
	}
}
/* the block the calling thread runs, NULL outside one (job_sched_current_block: asked on every sprite) */
static __thread struct sched_block *current_block;

static void execute(struct sched_thread *self, int index)
{
	struct sched_block *blocks = __atomic_load_n(&sc.blocks, __ATOMIC_ACQUIRE);
	int taken = 1;   /* (the first block was taken from a deque: its pick-up is timed; the ones after it continue) */

	for (;;)
	{
		struct sched_block *block = &blocks[index];
		int ready[SCHED_SUCCESSORS], ready_count = 0, k, next;
		tick_t began = ticks(), ended;

		if (taken)
			pick_note(self, (unsigned int)began - block->ready_at), taken = 0;
		current_slot = self->slot;
		SIDE_HERE_SET(self->slot > 0 ? 1 + self->slot : 0);
		frame_current_began[self->slot] = began;
		frame_current[self->slot] = block;
		current_block = block;
		if (block->proc)   /* (an event of the frame's graph has none: job_sched_frame.inc) */
			block->proc(block, self);
		current_block = NULL;
		frame_current[self->slot] = NULL;
		current_slot = -1;
		SIDE_HERE_SET(0);
		ended = ticks();
		/* (its length before its group's count: the caller that sees the group done reads it, job_sched_frame.inc) */
		block->ran_ticks = (unsigned int)(ended - began);
		frame_block_done(block);
		{
			unsigned int kind = block->kind & (SCHED_KINDS - 1);

			self->kind_blocks[kind]++;
			self->kind_ticks[kind] += ended - began;
			self->window_block_ticks += ended - began;
		}
		for (k = 0; k < block->successor_count; k++)
		{
			int s = block->successors[k];

			if (__atomic_sub_fetch(&blocks[s].pending, 1, __ATOMIC_ACQ_REL) == 0)
			{
				/* (kept in rising priority: insertion, at most 8) */
				int at = ready_count++;

				while (at > 0 && blocks[ready[at - 1]].priority > blocks[s].priority)
				{
					ready[at] = ready[at - 1];
					at--;
				}
				ready[at] = s;
			}
		}
		next = ready_count ? ready[ready_count - 1] : -1;
		for (k = 0; k < ready_count - 1; k++)
		{
			blocks[ready[k]].ready_at = (unsigned int)ended;
			push(self, ready[k]);
		}
		if (ready_count > 1 && sc.word_mode == 2)
			wake_idlers();
		/* (this block's writes, its pushes included, before its count: the caller's acquire of the counts sees them) */
		__atomic_store_n(&self->done, self->done + 1, __ATOMIC_RELEASE);
		overhead_note(self, ticks() - ended, 1);
		if (next < 0)
			return;
		self->continued++;
		index = next;
	}
}

static int slot_takes(int slot)
{
	return (__atomic_load_n(&sc.allowed, __ATOMIC_RELAXED) >> slot) & 1;
}

static void *loop(void *argument)
{
	struct sched_thread *self = argument;
	int low = 0, ran = 0;   /* (ran: a block since it last told the caller that it ran out) */
#ifdef HALO_XENON
	/* (the drawing's hand-off shares one of these hardware threads and gets no turn there while blocks are left: what is
	finished of the picture being recorded goes to the GPU between two blocks, and a finished picture to the display.
	xenon_d3d_direct.inl) */
	extern int xenon_idle_work_thread;
	extern void xenon_d3d_between_blocks(void);
	const int hands_off = sc.place[self->slot] == xenon_idle_work_thread;
#endif

	while (!__atomic_load_n(&sc.stop, __ATOMIC_ACQUIRE))
	{
		int index = -1;
		unsigned int seen = __atomic_load_n(&sc.epoch, __ATOMIC_ACQUIRE);   /* (before the look at the deques) */
		int running = __atomic_load_n(&sc.active, __ATOMIC_ACQUIRE);

#ifdef HALO_XENON
		if (hands_off && !low)
			xenon_d3d_between_blocks();
#endif
		if (running && slot_takes(self->slot))
		{
			tick_t asked = ticks();

			index = take(self);
			if (index >= 0)
				overhead_note(self, ticks() - asked, 0);
		}
		if (index < 0 && word_mode())
		{
			/* (said first, then one more look: a pusher that saw no one waiting pushed before this look) */
			__atomic_add_fetch(&sc.idlers, 1, __ATOMIC_SEQ_CST);
			SAID_BEFORE_LOOKING();
			if (__atomic_load_n(&sc.active, __ATOMIC_ACQUIRE) && slot_takes(self->slot))
				index = take(self);
			if (index < 0)
			{
				/* (this loop ran out: the caller, if it waits for the graph's end, counts again. Once after its last block:
				told at every empty look, the idle loops woke each other over and over as long as the caller waited, at
				their full priority beside the block it waited for) */
				if (ran && __atomic_load_n(&sc.caller_waits, __ATOMIC_SEQ_CST))
					epoch_move(), seen++;
				ran = 0;
				self->polls++;
				if (!__atomic_load_n(&sc.stop, __ATOMIC_ACQUIRE))
					word_wait_timed(self, seen, 0);
			}
			__atomic_sub_fetch(&sc.idlers, 1, __ATOMIC_SEQ_CST);
			if (index < 0)
				continue;
		}
		else if (index < 0)
		{
			if (!low)
				priority_low(), low = 1;
			self->polls++;
			nap(running ? NAP_POLL : NAP_IDLE);
			continue;
		}
		if (low)
			priority_own(), low = 0;
		execute(self, index), ran = 1;
	}
	if (low)
		priority_own();
	__atomic_store_n(&self->left, 1, __ATOMIC_RELEASE);
	return NULL;
}

static int start_once(int threads);

int job_sched_start(int threads)
{
	static int starting;
	int expected = 0, made;

	/* (two threads may ask. One makes the loops; the other waits until they are made, at most FAULT_US) */
	if (!__atomic_compare_exchange_n(&starting, &expected, 1, 0, __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE))
	{
		tick_t began = ticks();

		while (__atomic_load_n(&starting, __ATOMIC_ACQUIRE) && (double)(ticks() - began) / TICKS_PER_US < FAULT_US)
			nap(NAP_POLL);
		return __atomic_load_n(&sc.lanes, __ATOMIC_ACQUIRE) ? sc.made : 0;
	}
	made = start_once(threads);
	__atomic_store_n(&starting, 0, __ATOMIC_RELEASE);
	return made;
}

static int start_once(int threads)
{
	int slot;

	if (sc.lanes)
		return sc.made;
	if (threads > SCHED_SLOTS)
		threads = SCHED_SLOTS;
	{
		/* (HALO_XENON_SCHED_LOOPS: fewer loops than slots, the caller's included: an experiment's setting) */
		const char *loops = getenv("HALO_XENON_SCHED_LOOPS");

		if (loops && atoi(loops) >= 1 && atoi(loops) < threads)
			threads = atoi(loops);
	}
	for (slot = 0; slot < SCHED_SLOTS; slot++)
		sc.place[slot] = (unsigned char)slot;
	sc.lanes_memory = calloc(1, sizeof(struct sched_thread) * SCHED_SLOTS + LINE);
	if (!sc.lanes_memory)
		return 0;
	sc.lanes = (struct sched_thread *)(((unsigned long)sc.lanes_memory + LINE - 1) & ~(unsigned long)(LINE - 1));
	for (slot = 0; slot < SCHED_SLOTS; slot++)
	{
		sc.lanes[slot].slot = slot;
		sc.lanes[slot].left = 1;
	}
	sc.stop = 0;
	sc.made = 1;
	word_mode_read();
#ifndef HALO_XENON
	job_sched_changes_make();
#endif
	for (slot = 1; slot < threads; slot++)
	{
		pthread_attr_t attributes;
		pthread_t thread;

#ifdef HALO_XENON
		static const char *roles[] = { NULL, "job worker 1", "job worker 2", "job worker 3", "job worker 4", "job worker 5" };

		/* ("job worker k" is on hardware thread k: xenon_threads.c's roles) */
		xenon_thread_next(roles[sc.place[slot]]);
#endif
		pthread_attr_init(&attributes);
		/* (as the other job systems' workers: the game keeps lists on the stack, and an actor's think and an object's update recurse
		through the map's trees: 256 KB was passed by a think on the Mac) */
		{
			/* (HALO_XENON_SCHED_STACK_KB, for finding the size from the console's "stacks, most ever used" line) */
			const char *kb = getenv("HALO_XENON_SCHED_STACK_KB");

			pthread_attr_setstacksize(&attributes, (kb && atoi(kb) >= 64 ? (size_t)atoi(kb) : 1024) * 1024);
		}
		pthread_attr_setdetachstate(&attributes, PTHREAD_CREATE_DETACHED);
		sc.lanes[slot].left = 0;
		if (pthread_create(&thread, &attributes, loop, &sc.lanes[slot]) == 0)
			sc.made++;
		else
			sc.lanes[slot].left = 1;
		pthread_attr_destroy(&attributes);
	}
	return sc.made;
}

int job_sched_made(void) { return sc.lanes ? sc.made : 0; }

/* the change lists' memory (job_sched_post, job_sched_merge): 2.6 MB with six slots, made only when asked for, on the
caller's thread, between graphs. The game's tick does not post through the scheduler yet, and with this memory taken
at the start c40 could not load its next map section ("no memory to walk the tags"). On the console the bench asks; elsewhere job_sched_start does (the tests) */
int job_sched_changes_make(void)
{
	int slot;

	if (!sc.lanes)
		return 0;
	if (sc.merge_a)
		return 1;
	sc.merge_a = malloc(sizeof(struct change) * CHANGES * SCHED_SLOTS);
	sc.merge_b = malloc(sizeof(struct change) * CHANGES * SCHED_SLOTS);
	sc.radix_counts = malloc(sizeof(unsigned int) * 65536);
	for (slot = 0; slot < SCHED_SLOTS; slot++)
		sc.lanes[slot].changes = malloc(sizeof(struct change) * CHANGES);
	for (slot = 0; slot < SCHED_SLOTS; slot++)
		if (!sc.lanes[slot].changes)
			break;
	if (!sc.merge_a || !sc.merge_b || !sc.radix_counts || slot < SCHED_SLOTS)
	{
		free(sc.merge_a), free(sc.merge_b), free(sc.radix_counts);
		for (slot = 0; slot < SCHED_SLOTS; slot++)
			free(sc.lanes[slot].changes), sc.lanes[slot].changes = NULL;
		sc.merge_a = sc.merge_b = NULL, sc.radix_counts = NULL;
		return 0;
	}
	return 1;
}

void job_sched_stop(void)
{
	int slot;
	tick_t began = ticks();

	if (!sc.lanes)
		return;
	__atomic_store_n(&sc.stop, 1, __ATOMIC_RELEASE);
	epoch_move();
	for (slot = 1; slot < SCHED_SLOTS; slot++)
		while (!__atomic_load_n(&sc.lanes[slot].left, __ATOMIC_ACQUIRE))
		{
			if ((double)(ticks() - began) / TICKS_PER_US > FAULT_US)
			{
				platform_log("jobs: sched: FAULT: slot %d did not leave in 2 s; its memory is kept", slot);
				return;
			}
			/* (a plain pause, not a wait of the console's thread code: this runs at the program's end from inside the
			game's thread's wait hook, the network's poll that received the next program, and a wait here would enter
			that hook again. c40's threaded run stopped answering at its end with nap_between here) */
			nap(64);
		}
	for (slot = 0; slot < SCHED_SLOTS; slot++)
		free(sc.lanes[slot].changes);   /* (NULL when the change lists were never made) */
	free(sc.lanes_memory), free(sc.merge_a), free(sc.merge_b), free(sc.radix_counts);
	sc.lanes = NULL, sc.lanes_memory = NULL, sc.merge_a = sc.merge_b = NULL, sc.radix_counts = NULL;
	sc.made = 0;
}

static unsigned long done_sum(void)
{
	unsigned long sum = 0;
	int slot;

	for (slot = 0; slot < SCHED_SLOTS; slot++)
		sum += __atomic_load_n(&sc.lanes[slot].done, __ATOMIC_ACQUIRE);
	return sum;
}

static int frame_graph_run(struct sched_graph *graph);

void job_sched_run(struct sched_graph *graph, unsigned int allowed)
{
	struct sched_thread *self = &sc.lanes[0];
	int index, roots = 0, low = 0;
	unsigned long base, last;
	tick_t last_change;
	static int order[DEQUE];

	if (!sc.lanes || graph->count <= 0)
		return;
	/* (a frame's graph is open: this graph's blocks join it as a group, waited for here: job_sched_frame.inc) */
	if (frame_graph_run(graph))
		return;
	if (graph->count > DEQUE)
	{
		platform_log("jobs: sched: FAULT: a graph of %d blocks (at most %d)", graph->count, DEQUE);
		return;
	}
	if (!allowed)
		allowed = (1u << sc.made) - 1;
	base = done_sum();
	for (index = 0; index < graph->count; index++)
	{
		graph->blocks[index].pending = graph->blocks[index].predecessors;
		if (!graph->blocks[index].predecessors)
			order[roots++] = index;
	}
	/* (roots in rising priority: the caller's deque's newest is the longest chain) */
	{
		int i;

		for (i = 1; i < roots; i++)
		{
			int item = order[i], at = i;

			while (at > 0 && graph->blocks[order[at - 1]].priority > graph->blocks[item].priority)
			{
				order[at] = order[at - 1];
				at--;
			}
			order[at] = item;
		}
	}
	__atomic_store_n(&sc.allowed, allowed, __ATOMIC_RELAXED);
	__atomic_store_n(&sc.blocks, graph->blocks, __ATOMIC_RELEASE);
	for (index = 0; index < roots; index++)
	{
		graph->blocks[order[index]].ready_at = (unsigned int)ticks();
		push(self, order[index]);
	}
	__atomic_store_n(&sc.active, 1, __ATOMIC_RELEASE);
	if (word_mode())
		epoch_move();
	last = base;
	last_change = ticks();
	for (;;)
	{
		unsigned int seen = __atomic_load_n(&sc.epoch, __ATOMIC_ACQUIRE);   /* (before the count) */
		unsigned long now_done = done_sum();

		if (now_done - base >= (unsigned long)graph->count)
			break;
		if (allowed & 1)
		{
			int item = take(self);

			if (item >= 0)
			{
				if (low)
					priority_own(), low = 0;
				execute(self, item);
				continue;
			}
		}
		if (now_done != last)
			last = now_done, last_change = ticks();
		else if ((double)(ticks() - last_change) / TICKS_PER_US > FAULT_US)
		{
			sc.faults++;
			platform_log("jobs: sched: FAULT: no block done for 2 s, %lu of %d left; the wait ends",
				(unsigned long)graph->count - (now_done - base), graph->count);
			break;
		}
		if (sc.word_mode == 2)
		{
			/* (the caller has nothing to take: it waits for a push or for a loop to run out, then counts again; said
			first, then one more count: a loop that ran out before this saw no caller waiting) */
			__atomic_store_n(&sc.caller_waits, 1, __ATOMIC_SEQ_CST);
			SAID_BEFORE_LOOKING();
			if (done_sum() - base < (unsigned long)graph->count)
			{
				self->polls++;
				word_wait_timed(self, seen, 100000);
			}
			__atomic_store_n(&sc.caller_waits, 0, __ATOMIC_SEQ_CST);
			continue;
		}
		if (!low)
			priority_low(), low = 1;
		self->polls++;
		nap(NAP_POLL);
	}
	if (low)
		priority_own();
	__atomic_store_n(&sc.active, 0, __ATOMIC_RELEASE);
}

void job_sched_priorities(struct sched_graph *graph)
{
	int index;

	for (index = graph->count - 1; index >= 0; index--)
	{
		struct sched_block *block = &graph->blocks[index];
		unsigned int longest = 0;
		int k;

		for (k = 0; k < block->successor_count; k++)
			if (graph->blocks[block->successors[k]].priority > longest)
				longest = graph->blocks[block->successors[k]].priority;
		block->priority = block->cost_ns + longest;
	}
}

int job_sched_slot(const struct sched_thread *self)
{
	return self->slot;
}

/* ---------- change lists */

void job_sched_post(struct sched_thread *self, unsigned int key, unsigned int value)
{
	if (self->changes && self->change_count < CHANGES)
	{
		self->changes[self->change_count].key = key;
		self->changes[self->change_count].value = value;
		self->change_count++;
	}
	else
		self->overflow++;
}

static void radix_pass(const struct change *from, struct change *to, unsigned long count, int shift)
{
	unsigned int *counts = sc.radix_counts;
	unsigned long i, sum = 0;

	memset(counts, 0, sizeof(unsigned int) * 65536);
	for (i = 0; i < count; i++)
		counts[(from[i].key >> shift) & 0xFFFF]++;
	for (i = 0; i < 65536; i++)
	{
		unsigned long n = counts[i];

		counts[i] = (unsigned int)sum;
		sum += n;
	}
	for (i = 0; i < count; i++)
		to[counts[(from[i].key >> shift) & 0xFFFF]++] = from[i];
}

unsigned long job_sched_merge(void (*apply)(unsigned int key, unsigned int value, void *data), void *data)
{
	unsigned long total = 0, i;
	int slot;

	if (!sc.lanes || !sc.merge_a)
		return 0;
	for (slot = 0; slot < SCHED_SLOTS; slot++)
	{
		struct sched_thread *lane = &sc.lanes[slot];

		memcpy(sc.merge_a + total, lane->changes, sizeof(struct change) * lane->change_count);
		total += lane->change_count;
		lane->change_count = 0;
	}
	radix_pass(sc.merge_a, sc.merge_b, total, 0);
	radix_pass(sc.merge_b, sc.merge_a, total, 16);
	for (i = 0; i < total; i++)
		apply(sc.merge_a[i].key, sc.merge_a[i].value, data);
	return total;
}

void job_sched_lines(void)
{
	int slot, kind;

	if (!sc.lanes)
		return;
	for (kind = 0; kind < SCHED_KINDS; kind++)
	{
		char text[180];
		int at = 0, any = 0;

		for (slot = 0; slot < SCHED_SLOTS; slot++)
		{
			struct sched_thread *lane = &sc.lanes[slot];

			any |= lane->kind_blocks[kind] != 0;
			at += snprintf(text + at, sizeof(text) - (size_t)at, " %d:%lu/%.0f", slot, lane->kind_blocks[kind],
				(double)lane->kind_ticks[kind] / TICKS_PER_US);
			lane->kind_blocks[kind] = 0, lane->kind_ticks[kind] = 0;
		}
		if (any)
			platform_log("jobs: sched: kind %d blocks/us by slot%s", kind, text);
	}
	{
		char text[180];
		int at = 0;

		for (slot = 0; slot < SCHED_SLOTS; slot++)
		{
			struct sched_thread *lane = &sc.lanes[slot];

			at += snprintf(text + at, sizeof(text) - (size_t)at, " %d:%lu/%lu/%lu", slot, lane->pops, lane->steals,
				lane->continued);
			lane->pops = lane->steals = lane->continued = 0;
		}
		platform_log("jobs: sched: pops/steals/continued by slot%s; faults %lu", text, sc.faults);
	}
	/* (phase 1 measurement: where each slot's time went, ms in the window: blocks, asleep with work ready, asleep with
	none; pick-up of taken blocks) */
	{
		char text[300];
		int at = 0;
		unsigned long hist[PICK_BUCKETS], picks = 0;
		tick_t pick_ticks = 0;
		int b;

		memset(hist, 0, sizeof(hist));
		for (slot = 0; slot < SCHED_SLOTS; slot++)
		{
			struct sched_thread *lane = &sc.lanes[slot];
			tick_t in_blocks = lane->window_block_ticks;

			at += snprintf(text + at, sizeof(text) - (size_t)at, " %d(hw%d):%.0f/%.0f/%.0f", slot,
				slot ? sc.place[slot] : 0, (double)in_blocks / TICKS_PER_US / 1000.0,
				(double)lane->sleep_ready_ticks / TICKS_PER_US / 1000.0,
				(double)lane->sleep_none_ticks / TICKS_PER_US / 1000.0);
			for (b = 0; b < PICK_BUCKETS; b++)
				hist[b] += lane->pick_hist[b], lane->pick_hist[b] = 0;
			picks += lane->picks, pick_ticks += lane->pick_ticks;
			lane->window_block_ticks = lane->sleep_ready_ticks = lane->sleep_none_ticks = 0;
			lane->pick_ticks = 0;
			lane->sleeps = lane->picks = 0;
		}
		platform_log("jobs: sched: ms by slot (blocks/asleep with work ready/asleep with none)%s", text);
		at = snprintf(text, sizeof(text), "jobs: sched: pick-up of taken blocks: %lu, mean %.1f us; by us", picks,
			picks ? (double)pick_ticks / TICKS_PER_US / (double)picks : 0.0);
		for (b = 0; b < PICK_BUCKETS - 1; b++)
			at += snprintf(text + at, sizeof(text) - (size_t)at, " <%u:%lu", 1u << b, hist[b]);
		platform_log("%s longer:%lu", text, hist[PICK_BUCKETS - 1]);
	}
}

/* ---------- block sizes from measurements */

static struct { float ns_per_item; unsigned char room[LINE - sizeof(float)]; } kind_means[SCHED_KINDS]
	__attribute__((aligned(LINE)));

void job_sched_kind_measured(int kind, unsigned long items, unsigned long ns)
{
	float per, mean;

	if (kind < 0 || kind >= SCHED_KINDS || !items)
		return;
	per = (float)ns / (float)items;
	mean = kind_means[kind].ns_per_item;
	/* (a mean of the recent ones: each new measure weighs 1/8) */
	kind_means[kind].ns_per_item = mean > 0.0f ? mean * 0.875f + per * 0.125f : per;
}

float job_sched_kind_ns(int kind)
{
	return kind >= 0 && kind < SCHED_KINDS ? kind_means[kind].ns_per_item : 0.0f;
}

unsigned int job_sched_overhead_ns(void)
{
	tick_t ticks_sum = 0;
	unsigned long blocks = 0;
	int slot;

	if (!sc.lanes)
		return 0;
	for (slot = 0; slot < SCHED_SLOTS; slot++)
		ticks_sum += sc.lanes[slot].overhead_ticks, blocks += sc.lanes[slot].overhead_blocks;
	return blocks ? (unsigned int)((double)ticks_sum * 1000.0 / TICKS_PER_US / (double)blocks) : 0;
}

unsigned int job_sched_target_ns(unsigned int overhead_ns, unsigned int chain_slack_ns)
{
	/* (overhead at most 1/SCHED_OVERHEAD_SHARE of a block; on the critical chain at most a quarter of its slack, so the
	last thread ends at most a quarter block after the others) */
	unsigned int target = overhead_ns * SCHED_OVERHEAD_SHARE;

	if (chain_slack_ns && target > chain_slack_ns / 4)
		target = chain_slack_ns / 4;
	return target ? target : 1;
}

int job_sched_cut(const unsigned int *cost_ns, int count, unsigned int target_ns, struct sched_range *out, int most)
{
	int made = 0, at = 0;

	while (at < count && made < most)
	{
		unsigned long long sum = cost_ns[at];
		int first = at++;

		/* (merge: small items until the group reaches the target; an item over twice the target stays alone and is
		marked for its kind's sub-blocks) */
		if (sum <= 2ull * target_ns)
			while (at < count && sum < target_ns && sum + cost_ns[at] <= 2ull * target_ns)
				sum += cost_ns[at++];
		out[made].first = first;
		out[made].count = at - first;
		out[made].cost_ns = sum > 0xFFFFFFFFull ? 0xFFFFFFFFu : (unsigned int)sum;
		out[made].split = sum > 2ull * target_ns;
		made++;
	}
	if (at < count && made)
	{
		/* (out of room: the rest joins the last range) */
		out[made - 1].count = count - out[made - 1].first;
		out[made - 1].split = 0;
	}
	return made;
}

/* the frame's graph (draw-blocks): job_sched.h's job_sched_frame_* */
#include "job_sched_frame.inc"
