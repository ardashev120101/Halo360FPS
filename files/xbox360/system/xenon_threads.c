/*
XENON_THREADS.C

Halo 360 FPS: threads, locks, per-thread storage and the clock for the Xbox 360
build (libxenon), which has no operating system under it.

libxenon gives the processor's six hardware threads and a way to run one
function on each (xenon_run_thread_task); nothing switches between tasks. Its
C library (newlib) declares the POSIX thread functions and defines none. This
file defines the ones the platform layer uses, on that:

  - a thread is placed on one of the five spare hardware threads by its job
    (HALO_XENON_PLACE, below: several can share one and take turns at their
    waits); with HALO_XENON_PLACE=0 each takes a free hardware thread and a
    sixth at once is refused (EAGAIN) and logged;
  - a mutex is one word, taken with an atomic compare-and-swap. A waiter
    spins, at the processor's low priority so that the other thread of its
    core loses little;
  - a condition variable is a counter: waiting is spinning until it changes
    (or the time is up). Wake-ups can be spurious, as POSIX allows;
  - thread-local variables are real ones, found from register r2: a copy
    of them all for each thread (its number, not the hardware thread's);
  - the clock is the processor's time base.

Nothing here waits without spinning, and nothing here can stop a thread from outside.
*/

#include <errno.h>
#include <malloc.h>
#include <pthread.h>
#include <sched.h>
#include <setjmp.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/time.h>
#include <time.h>
#include "xbox360/layer.h"
#include "xenon_thread_stack.h"
#include "xenon_waits.h"
#include "xbox360/crash/xenon_stands.h"

#define HARDWARE_THREADS 6
#define TIMEBASE_HZ 49875000ULL
#define DEFAULT_STACK_BYTES (256 * 1024)
#define MINIMUM_STACK_BYTES (64 * 1024)

/* ---------- the processor */

static inline unsigned int hardware_thread(void)
{
	unsigned int id;

	__asm__ volatile("mfspr %0, 1023" : "=r"(id)); /* the processor identification register */
	return id < HARDWARE_THREADS ? id : 0;
}

static inline uint64_t time_base(void)
{
	uint32_t upper, lower, again;

	do
	{
		__asm__ volatile("mftbu %0" : "=r"(upper));
		__asm__ volatile("mftbl %0" : "=r"(lower));
		__asm__ volatile("mftbu %0" : "=r"(again));
	}
	while (upper != again);
	return ((uint64_t)upper << 32) | lower;
}

static inline unsigned int hardware_thread(void);
extern void *volatile xenon_where_caller[];
extern void *volatile xenon_main_callers[][6];

static void xenon_note_caller(void *caller, void *frame)
{
	unsigned int thread = hardware_thread(), depth;
	void **walk = frame;

	xenon_where_caller[thread] = caller;
	for (depth = 0; depth < 6; depth++)
	{
		if (((uintptr_t)walk & 3) || !XENON_STACK_ADDRESS(walk))
		{
			xenon_main_callers[thread][depth] = NULL;
			continue;
		}
		walk = (void **)walk[0];
		xenon_main_callers[thread][depth] =
			XENON_STACK_ADDRESS(walk) ? walk[1] : NULL;
	}
}

/* one turn of a wait: this hardware thread drops to low priority for a
moment, which lets the other thread of its core run faster, then comes back */
/* What the first hardware thread does while it waits (xenon_run.c sets it):
the network is only ever looked at from that thread, so a wait there, for a
lock, a wake-up or a time, would otherwise leave the console deaf to the Mac
for as long as it lasts. */
void (*xenon_wait_hook)(void);

/* Stopping the other threads, for when the next build is to be run: libxenon
cannot start a new program while a hardware thread is still inside this one
(it waits for every thread, for good). Nothing can stop a thread from outside,
so each thread that is waiting, which is nearly always, leaves by itself when
it sees the flag: it jumps back to where it began and returns. */
volatile int xenon_threads_stopping;
/* (The size: libxenon's C library is built with AltiVec, and its setjmp writes
448 bytes from the next multiple of 16; this file is compiled without, so its
jmp_buf is only 256. The sixth thread's ran over the thread-local variables' table and the crash
on a level's first load came from that, 2026-12-02.) */
static union { jmp_buf buffer; unsigned char room[512]; } __attribute__((aligned(16))) thread_exits[LOGICAL_THREADS];   /* (by logical thread) */

/* Where each hardware thread last waited or what it last called, for the
status line of a run (xenon_run.c): a stuck program names its place. */
const char *volatile xenon_where[HARDWARE_THREADS];
/* (and the address the stand-in was called from) */
void *volatile xenon_where_caller[HARDWARE_THREADS];
/* the first thread's callers, six deep: each stack frame starts with the
address of the one above it, then that one's return address */
void *volatile xenon_main_callers[HARDWARE_THREADS][6];   /* (every thread's, by hardware thread) */
#define WHERE(text) (xenon_where[hardware_thread()] = (text))
#define CALLER() xenon_note_caller(__builtin_return_address(0), __builtin_frame_address(0))
unsigned long xenon_threads_started;

/* (1024 since 2026-12-01, 4 before: as played on the console the vehicle level went from 8.7 to 14.3
frames a second and Blood Gulch from 38 to 47 with it; 16384 was no better) */
int xenon_spin_turns = 1024;
/* which hardware thread does the GPU code's posted work from its waits (-1: none), and that work */
int xenon_idle_work_thread = -1;
extern void xenon_gpu_idle_work(void) __attribute__((weak));
extern void xenon_d3d_idle_work(void) __attribute__((weak));
extern void xenon_d3d_other_ask_test(void) __attribute__((weak));

/* (T1, temporary: replaced by the multithreaded game loop) */
/* (HALO_XENON_WATCH, xenon_d3d.inl: the address every hardware thread watches for writes, 0: none; each
thread sets its own data breakpoint at its next wait.) The processor keeps a thread's data breakpoint
(DABR, SPR 1013) across programs: a watch left by one run stopped the next program at the same address
(2026-12-05). So each thread clears whatever it found at its first wait,
noting it for the log (xenon_watch_found), and clears its own before it stops for the next program. */
volatile unsigned long xenon_watch_address;
unsigned long xenon_watch_found[HARDWARE_THREADS];

void xenon_watch_thread_start(unsigned int me)
{
	static unsigned char done[HARDWARE_THREADS];

	if (me >= HARDWARE_THREADS || done[me])
		return;
	done[me] = 1;
	xenon_watch_found[me] = data_breakpoint_left();
	data_breakpoint(NULL, 0, 0);
}

/* ---------- co-threads (Halo 360 FPS coarse split, piece 1, 2026-12-07; HALO_XENON_PLACE)

A hardware thread can carry more than one thread: each thread (a "logical"
thread, 0 to LOGICAL_THREADS - 1, xenon_waits.h; 0 is the game's first thread) is placed on a
hardware thread when it is made, and the threads of one hardware thread take
turns only where one of them waits (spin, below). A thread that never waits
keeps its hardware thread. Each hardware thread's turns are given out by a small
loop on the stack libxenon started it with (hardware_loop); a thread is started
on a stack of its own (start_on_stack) and later resumed with longjmp. */
static unsigned char current_on[HARDWARE_THREADS] = { 0, 1, 2, 3, 4, 5 };
static inline unsigned int logical_thread(void)
{
	return current_on[hardware_thread()];
}
static void cothread_turn(unsigned int hardware);
static unsigned char cothreads_on[HARDWARE_THREADS];   /* threads placed on each hardware thread, running or not started */
static unsigned char slot_priority[LOGICAL_THREADS] = { [0 ... LOGICAL_THREADS - 1] = 1 };   /* 0 low, 1 normal, 2 higher */
/* the thread's own priority, after a wait has dropped it */
static inline void own_priority(void)
{
	switch (slot_priority[logical_thread()])
	{
	case 0: __asm__ volatile("or 1,1,1"); break;
	case 2: __asm__ volatile("or 3,3,3"); break;
	default: __asm__ volatile("or 2,2,2"); break;
	}
}
/* (for waits outside this file: the drive's lock, the drawing layer's waits) */
void xenon_thread_own_priority(void) { own_priority(); }
/* a short low-priority nap for a wait's loop that must not take the wait hook or give a turn
(xenon_d3d.inl's waits for the hooks' thread) */
void xenon_threads_hook_work(void);
void xenon_thread_nap(void)
{
	int turn;

	xenon_stand(XENON_STAND_PLACE, XENON_STAND_FRAME);
	/* (the game stands still and the log says so: the first thread looks at the network from here too, or nothing of it reaches the Mac,
	and no other program either) */
	if (__builtin_expect(xenon_stands_told, 0) && !hardware_thread())
		xenon_threads_hook_work();
	__asm__ volatile("or 1,1,1");
	for (turn = 0; turn < 32; turn++)
		__asm__ volatile("or 31,31,31");
	own_priority();
}
/* (thread_exits below, by logical thread) */

/* time each hardware thread has napped in waits (spin), on a line of its own: what is left of the
clock is its busy time, work done from waits (T1) and other waits (the screen's, the drive lock's)
included (coarse split, 2026-12-07).

Beside it the waiting that is no nap (2026-12-24; a player, of a menu that stood still: "why does it look like CPU thread(s) and GPU maxing
on menu screens? are they really that busy?"):
  - what lies between two naps close behind each other. A wait looks whether it is over and gives the turn to the other thread of its
    hardware thread, which looks too and naps again: 0.8 us after each nap of 2.6, a quarter of a hardware thread that carries two
    threads with nothing to do;
  - whole waits with naps of their own that nobody counts, told by whoever waited (xenon_threads_waited): the drawing layer's for the
    screen and the GPU (xbox360/graphics), four fifths of its hardware thread on a menu, and the game's thread's for the
    hand-off (xenon_d3d_direct.inl), more than half of it for some seconds after a page is opened.
A lock's short wait is not among it, nor is one that spins on purpose: that is time lost, and is seen. */
static struct nap_times { uint64_t ticks, waited, until; unsigned char room[104]; } __attribute__((aligned(128))) naps[HARDWARE_THREADS];   /* (until: the
	end of the last nap, or of a wait told) */
#define LOOKING 150u   /* ticks, three microseconds: a look round takes a third of that, a piece of work longer */

static inline void nap_note(uint64_t from, uint64_t to)
{
	struct nap_times *mine = &naps[hardware_thread()];

	if (from - mine->until < LOOKING)
		mine->waited += from - mine->until;
	mine->ticks += to - from;
	mine->until = to;
}

/* a whole wait of this hardware thread that ends now, in none of whose naps nap_note was called */
void xenon_threads_waited(uint32_t ticks)
{
	struct nap_times *mine = &naps[hardware_thread()];

	mine->waited += ticks;
	mine->until = time_base();
}
static int place_mode = -1, split_t1 = -1;   /* (HALO_XENON_PLACE, HALO_XENON_SPLIT_T1: place_settings, below) */

/* (Halo 360 FPS session log, 2026-12-09: the busy shares) each hardware thread's napped time
so far, and whether a thread is there */
void xenon_threads_naps(uint64_t out[6], unsigned char on[6])
{
	unsigned int thread;

	for (thread = 0; thread < HARDWARE_THREADS && thread < 6; thread++)
	{
		out[thread] = naps[thread].ticks;
		on[thread] = thread == 0 || cothreads_on[thread];
	}
}

/* the same with all waiting in it: what is left of the clock is work (the counter on the screen: xbox360/graphics/xgpu_overlay.inl) */
void xenon_threads_idle(uint64_t out[6], unsigned char on[6])
{
	unsigned int thread;

	xenon_threads_naps(out, on);
	for (thread = 0; thread < HARDWARE_THREADS && thread < 6; thread++)
		out[thread] += naps[thread].waited;
}

/* one line: how much of each thread's stack was ever written (the stack grows down from its top, so what is left
of the pattern at its low end was never reached), for the stacks' sizes to come from a measurement */
void xenon_threads_stacks_line(void);
static void turns_look(void);

/* how busy each hardware thread was since the last line (by the first thread, every 10 s): a line with all but its naps, as it has been
since 2026-12-07, so that builds can be compared, and one that says how much of that was waiting too */
void xenon_threads_busy_line(void)
{
	static uint64_t last_at, last_naps[HARDWARE_THREADS], last_waited[HARDWARE_THREADS];
	uint64_t now = time_base(), span = now - last_at;
	char text[160], waiting[160];
	int at = 0, waiting_at = 0;
	unsigned int thread;

	for (thread = 0; thread < HARDWARE_THREADS; thread++)
	{
		uint64_t napped = naps[thread].ticks - last_naps[thread], waited = naps[thread].waited - last_waited[thread];

		last_naps[thread] = naps[thread].ticks;
		last_waited[thread] = naps[thread].waited;
		/* (a hardware thread with no thread on it: "-") */
		if (thread && !cothreads_on[thread])
			at += snprintf(text + at, sizeof(text) - at, " %u:-", thread);
		else
			at += snprintf(text + at, sizeof(text) - at, " %u:%u%%", thread,
				last_at && span ? (unsigned int)(100 - (napped > span ? span : napped) * 100 / span) : 0);
		if (!thread || cothreads_on[thread])
			waiting_at += snprintf(waiting + waiting_at, sizeof(waiting) - waiting_at, " %u:%u%%", thread,
				last_at && span ? (unsigned int)((waited > span ? span : waited) * 100 / span) : 0);
	}
	if (last_at)
		xenon_threads_stacks_line();
	if (last_at)
	{
		printf("xenon: busy by hardware thread (not napping in a wait):%s (HALO_XENON_PLACE=%d)\n", text, place_mode);
		printf("xenon: of that, waiting all the same (for the screen, the GPU, the hand-off, or a look round between two naps):%s\n", waiting);
	}
	last_at = now;
	turns_look();
}

/* the start of a wait's turn: a data watch asked for (HALO_XENON_WATCH) and the other-ask test */
void xenon_threads_wait_entry(void)
{
	static unsigned char watching[HARDWARE_THREADS];
	unsigned int me;

	__asm__ volatile("mfspr %0, 1023" : "=r"(me));
	xenon_watch_thread_start(me);
	/* (HALO_XENON_OTHER_ASK test, xenon_d3d.inl) */
	/* (hardware thread 5: 2 is the drawing's with HALO_XENON_SPLIT_DRAW, the writer itself) */
	if (me == 5 && xenon_d3d_other_ask_test)
		xenon_d3d_other_ask_test();
	if (xenon_watch_address && me < HARDWARE_THREADS && !watching[me])
	{
		watching[me] = 1;
		data_breakpoint((void *)xenon_watch_address, 0, 1);
	}
}

/* a thread waiting while the threads are being stopped leaves (not the first hardware thread) */
void xenon_threads_leave_if_stopping(void)
{
	unsigned int id;

	__asm__ volatile("mfspr %0, 1023" : "=r"(id));
	if (xenon_threads_stopping && id && id < 6)
	{
		data_breakpoint(NULL, 0, 0);   /* (none left for the next program) */
		longjmp(thread_exits[current_on[id]].buffer, 1);
	}
}

/* what a wait does for others on its way: the first hardware thread's wait hook (the network), or the
named thread's posted work (the GPU hand-over, T1's batches) */
void xenon_threads_hook_work(void)
{
	unsigned int id;

	__asm__ volatile("mfspr %0, 1023" : "=r"(id));
	if (id == 0)
	{
		if (xenon_wait_hook)
			xenon_wait_hook();
	}
	/* (a frame's hand-over to the GPU, done from this thread's waits when
	HALO_XENON_EMIT_THREAD names it: xbox360/graphics/xgpu.c) */
	else if ((int)id == xenon_idle_work_thread)
	{
		if (xenon_gpu_idle_work)
			xenon_gpu_idle_work();
		/* (and a frame of the game's draw calls, HALO_XENON_HOOK_THREAD: xbox360/graphics/xenon_d3d.inl) */
		if (xenon_d3d_idle_work)
			xenon_d3d_idle_work();
	}
}

/* time napped at low priority by this hardware thread, for the busy line (xenon_waits.c's waits) */
void xenon_threads_napped(uint64_t ticks)
{
	const uint64_t now = time_base();

	nap_note(now - (uint32_t)ticks, now);
}

extern void xenon_wait_record_spin(int on);

/* ---------- turns given away inside a block of work (2026-12-21)

A loop of the scheduler (job_sched.c) shares its hardware thread with another thread (the loader, the mixer, the drawing
layer's). When the block it runs waits here, its turn goes to that thread, and the block stands until the turn comes back:
a drive's read, a sound's piece, a picture's drawing later, and whoever waits for the block stands with it. So a block should
wait for nothing; where one does, and what it cost, is said every ten seconds (xenon_threads_away_line) by the three callers
above the wait. */
#define AWAY_PLACES 64
static struct { void *callers[3]; unsigned int count, longest; uint64_t ticks; } away_places[AWAY_PLACES];
static unsigned int away_left_out;
extern struct sched_block *job_sched_current_block(void) __attribute__((weak));
const char *xenon_thread_role(unsigned int logical);

static int in_a_block(void)
{
	const char *role = xenon_thread_role(logical_thread());

	/* (the block is the hardware thread's: the other thread there is not in it) */
	return role && role[0] == 'j' && job_sched_current_block && job_sched_current_block();
}

static __attribute__((noinline)) void away_note(uint64_t took, void **frame)
{
	void *callers[3] = { NULL, NULL, NULL };
	unsigned int depth, tries, place;

	for (depth = 0; depth < 3; depth++)
	{
		if (((uintptr_t)frame & 3) || !XENON_STACK_ADDRESS(frame))
			break;
		frame = (void **)frame[0];
		callers[depth] = XENON_STACK_ADDRESS(frame) ? frame[1] : NULL;
	}
	place = (((uintptr_t)callers[0] >> 2) ^ ((uintptr_t)callers[1] >> 4) ^ ((uintptr_t)callers[2] >> 6)) % AWAY_PLACES;
	for (tries = 0; tries < AWAY_PLACES; tries++, place = (place + 1) % AWAY_PLACES)
	{
		void *none = NULL;

		if (!away_places[place].callers[0] &&
			__atomic_compare_exchange_n(&away_places[place].callers[0], &none, callers[0], 0, __ATOMIC_RELAXED, __ATOMIC_RELAXED))
			away_places[place].callers[1] = callers[1], away_places[place].callers[2] = callers[2];
		if (away_places[place].callers[0] != callers[0] || away_places[place].callers[1] != callers[1] ||
			away_places[place].callers[2] != callers[2])
			continue;
		/* (counts of two threads at once may lose one: these are for a line in the log) */
		away_places[place].count++;
		away_places[place].ticks += took;
		if (took > away_places[place].longest)
			away_places[place].longest = (unsigned int)took;
		return;
	}
	away_left_out++;
}

/* one line, by the first thread every ten seconds: the places that gave the most time away */
void xenon_threads_away_line(void)
{
	char text[420];
	unsigned int place, shown, count = 0;
	uint64_t ticks = 0;
	int at = 0;

	for (place = 0; place < AWAY_PLACES; place++)
		count += away_places[place].count, ticks += away_places[place].ticks;
	for (shown = 0; shown < 6 && at < (int)sizeof(text) - 70; shown++)
	{
		int most = -1;

		for (place = 0; place < AWAY_PLACES; place++)
			if (away_places[place].count && (most < 0 || away_places[place].ticks > away_places[most].ticks))
				most = (int)place;
		if (most < 0)
			break;
		at += snprintf(text + at, sizeof(text) - at, " %08x<%08x<%08x %u/%.1f/%u", (unsigned int)(uintptr_t)away_places[most].callers[0],
			(unsigned int)(uintptr_t)away_places[most].callers[1], (unsigned int)(uintptr_t)away_places[most].callers[2],
			away_places[most].count, away_places[most].ticks / 49875.0, (unsigned int)(away_places[most].longest / 49.875));
		away_places[most].count = 0;
	}
	if (count)
		printf("xenon: turns given away inside blocks in 10 s: %u, %.1f ms; the most (callers count/ms/longest us):%s%s\n", count,
			ticks / 49875.0, text, away_left_out ? "; more places than are kept" : "");
	memset(away_places, 0, sizeof(away_places));
	away_left_out = 0;
}

static inline void spin(void)
{
	xenon_stand(XENON_STAND_PLACE, XENON_STAND_FRAME);
	xenon_threads_wait_entry();
	if (xenon_wait_hook || xenon_threads_stopping)
	{
		xenon_threads_leave_if_stopping();
		xenon_threads_hook_work();
	}
	/* (xenon_spin_turns of these, 4 unless HALO_XENON_SPIN says otherwise: an
	experiment of 2026-12-01 on whether a waiting thread still slows the
	thread it shares a core with; the game's first thread shares its core with
	one of the game's own workers, which waits nearly always) */
	{
		int turn;
		uint64_t napped = time_base();

		/* (low priority for the nap, as libxenon's idle loop sits at; or 31,31,31 alone only stalls a few
		cycles and leaves the priority as it was: review 1, finding 2. own_priority below puts it back) */
		__asm__ volatile("or 1,1,1");
		for (turn = xenon_spin_turns; turn > 0; turn--)
			__asm__ volatile("or 31,31,31");
		/* (the time napped, for xenon_threads_busy_line) */
		nap_note(napped, time_base());
	}
	/* (another thread on this hardware thread gets its turn: co-threads above; a co-thread in a wait of
	xenon_waits.c's kind sees this one as waiting spin()'s way) */
	{
		unsigned int hardware = hardware_thread();

		if (hardware && cothreads_on[hardware] > 1)
		{
			int block = in_a_block();
			uint64_t from = block ? time_base() : 0;

			xenon_wait_record_spin(1);
			cothread_turn(hardware);
			xenon_wait_record_spin(0);
			if (block)
				away_note(time_base() - from, __builtin_frame_address(0));
		}
	}
	own_priority();
}

/* a turn for the other threads of this hardware thread, without the rest of a wait (the drive's lock, waits outside spin and must still let the thread that holds it run) */
void xenon_thread_yield(void)
{
	unsigned int hardware = hardware_thread();

	if (hardware && cothreads_on[hardware] > 1)
	{
		int block = in_a_block();
		uint64_t from = block ? time_base() : 0;

		xenon_stand(XENON_STAND_PLACE, XENON_STAND_FRAME);
		cothread_turn(hardware);
		/* (the other thread's nap left the hardware thread at low priority) */
		own_priority();
		if (block)
			away_note(time_base() - from, __builtin_frame_address(0));
	}
}

/* this thread's number (under LOGICAL_THREADS), for locks owned by a thread: the hardware thread's number is
shared by its co-threads */
unsigned int xenon_thread_self(void)
{
	return logical_thread();
}

/* ---------- the clock */

static uint64_t nanoseconds_since_start(void)
{
	static uint64_t start;
	static uint32_t start_state; /* 0 not set, 1 being set, 2 set */
	uint32_t expected = 0;
	uint64_t ticks;

	if (__atomic_load_n(&start_state, __ATOMIC_ACQUIRE) != 2)
	{
		if (__atomic_compare_exchange_n(&start_state, &expected, 1, 0, __ATOMIC_SEQ_CST, __ATOMIC_SEQ_CST))
		{
			start = time_base();
			__atomic_store_n(&start_state, 2, __ATOMIC_RELEASE);
		}
		else
		{
			while (__atomic_load_n(&start_state, __ATOMIC_ACQUIRE) != 2)
				spin();
		}
	}
	ticks = time_base() - start;
	/* (whole seconds apart from the rest: ticks * 1e9 would overflow in 6 minutes) */
	return ticks / TIMEBASE_HZ * 1000000000ULL + ticks % TIMEBASE_HZ * 1000000000ULL / TIMEBASE_HZ;
}

/* the wall clock: read once from the console (libxenon's gettimeofday asks
the system management controller, which is slow), then carried by the time base */
static uint64_t wall_clock_start_nanoseconds(void)
{
	static uint64_t wall_start;
	static int known;

	if (!known)
	{
		struct timeval now = { 0, 0 };

		gettimeofday(&now, NULL);
		wall_start = (uint64_t)now.tv_sec * 1000000000ULL + (uint64_t)now.tv_usec * 1000ULL - nanoseconds_since_start();
		known = 1;
	}
	return wall_start;
}

/* the time base when a clock (as clock_gettime gives it) reads `at`: for the waits' deadlines */
static uint64_t time_base_at(clockid_t clock, const struct timespec *at)
{
	uint64_t value = (uint64_t)at->tv_sec * 1000000000ULL + (uint64_t)at->tv_nsec, now_ns, now_tb;

	if (clock == CLOCK_REALTIME)
	{
		uint64_t wall = wall_clock_start_nanoseconds();

		value = value > wall ? value - wall : 0;
	}
	now_tb = time_base();
	now_ns = nanoseconds_since_start();
	if (value <= now_ns)
		return now_tb;
	value -= now_ns;
	return now_tb + value / 1000000000ULL * TIMEBASE_HZ + value % 1000000000ULL * TIMEBASE_HZ / 1000000000ULL;
}

int clock_gettime(clockid_t clock, struct timespec *out)
{
	uint64_t value = nanoseconds_since_start();

	if (!out)
		return errno = EINVAL, -1;
	if (clock == CLOCK_REALTIME)
		value += wall_clock_start_nanoseconds();
	out->tv_sec = (time_t)(value / 1000000000ULL);
	out->tv_nsec = (long)(value % 1000000000ULL);
	return 0;
}

int nanosleep(const struct timespec *request, struct timespec *remaining)
{
	uint64_t until;

	CALLER();
	if (!request || request->tv_nsec < 0 || request->tv_nsec >= 1000000000L)
		return errno = EINVAL, -1;
	until = nanoseconds_since_start() + (uint64_t)request->tv_sec * 1000000000ULL + (uint64_t)request->tv_nsec;
	if (xenon_wait_mode != XENON_WAIT_SPIN || xenon_wait_stats)
	{
		static const volatile uint32_t never;
		uint64_t began = time_base(), deadline = began + (uint64_t)request->tv_sec * TIMEBASE_HZ +
			(uint64_t)request->tv_nsec * TIMEBASE_HZ / 1000000000ULL;
		uint32_t naps_taken = 0;

		WHERE("sleeping");
		if (xenon_wait_mode != XENON_WAIT_SPIN)
			xenon_wait_word(XW_SLEEP, &never, 0, deadline);
		else
		{
			while (nanoseconds_since_start() < until)
				spin(), naps_taken++;
			xenon_wait_note(XW_SLEEP, began, time_base(), deadline, naps_taken);
		}
	}
	while (nanoseconds_since_start() < until)
	{
		WHERE("sleeping");
		spin();
	}
	if (remaining)
		remaining->tv_sec = 0, remaining->tv_nsec = 0;
	return 0;
}

int clock_nanosleep(clockid_t clock, int flags, const struct timespec *request, struct timespec *remaining)
{
	if (flags & TIMER_ABSTIME)
	{
		struct timespec now;

		if (!request)
			return EINVAL;
		if (xenon_wait_mode != XENON_WAIT_SPIN)
		{
			static const volatile uint32_t never;

			xenon_wait_word(XW_SLEEP, &never, 0, time_base_at(clock, request));
		}
		else if (xenon_wait_stats)
		{
			uint64_t began = time_base(), deadline = time_base_at(clock, request);
			uint32_t naps_taken = 0;

			for (;;)
			{
				clock_gettime(clock, &now);
				if (now.tv_sec > request->tv_sec || (now.tv_sec == request->tv_sec && now.tv_nsec >= request->tv_nsec))
					break;
				spin(), naps_taken++;
			}
			xenon_wait_note(XW_SLEEP, began, time_base(), deadline, naps_taken);
		}
		for (;;)
		{
			clock_gettime(clock, &now);
			if (now.tv_sec > request->tv_sec || (now.tv_sec == request->tv_sec && now.tv_nsec >= request->tv_nsec))
				return 0;
			spin();
		}
	}
	return nanosleep(request, remaining) ? errno : 0;
}

int sched_yield(void)
{
	WHERE("yielding");
	CALLER();
	spin();
	return 0;
}

/* ---------- 64-bit atomic values

A 32-bit program has no 64-bit atomic instructions (the processor has, but not
for code built as 32-bit), so the compiler calls these: the few in the layer
(xbox_kernel.c's clock) share one lock. */

static uint32_t atomic_64_lock;

static void atomic_64_enter(void)
{
	uint32_t expected = 0;

	while (!__atomic_compare_exchange_n(&atomic_64_lock, &expected, 1, 0, __ATOMIC_ACQUIRE, __ATOMIC_RELAXED))
	{
		expected = 0;
		spin();
	}
}

uint64_t __atomic_load_8(const volatile void *address, int order)
{
	uint64_t value;

	(void)order;
	atomic_64_enter();
	value = *(const volatile uint64_t *)address;
	__atomic_store_n(&atomic_64_lock, 0, __ATOMIC_RELEASE);
	return value;
}

void __atomic_store_8(volatile void *address, uint64_t value, int order)
{
	(void)order;
	atomic_64_enter();
	*(volatile uint64_t *)address = value;
	__atomic_store_n(&atomic_64_lock, 0, __ATOMIC_RELEASE);
}

int __atomic_compare_exchange_8(volatile void *address, void *expected, uint64_t desired, int weak, int success, int failure)
{
	int swapped;

	(void)weak; (void)success; (void)failure;
	atomic_64_enter();
	swapped = *(volatile uint64_t *)address == *(uint64_t *)expected;
	if (swapped)
		*(volatile uint64_t *)address = desired;
	else
		*(uint64_t *)expected = *(volatile uint64_t *)address;
	__atomic_store_n(&atomic_64_lock, 0, __ATOMIC_RELEASE);
	return swapped;
}

/* ---------- mutexes

One word: 0xFFFFFFFF is PTHREAD_MUTEX_INITIALIZER (free, not recursive).
Otherwise bit 30 says recursive, bits 24-28 hold the owner (its number + 1, 0 when free) and the low 24 bits how many times
it holds it. (Four bits until 2026-12-21: with more than 15 threads the next one's locks would have looked free.) */

#define MUTEX_STATIC 0xFFFFFFFFu
#define MUTEX_RECURSIVE 0x40000000u
#define MUTEX_OWNER(value) (((value) >> 24) & 31)
#define MUTEX_COUNT 0x00FFFFFFu
typedef char mutex_owner_has_room[LOGICAL_THREADS < 31 ? 1 : -1];

int pthread_mutexattr_init(pthread_mutexattr_t *attributes)
{
	if (!attributes)
		return EINVAL;
	memset(attributes, 0, sizeof(*attributes));
	attributes->is_initialized = 1;
	attributes->type = PTHREAD_MUTEX_DEFAULT;
	return 0;
}

int pthread_mutexattr_destroy(pthread_mutexattr_t *attributes)
{
	(void)attributes;
	return 0;
}

int pthread_mutexattr_settype(pthread_mutexattr_t *attributes, int type)
{
	if (!attributes)
		return EINVAL;
	attributes->type = type;
	attributes->recursive = type == PTHREAD_MUTEX_RECURSIVE;
	return 0;
}

int pthread_mutex_init(pthread_mutex_t *mutex, const pthread_mutexattr_t *attributes)
{
	if (!mutex)
		return EINVAL;
	*mutex = attributes && (attributes->recursive || attributes->type == PTHREAD_MUTEX_RECURSIVE) ? MUTEX_RECURSIVE : 0;
	return 0;
}

int pthread_mutex_destroy(pthread_mutex_t *mutex)
{
	(void)mutex;
	return 0;
}

/* 0 taken, EBUSY another thread has it, EDEADLK this thread has it and it is not recursive */
static int mutex_try(pthread_mutex_t *mutex)
{
	uint32_t me = logical_thread() + 1, value = __atomic_load_n(mutex, __ATOMIC_ACQUIRE);

	if (value == MUTEX_STATIC || !MUTEX_OWNER(value))
	{
		uint32_t kind = value == MUTEX_STATIC ? 0 : (value & MUTEX_RECURSIVE);

		return __atomic_compare_exchange_n(mutex, &value, kind | (me << 24) | 1, 0, __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE)
			? 0 : EBUSY;
	}
	if (MUTEX_OWNER(value) != me)
		return EBUSY;
	if (!(value & MUTEX_RECURSIVE))
		return EDEADLK;
	__atomic_store_n(mutex, value + 1, __ATOMIC_RELEASE); /* (ours: nobody else writes it) */
	return 0;
}

int pthread_mutex_lock(pthread_mutex_t *mutex)
{
	int result;

	CALLER();
	if (!mutex)
		return EINVAL;
	if ((result = mutex_try(mutex)) != EBUSY)
		return result;
	{
		uint64_t began = time_base();
		uint32_t naps_taken = 0;

		while ((result = mutex_try(mutex)) == EBUSY)
		{
			WHERE("waiting for a mutex");
			if (xenon_wait_mode != XENON_WAIT_SPIN)
			{
				uint32_t value = __atomic_load_n(mutex, __ATOMIC_RELAXED);

				/* (until the word changes; freed already: taken again at once) */
				if (value != MUTEX_STATIC && MUTEX_OWNER(value))
					xenon_wait_word(XW_MUTEX, mutex, value, 0);
			}
			else
				spin(), naps_taken++;
		}
		if (xenon_wait_mode == XENON_WAIT_SPIN && xenon_wait_stats)
			xenon_wait_note(XW_MUTEX, began, time_base(), xenon_wait_posted_at(mutex), naps_taken);
	}
	return result;
}

int pthread_mutex_trylock(pthread_mutex_t *mutex)
{
	int result;

	if (!mutex)
		return EINVAL;
	result = mutex_try(mutex);
	return result == EDEADLK ? EBUSY : result;
}

int pthread_mutex_unlock(pthread_mutex_t *mutex)
{
	uint32_t me = logical_thread() + 1, value;

	if (!mutex)
		return EINVAL;
	value = __atomic_load_n(mutex, __ATOMIC_ACQUIRE);
	if (value == MUTEX_STATIC || MUTEX_OWNER(value) != me)
		return EPERM;
	if (xenon_wait_stats && (value & MUTEX_COUNT) <= 1)
		xenon_wait_posted(mutex);
	__atomic_store_n(mutex, (value & MUTEX_COUNT) > 1 ? value - 1 : (value & MUTEX_RECURSIVE), __ATOMIC_RELEASE);
	return 0;
}

/* ---------- condition variables: a counter that every signal moves on */

int pthread_cond_init(pthread_cond_t *condition, const pthread_condattr_t *attributes)
{
	(void)attributes;
	if (!condition)
		return EINVAL;
	*condition = 0;
	return 0;
}

int pthread_cond_destroy(pthread_cond_t *condition)
{
	(void)condition;
	return 0;
}

int pthread_cond_signal(pthread_cond_t *condition)
{
	if (!condition)
		return EINVAL;
	xenon_wait_posted(condition);
	__atomic_add_fetch(condition, 1, __ATOMIC_SEQ_CST);
	return 0;
}

int pthread_cond_broadcast(pthread_cond_t *condition)
{
	return pthread_cond_signal(condition);
}

/* The log on the drive (HALO_XENON_DISK_LOG; xenon_run.c, xenon_log_work): written by a thread
that waits for a condition. Here and not in spin(): a thread in this wait has
given its mutex back and is in no file code, where a mutex's waiter may be.
0 unless the setting is on. */
extern void xenon_log_work(unsigned int thread) __attribute__((weak));
static int log_work_wanted(void)
{
	/* (the game's own log file is written there, too) */
	return xenon_log_work != NULL;
}

/* (xenon_waits.c: the log writers' turn in a condition's wait) */
void xenon_threads_log_work(void)
{
	if (log_work_wanted())
		xenon_log_work(hardware_thread());
}
int xenon_threads_logs_on(void)
{
	return log_work_wanted();
}

static int cond_wait(pthread_cond_t *condition, pthread_mutex_t *mutex, const struct timespec *until)
{
	uint32_t seen;
	int result = 0;

	if (!condition || !mutex)
		return EINVAL;
	seen = __atomic_load_n(condition, __ATOMIC_SEQ_CST);
	if (pthread_mutex_unlock(mutex))
		return EPERM;
	/* (the low-priority wait: xenon_waits.c; the log writers' work is done from its hook turns) */
	if (xenon_wait_mode != XENON_WAIT_SPIN)
	{
		WHERE(until ? "waiting for a condition, with a time limit" : "waiting for a condition");
		while (__atomic_load_n(condition, __ATOMIC_RELAXED) == seen)
			if (!xenon_wait_word(XW_CONDITION, condition, seen, until ? time_base_at(CLOCK_REALTIME, until) : 0))
			{
				result = ETIMEDOUT;
				break;
			}
		pthread_mutex_lock(mutex);
		return result;
	}
	{
	uint64_t began = time_base();
	uint32_t naps_taken = 0;

	while (__atomic_load_n(condition, __ATOMIC_SEQ_CST) == seen)
	{
		WHERE(until ? "waiting for a condition, with a time limit" : "waiting for a condition");
		if (until)
		{
			struct timespec now;

			clock_gettime(CLOCK_REALTIME, &now);
			if (now.tv_sec > until->tv_sec || (now.tv_sec == until->tv_sec && now.tv_nsec >= until->tv_nsec))
			{
				result = ETIMEDOUT;
				break;
			}
		}
		if (log_work_wanted())
			xenon_log_work(hardware_thread());
		spin();
		naps_taken++;
	}
	if (xenon_wait_stats)
		xenon_wait_note(XW_CONDITION, began, time_base(), result ? 0 : xenon_wait_posted_at(condition), naps_taken);
	}
	pthread_mutex_lock(mutex);
	return result;
}

int pthread_cond_timedwait(pthread_cond_t *condition, pthread_mutex_t *mutex, const struct timespec *until)
{
	CALLER();
	return cond_wait(condition, mutex, until);
}

int pthread_cond_wait(pthread_cond_t *condition, pthread_mutex_t *mutex)
{
	CALLER();
	return cond_wait(condition, mutex, NULL);
}

/* ---------- once */

int pthread_once(pthread_once_t *once, void (*routine)(void))
{
	int expected = 0;

	if (!once || !routine)
		return EINVAL;
	/* init_executed: 0 not run, 1 running, 2 done */
	if (__atomic_compare_exchange_n(&once->init_executed, &expected, 1, 0, __ATOMIC_SEQ_CST, __ATOMIC_SEQ_CST))
	{
		routine();
		__atomic_store_n(&once->init_executed, 2, __ATOMIC_SEQ_CST);
	}
	else
	{
		uint32_t value;

		while ((value = (uint32_t)__atomic_load_n(&once->init_executed, __ATOMIC_SEQ_CST)) != 2)
		{
			if (xenon_wait_mode != XENON_WAIT_SPIN)
				xenon_wait_word(XW_JOIN, (const volatile uint32_t *)&once->init_executed, value, 0);
			else
				spin();
		}
	}
	return 0;
}

/* ---------- thread-local storage

A __thread variable is at a fixed distance from register r2 (clang -ftls-model=local-exec): reading one is two instructions.
Every thread has a copy of all of them, made from the starting values the linker script gathers (xenon_tls_begin to xenon_tls_end). The first thread's copy is filled, and its r2 set, before
anything else of the program runs; another thread's here, when it starts. A turn given to
another thread of the same hardware thread takes r2 along: setjmp and longjmp keep it. libxenon and its C library use r2
nowhere, and its exception handlers save and restore it.

(Until 2026-12-21 the compiler's emulated kind, a call to __emutls_get_address with the hardware thread's number and two
tables behind it: 2.9 ms a frame of the game's thread in a30's fight, 3.9 with the questions around it, and as much again
spread over the other threads.) */
extern char xenon_tls_begin[], xenon_tls_end[];
#define TLS_POINTER_BIAS 0x7000   /* (the 32-bit PowerPC ELF rule: r2 points this far past the copy's start) */
static char *tls_copies[LOGICAL_THREADS];
static char *tls_loops;   /* what r2 points into while hardware_loop gives turns: it uses no such variable itself */

static size_t tls_bytes(void)
{
	return (size_t)(xenon_tls_end - xenon_tls_begin);
}

/* room for a thread's copy, kept for the threads after it. FALSE: no memory */
static int tls_room(char **copy)
{
	if (!*copy)
		*copy = memalign(128, tls_bytes() + 128);
	return *copy != NULL;
}

/* a new thread's copy, with the starting values; what r2 is to be for it */
static void *tls_fresh(char *copy)
{
	memcpy(copy, xenon_tls_begin, tls_bytes());
	return copy + TLS_POINTER_BIAS;
}

/* ---------- threads */

enum { SLOT_FREE, SLOT_RUNNING, SLOT_FINISHED };

static struct thread_slot
{
	uint32_t state;
	uint32_t generation;
	void *(*start)(void *);
	void *argument, *result;
	void *stack;
	size_t stack_bytes;
	int detached;
	unsigned int hardware;   /* the hardware thread it runs on */
	int begun;               /* its stack has been started; contexts[] holds where it last gave its turn */
} slots[LOGICAL_THREADS];
static pthread_mutex_t slots_lock = PTHREAD_MUTEX_INITIALIZER;
static int secondary_threads_started;

/* the threads' places: one word, taken without giving turns, held for a few lines only */
static uint32_t place_lock;
static unsigned char hardware_running[HARDWARE_THREADS];   /* hardware_loop runs there, or will (xenon_threads_lend) */
static unsigned char last_turn[HARDWARE_THREADS];
static unsigned int turns_had[LOGICAL_THREADS];   /* (each counted by its own hardware thread's loop) */
static int just_finished[HARDWARE_THREADS] = { -1, -1, -1, -1, -1, -1 };
/* the thread that gets the next turn on each hardware thread, if it can go on (-1: the next in turn): a
wait of xenon_waits.c's kind hands its turn to the co-thread whose word changed */
static signed char preferred_turn[HARDWARE_THREADS] = { -1, -1, -1, -1, -1, -1 };
static union { jmp_buf buffer; unsigned char room[512]; } __attribute__((aligned(16)))
	contexts[LOGICAL_THREADS], loops[HARDWARE_THREADS];
#define LOOP_STACK_BYTES (32 * 1024)
static unsigned char loop_stacks[HARDWARE_THREADS][LOOP_STACK_BYTES] __attribute__((aligned(16)));

static void place_enter(void)
{
	uint32_t expected = 0;

	while (!__atomic_compare_exchange_n(&place_lock, &expected, 1, 0, __ATOMIC_ACQUIRE, __ATOMIC_RELAXED))
	{
		expected = 0;
		__asm__ volatile("or 1,1,1");
		__asm__ volatile("or 31,31,31");
		own_priority();
	}
}

static void place_leave(void)
{
	__atomic_store_n(&place_lock, 0, __ATOMIC_RELEASE);
}

/* where threads go (HALO_XENON_PLACE, on unless 0):
core 0: 0 the game, 1 light waits; core 1: 2 the game's drawing, 3 the sound mixer;
core 2: 4 our drawing layer (T1) and the screen wait, 5 the loader and spare jobs.
Every job works at normal priority (2026-12-08; the loader and the HUD decoding were low and the
mixer higher until then): the console's bench showed one level below a busy thread of the same core is 1/27 of the
core, and low beside a napping (low) one is 32 times slower than normal. Only a wait's nap is low
(spin and the lock waits): it has nothing to do and gives the core to the other thread.
HALO_XENON_SPLIT_T1 (on unless 0): T1 on 4 and the mixer on 3; 0 swaps them back (T1 on 3, the
mixer on 4, as before the split). With HALO_XENON_PLACE=0 each new thread takes the first free
hardware thread, as before, and a sixth is refused. */
static void place_settings(void)
{
	if (place_mode < 0)
	{
		const char *setting = getenv("HALO_XENON_PLACE");

		place_mode = !(setting && setting[0] == '0');
		setting = getenv("HALO_XENON_SPLIT_T1");
		split_t1 = place_mode && !(setting && setting[0] == '0');
	}
}
int xenon_place_on(void) { place_settings(); return place_mode; }

int xenon_split_t1_on(void) { place_settings(); return split_t1; }

static const struct { const char *role; unsigned char hardware, priority; } roles[] =
{
	{ "loader", 5, 1 },        /* the game's level loader (cache_files_windows.c) */
	{ "hud decode", 5, 1 },    /* the high-res HUD decoding ahead (hud_hires.c) */
	{ "cache copy", 1, 1 },    /* the game's copy of a level to the cache (cache_files_decompress_windows.c) */
	{ "keyboard", 1, 1 },      /* the game's keyboard and rumble thread (input_xbox.c) */
	{ "mixer", 3, 1 },         /* the sound mixer and music decoding (dsound_sdl.c): 4 without HALO_XENON_SPLIT_T1 */
	{ "t1", 4, 1 },            /* the host of our drawing layer's work, done from its waits: 3 without HALO_XENON_SPLIT_T1 */
	{ "draw", 2, 1 },          /* the game's drawing code, one frame behind the step */
	{ "level part", 2, 1 },    /* the level's next part prepared (game/source/levels/level_part_ahead.c) */
	{ "settings", 1, 1 },      /* the settings pages' file (game/source/menus/options_writer.c): asleep but for a tenth of a second when a page is kept */
	/* the frame's scheduler's loops, slot k on hardware thread k (game/source/scheduler/job_sched.c; the old job system's
	workers and draw-mt's helper, which also used these, went 2026-12-19) */
	{ "job worker 1", 1, 1 },
	{ "job worker 2", 2, 1 },
	{ "job worker 3", 3, 1 },
	{ "job worker 4", 4, 1 },
	{ "job worker 5", 5, 1 },
};
static signed char next_role[LOGICAL_THREADS] = { [0 ... LOGICAL_THREADS - 1] = -1 };

/* names the job of the next thread this thread makes (pthread_create), which decides its place */
void xenon_thread_next(const char *role)
{
	unsigned int index;

	for (index = 0; index < sizeof(roles) / sizeof(roles[0]); index++)
		if (!strcmp(roles[index].role, role))
			next_role[logical_thread()] = (signed char)index;
}

static void __attribute__((noinline, noreturn)) start_on_stack(void *top, void *thread_locals, void (*entry)(void))
{
	*(volatile uint32_t *)top = 0;   /* (the first frame's back chain: none) */
	__asm__ volatile("mr 2,%2\n\tmr 1,%0\n\tmtctr %1\n\tbctrl\n1:\tb 1b" : : "r"(top), "r"(entry), "r"(thread_locals) :
		"memory");
	__builtin_unreachable();
}

void xenon_text_numbers_thread_ends(void);   /* xenon_text_numbers.c */

/* a thread's start, on its own stack: libxenon's task, or hardware_loop's turn */
static void cothread_entry(void)
{
	unsigned int hardware = hardware_thread(), me = current_on[hardware];
	struct thread_slot *slot = &slots[me];

	own_priority();
	if (!setjmp(thread_exits[me].buffer))
		slot->result = slot->start(slot->argument);
	/* (else: stopped while it waited, xenon_threads_stop) */
	xenon_text_numbers_thread_ends();
	hardware = hardware_thread();
	/* (marked finished by the loop, once this stack is left: a joiner may free it) */
	just_finished[hardware] = (int)me;
	longjmp(loops[hardware].buffer, 1);
}

/* what libxenon runs on a hardware thread: gives turns to the threads placed there, one at a time
(each runs until it waits: spin), and returns, giving the hardware thread back, when none is left */
static void hardware_loop(void)
{
	__asm__ volatile("mr 2,%0" : : "r"(tls_loops + TLS_POINTER_BIAS));
	setjmp(loops[hardware_thread()].buffer);
	for (;;)
	{
		unsigned int hardware = hardware_thread(), step, pick = LOGICAL_THREADS;

		place_enter();
		if (just_finished[hardware] >= 0)
		{
			struct thread_slot *done = &slots[just_finished[hardware]];

			just_finished[hardware] = -1;
			cothreads_on[hardware]--;
			__atomic_store_n(&done->state, SLOT_FINISHED, __ATOMIC_SEQ_CST);
		}
		if (preferred_turn[hardware] >= 0)
		{
			unsigned int candidate = (unsigned int)preferred_turn[hardware];

			preferred_turn[hardware] = -1;
			if (slots[candidate].hardware == hardware &&
				__atomic_load_n(&slots[candidate].state, __ATOMIC_SEQ_CST) == SLOT_RUNNING)
				pick = candidate;
		}
		for (step = 1; pick == LOGICAL_THREADS && step <= LOGICAL_THREADS; step++)
		{
			unsigned int candidate = (last_turn[hardware] + step) % LOGICAL_THREADS;

			if (candidate && slots[candidate].hardware == hardware &&
				__atomic_load_n(&slots[candidate].state, __ATOMIC_SEQ_CST) == SLOT_RUNNING)
			{
				pick = candidate;
				break;
			}
		}
		if (pick == LOGICAL_THREADS)
		{
			hardware_running[hardware] = 0;
			place_leave();
			return;
		}
		last_turn[hardware] = (unsigned char)pick;
		current_on[hardware] = (unsigned char)pick;
		turns_had[pick]++;
		place_leave();
		if (!slots[pick].begun)
		{
			slots[pick].begun = 1;
			start_on_stack(xenon_thread_stack_top(slots[pick].stack, slots[pick].stack_bytes), tls_fresh(tls_copies[pick]),
				cothread_entry);
		}
		longjmp(contexts[pick].buffer, 1);
	}
}

/* ---------- a hardware thread lent to a task that is none of these threads (the launcher's ring, a task of
libxenon's own, from before the game's first thread until the game fades in)

While it is lent, a thread made for that hardware thread is placed there and pthread_create returns; it begins when the
task ends, which as its last act calls xenon_threads_go_on. (halo_dd19, 2026-12-21: pthread_create waited for the hardware
thread, on the game's thread; the ring waits for the game's first picture, so both stood until the ring's limit.) A thread
that the lender waits for must not be placed there. */
void xenon_threads_lend(unsigned int hardware, int lent)
{
	place_enter();
	hardware_running[hardware] = (unsigned char)lent;
	place_leave();
}

/* on the lent hardware thread, in its task: the threads placed there get their turns from here, until none is left */
void xenon_threads_go_on(void)
{
	hardware_loop();
}

/* this thread's turn ends; it goes on later from here (spin, xenon_thread_yield) */
static void cothread_turn(unsigned int hardware)
{
	unsigned int me = current_on[hardware];

	if (!setjmp(contexts[me].buffer))
		longjmp(loops[hardware].buffer, 1);
}

/* (xenon_waits.c) the threads placed on a hardware thread, running or not started */
unsigned int xenon_threads_cothread_list(unsigned int hardware, unsigned char out[LOGICAL_THREADS])
{
	unsigned int thread, count = 0;

	for (thread = 1; thread < LOGICAL_THREADS; thread++)
		if (slots[thread].hardware == hardware && __atomic_load_n(&slots[thread].state, __ATOMIC_ACQUIRE) == SLOT_RUNNING)
			out[count++] = (unsigned char)thread;
	return count;
}
int xenon_threads_begun(unsigned int logical)
{
	return logical < LOGICAL_THREADS && slots[logical].begun;
}

/* A thread left out: it could go on at the last look and at this one (by the first thread, every ten seconds) and had no
turn between them, while the others of its hardware thread had more than going round twice gives them. Turns go round, so
there is none; one that is (the check of the saves, halo_dd31 to dd52: the menu was dead and no line said why) is a fault */
extern int xenon_wait_could_go_on(unsigned int thread);
static void turns_look(void)
{
	static unsigned int turns_before[LOGICAL_THREADS], generation[LOGICAL_THREADS];
	static unsigned char could_before[LOGICAL_THREADS];
	unsigned int thread, other, others, had[LOGICAL_THREADS];

	for (thread = 1; thread < LOGICAL_THREADS; thread++)
		had[thread] = __atomic_load_n(&turns_had[thread], __ATOMIC_RELAXED);
	for (thread = 1; thread < LOGICAL_THREADS; thread++)
	{
		const struct thread_slot *slot = &slots[thread];
		int could = __atomic_load_n(&slot->state, __ATOMIC_ACQUIRE) == SLOT_RUNNING && xenon_wait_could_go_on(thread);

		if (could && could_before[thread] && slot->generation == generation[thread] && had[thread] == turns_before[thread])
		{
			for (others = 0, other = 1; other < LOGICAL_THREADS; other++)
				if (other != thread && slots[other].hardware == slot->hardware)
					others += had[other] - turns_before[other];
			if (others > 2 * LOGICAL_THREADS)
				printf("xenon: FAULT: thread %u (%s) on hardware thread %u could go on and got no turn since the last look; the "
					"others there had %u\n", thread, xenon_thread_role(thread), slot->hardware, others);
		}
		could_before[thread] = (unsigned char)could;
		generation[thread] = slot->generation;
	}
	memcpy(turns_before, had, sizeof(had));
}
/* this thread's turn ends and `logical` (another thread of this hardware thread) gets the next */
void xenon_threads_turn_to(unsigned int hardware, int logical)
{
	preferred_turn[hardware] = (signed char)logical;
	cothread_turn(hardware);
}
/* the job a thread was made for (HALO_XENON_PLACE's roles), for the waits' lines */
static const char *slot_roles[LOGICAL_THREADS] = { "game" };
const char *xenon_thread_role(unsigned int logical)
{
	return logical < LOGICAL_THREADS && slot_roles[logical] ? slot_roles[logical] : "unnamed";
}

/* a thread's handle: its generation and its logical thread; never 0 */
#define HANDLE(generation, thread) ((pthread_t)((((generation) + 1) << 8) | (thread)))
#define HANDLE_THREAD(handle) ((handle) & 255)

pthread_t pthread_self(void)
{
	unsigned int thread = logical_thread();

	return HANDLE(slots[thread].generation, thread);
}

int pthread_equal(pthread_t a, pthread_t b)
{
	return a == b;
}

int pthread_attr_init(pthread_attr_t *attributes)
{
	if (!attributes)
		return EINVAL;
	memset(attributes, 0, sizeof(*attributes));
	attributes->is_initialized = 1;
	attributes->stacksize = DEFAULT_STACK_BYTES;
	attributes->detachstate = PTHREAD_CREATE_JOINABLE;
	return 0;
}

int pthread_attr_destroy(pthread_attr_t *attributes)
{
	(void)attributes;
	return 0;
}

int pthread_attr_setstacksize(pthread_attr_t *attributes, size_t bytes)
{
	if (!attributes)
		return EINVAL;
	attributes->stacksize = (int)bytes;
	return 0;
}

int pthread_attr_setdetachstate(pthread_attr_t *attributes, int state)
{
	if (!attributes)
		return EINVAL;
	attributes->detachstate = state;
	return 0;
}

int pthread_create(pthread_t *out, const pthread_attr_t *attributes, void *(*start)(void *), void *argument)
{
	size_t stack_bytes = attributes && attributes->stacksize > 0 ? (size_t)attributes->stacksize : DEFAULT_STACK_BYTES;
	unsigned int thread, hardware = 0, priority = 1, start_loop = 0;
	int role = next_role[logical_thread()], result = EAGAIN;
	const char *role_name = role >= 0 ? roles[role].role : "unnamed";

	next_role[logical_thread()] = -1;
	if (!start)
		return EINVAL;
	if (stack_bytes < MINIMUM_STACK_BYTES)
		stack_bytes = MINIMUM_STACK_BYTES;
	stack_bytes = (stack_bytes + 0xFFF) & ~(size_t)0xFFF;
	place_settings();

	pthread_mutex_lock(&slots_lock);
	if (!secondary_threads_started)
	{
		xenon_thread_startup(); /* wakes the other hardware threads, once */
		secondary_threads_started = 1;
	}
	if (place_mode)
	{
		/* (a thread nobody named waits lightly beside the game: hardware thread 1) */
		hardware = role >= 0 ? roles[role].hardware : 1;
		priority = role >= 0 ? roles[role].priority : 1;
		if (!split_t1 && role >= 0 && !strcmp(roles[role].role, "mixer"))
			hardware = 4;
		if (!split_t1 && role >= 0 && !strcmp(roles[role].role, "t1"))
			hardware = 3;
	}
	else
	{
		place_enter();
		for (hardware = 1; hardware < HARDWARE_THREADS; hardware++)
			if (!cothreads_on[hardware] && !hardware_running[hardware])
				break;
		place_leave();
		if (hardware == HARDWARE_THREADS)
			hardware = 0;
	}
	for (thread = 1; hardware && thread < LOGICAL_THREADS; thread++)
	{
		struct thread_slot *slot = &slots[thread];
		uint32_t state = __atomic_load_n(&slot->state, __ATOMIC_SEQ_CST);

		/* free, or finished and nobody is going to join it */
		if (state == SLOT_RUNNING || (state == SLOT_FINISHED && !slot->detached))
			continue;
		free(slot->stack);
		slot->stack = malloc(stack_bytes);
		if (!slot->stack || !tls_room(&tls_copies[thread]) || !tls_room(&tls_loops))
		{
			result = ENOMEM;
			break;
		}
		slot->generation++;
		slot->start = start;
		slot->argument = argument;
		slot->result = NULL;
		slot->stack_bytes = stack_bytes;
		/* (filled with a pattern, so the part never written can be told later: xenon_threads_stacks_line) */
		memset(slot->stack, 0xA5, stack_bytes);
		slot->detached = attributes && attributes->detachstate == PTHREAD_CREATE_DETACHED;
		slot->hardware = hardware;
		slot->begun = 0;
		slot_priority[thread] = (unsigned char)priority;
		slot_roles[thread] = role_name;
		place_enter();
		__atomic_store_n(&slot->state, SLOT_RUNNING, __ATOMIC_SEQ_CST);
		cothreads_on[hardware]++;
		if (!hardware_running[hardware])
			hardware_running[hardware] = 1, start_loop = 1;
		place_leave();
		/* (libxenon may still be finishing the loop before this one on that hardware thread: wait for it) */
		if (start_loop)
			while (xenon_run_thread_task((int)hardware, xenon_thread_stack_top(loop_stacks[hardware], LOOP_STACK_BYTES),
				(void *)hardware_loop))
				spin();
		if (out)
			*out = HANDLE(slot->generation, thread);
		xenon_threads_started++;
		printf("xenon: thread %lu started on hardware thread %u (thread %u there, %s, %s priority): function at %p\n",
			xenon_threads_started, hardware, cothreads_on[hardware], role_name,
			priority == 0 ? "low" : priority == 2 ? "higher" : "normal", (void *)start);
		result = 0;
		break;
	}
	pthread_mutex_unlock(&slots_lock);
	/* (whoever asked may never look: the game's writers of a profile do not) */
	if (result)
		printf("xenon: FAULT: REFUSED: a thread was asked for (%s, function at %p) and not made: %s\n", role_name, (void *)start,
			result == ENOMEM ? "no memory for it" : "every place is taken, or no hardware thread is free");
	return result;
}

int pthread_join(pthread_t handle, void **result)
{
	unsigned int thread = HANDLE_THREAD(handle);
	struct thread_slot *slot;

	if (thread < 1 || thread >= LOGICAL_THREADS)
		return ESRCH;
	slot = &slots[thread];
	if (HANDLE(slot->generation, thread) != handle)
		return ESRCH;
	while (__atomic_load_n(&slot->state, __ATOMIC_SEQ_CST) == SLOT_RUNNING)
	{
		WHERE("waiting for a thread to end");
		if (xenon_wait_mode != XENON_WAIT_SPIN)
			xenon_wait_word(XW_JOIN, &slot->state, SLOT_RUNNING, 0);
		else
			spin();
	}
	if (result)
		*result = slot->result;
	__atomic_store_n(&slot->state, SLOT_FREE, __ATOMIC_SEQ_CST);
	return 0;
}

int pthread_detach(pthread_t handle)
{
	unsigned int thread = HANDLE_THREAD(handle);

	if (thread < 1 || thread >= LOGICAL_THREADS || HANDLE(slots[thread].generation, thread) != handle)
		return ESRCH;
	slots[thread].detached = 1;
	return 0;
}

/* asks every other thread to leave and gives them up to two seconds; returns
how many are still running (a thread that never waits cannot be stopped) */
int xenon_threads_stop(void)
{
	/* (10 s, was 2: a thread in a long drive read reaches its next wait later than that, and one left running goes on
	into the next program's memory: the default build, sent the launcher at the end of c40's heaviest battle, said
	"1 thread could not be stopped" and the console stopped answering) */
	uint64_t until = nanoseconds_since_start() + 10000000000ULL;
	unsigned int thread;
	int running;

	xenon_threads_stopping = 1;
	do
	{
		running = 0;
		for (thread = 1; thread < LOGICAL_THREADS; thread++)
			if (__atomic_load_n(&slots[thread].state, __ATOMIC_SEQ_CST) == SLOT_RUNNING)
				running++;
	}
	while (running && nanoseconds_since_start() < until);
	/* (which ones, for the log) */
	for (thread = 1; running && thread < LOGICAL_THREADS; thread++)
		if (__atomic_load_n(&slots[thread].state, __ATOMIC_SEQ_CST) == SLOT_RUNNING)
		{
			extern const char *xenon_thread_role(unsigned int logical);

			printf("xenon: thread %u (%s, hardware thread %u) did not stop in 10 s\n", thread,
				xenon_thread_role(thread) ? xenon_thread_role(thread) : "?", (unsigned int)slots[thread].hardware);
		}
	return running;
}

void xenon_threads_stacks_line(void)
{
	/* (a look at every thread's stack read 1.5 MB, a byte at a time, on the game's thread: one thread's a line, the
	others as they were last read, 2026-12-21) */
	static size_t read_before[LOGICAL_THREADS];
	static const unsigned char *whose[LOGICAL_THREADS];
	static unsigned int turn;
	char text[600];
	int at = 0, looked = 0;
	unsigned int thread, count;

	for (count = 0; count < LOGICAL_THREADS && !looked; count++)
	{
		const unsigned char *stack;

		turn = turn % (LOGICAL_THREADS - 1) + 1;
		stack = slots[turn].stack;
		if (stack && slots[turn].stack_bytes && __atomic_load_n(&slots[turn].state, __ATOMIC_SEQ_CST) == SLOT_RUNNING)
		{
			size_t untouched = 0;

			while (untouched + 4 <= slots[turn].stack_bytes && *(const uint32_t *)(const void *)(stack + untouched) == 0xA5A5A5A5u)
				untouched += 4;
			read_before[turn] = untouched;
			whose[turn] = stack;
			looked = 1;
		}
	}
	for (thread = 1; thread < LOGICAL_THREADS && at < (int)sizeof(text) - 60; thread++)
	{
		const unsigned char *stack = slots[thread].stack;
		size_t bytes = slots[thread].stack_bytes, untouched = read_before[thread];

		if (!stack || !bytes || whose[thread] != stack || __atomic_load_n(&slots[thread].state, __ATOMIC_SEQ_CST) != SLOT_RUNNING)
			continue;
		at += snprintf(text + at, sizeof(text) - at, " %u %s %u/%u KB", thread,
			xenon_thread_role(thread) ? xenon_thread_role(thread) : "?", (unsigned int)((bytes - untouched) / 1024),
			(unsigned int)(bytes / 1024));
	}
	if (at)
		printf("xenon: stacks, most ever used / size:%s\n", text);
}

/* ---------- the calls another thread is inside of */

/* whether the word at `at` begins a chain of stack frames that leads up to the stack's top */
static int frames_lead_up(uint32_t at, uint32_t low, uint32_t high)
{
	int frames;

	for (frames = 0; frames < 200; frames++)
	{
		uint32_t next;

		if (at < low || at > high - 8 || (at & 7))
			return 0;
		next = *(const volatile uint32_t *)(uintptr_t)at;
		if (!next || next >= high - 512)
			return frames > 0;
		if (next <= at)
			return 0;
		at = next;
	}
	return 0;
}

/* The calls the thread of that role is inside of, the innermost first, as return addresses: how many. Read from its stack by
another thread while it runs on, for a block that never ends (job_sched_frame.inc, 2026-12-22). Its stack pointer is
not to be had from here: the lowest word that changes within a few milliseconds lies in its innermost frames. A loop that writes
nothing on its stack is shown by the deepest calls it made before, which may be over: *moves is 0 then (a wait writes the same
words each time round, and led an hour astray, 2026-12-23: its place is in the status line, sched_yield) */
int xenon_thread_calls(const char *role, unsigned long *calls, int most, int *moves)
{
	unsigned int thread;
	uint32_t low, high, at, words, index, lowest;
	uint32_t *seen;
	int count = 0, look;

	for (thread = 1; thread < LOGICAL_THREADS; thread++)
		if (slots[thread].stack && slots[thread].stack_bytes && xenon_thread_role(thread) && !strcmp(xenon_thread_role(thread), role) &&
			__atomic_load_n(&slots[thread].state, __ATOMIC_SEQ_CST) == SLOT_RUNNING)
			break;
	if (thread == LOGICAL_THREADS)
		return 0;
	low = (uint32_t)(uintptr_t)slots[thread].stack;
	high = low + (uint32_t)slots[thread].stack_bytes;
	while (low < high && *(const uint32_t *)(uintptr_t)low == 0xA5A5A5A5u)
		low += 4;
	low = (low + 15) & ~15u;
	words = (high - low) / 4;
	seen = malloc(words * 4);
	if (!seen)
		return 0;
	for (index = 0; index < words; index++)
		seen[index] = ((const volatile uint32_t *)(uintptr_t)low)[index];
	lowest = words;
	for (look = 0; look < 40; look++)
		for (index = 0; index < lowest; index++)
			if (((const volatile uint32_t *)(uintptr_t)low)[index] != seen[index])
				lowest = index;
	free(seen);
	*moves = lowest < words;
	/* (the frame that word is in: the nearest place below it that begins a chain past it; none changed: the deepest chain) */
	if (lowest < words)
	{
		for (at = (low + lowest * 4) & ~7u; at > low; at -= 8)
			if (frames_lead_up(at, low, high) && *(const uint32_t *)(uintptr_t)at > low + lowest * 4)
				break;
	}
	else
		for (at = low; at < high - 8 && !frames_lead_up(at, low, high); at += 8)
			;
	while (count < most && at >= low && at < high - 16)
	{
		const uint32_t next = *(const volatile uint32_t *)(uintptr_t)at;

		if (next <= at || next > high - 8)
			break;
		calls[count++] = *(const volatile uint32_t *)(uintptr_t)(next + 4);
		at = next;
	}
	return count;
}
