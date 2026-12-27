/*
TICK_JOBS.C

Halo 360 FPS tick-mt (2026-12-17): see tick_jobs.h.
*/

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "cseries.h"
#include "objects.h"
long game_time_get(void);
#include "tick_jobs.h"
#include "tick_decision.h"
#include "actor_copies.h"
#include "ai_claims.h"
#include "ai_speech_queue.h"
#include "hits_after.h"
#include "tick_slowest.h"
#include "job_sched.h"
#include "wait_near.h"
#include "halo_side_rule.h"
#include "units.h"
#include "tick_beside.h"
#include "tick_was.h"
#include "ai_examined.h"
#include "tick_carried.h"
#include "object_links.h"
#include "speed/fast_copy.h"
#include "speed/object_lines.h"

boolean vehicle_riding_enabled(void);

void platform_log(char const *format, ...);

#include "tick_clock.h"
#ifdef HALO_XENON
#include "xbox360/graphics/xenon_split_draw_asm.h"
#define TICKS_PER_US 49.875
static unsigned long long tick_now(void) { return (unsigned long long)ticks_now(); }
#else
#define TICKS_PER_US 1000.0
#include <pthread.h>   /* (struct timespec, which the reference build's strict ANSI mode hides in time.h) */
#ifndef CLOCK_MONOTONIC
#define CLOCK_MONOTONIC 1
#endif
static unsigned long long tick_now(void)
{
	struct timespec t;

	clock_gettime(CLOCK_MONOTONIC, &t);
	return (unsigned long long)t.tv_sec * 1000000000ull + (unsigned long long)t.tv_nsec;
}
#endif

static void tick_shared_owner_line(const struct sched_block *block, int slot);

#define TYPES 13   /* the object types (objects.h), and 12: unknown */
static const char *const type_names[TYPES] = { "biped", "vehicle", "weapon", "equipment", "garbage", "projectile",
	"scenery", "machine", "control", "light", "placeholder", "sound scenery", "?" };

/* how many times a vehicle met one who had latched on to somebody in that very step (tick_hangs_on_somebody) */
static volatile unsigned long hung_passed_by;

/* who takes the shared lock while the jobs run: the callers of tick_shared_enter (the guard wrappers' return addresses,
the guarded function itself, read with the build's .symbols), counted in a small table for the "tick jobs" line */
#define LOCK_CALLERS 32
static struct
{
	void *volatile caller;
	unsigned long takes, waits;
	/* (ticks of the clock: how long the site held the lock, written by the holder alone, and how long it waited for it:
	a wait is booked to the site that waited, so only the holds say whom the others wait FOR) */
	unsigned long held, waited, longest;   /* (longest: held at once) */
} lock_callers[LOCK_CALLERS];

static int lock_caller_note(void *caller, int waited, unsigned long waited_for)
{
	unsigned int slot = ((unsigned long)caller >> 2) % LOCK_CALLERS, tries;

	for (tries = 0; tries < LOCK_CALLERS; tries++, slot = (slot + 1) % LOCK_CALLERS)
	{
		void *was = lock_callers[slot].caller;

		if (was == caller || (!was && __sync_bool_compare_and_swap(&lock_callers[slot].caller, NULL, caller)) ||
			lock_callers[slot].caller == caller)
		{
			__sync_fetch_and_add(&lock_callers[slot].takes, 1);
			if (waited)
				__sync_fetch_and_add(&lock_callers[slot].waits, 1), __sync_fetch_and_add(&lock_callers[slot].waited, waited_for);
			return (int)slot;
		}
	}
	return -1;
}

/* the parts effects make (source/effects/effects.c): calls and time by kind, on any thread */
#define EFFECT_PART_KINDS 8
static unsigned long effect_part_calls[EFFECT_PART_KINDS], effect_part_took[EFFECT_PART_KINDS];

void tick_effect_part_note(int kind, unsigned long long took)
{
	if (kind < 0 || kind >= EFFECT_PART_KINDS)
		return;
	__sync_fetch_and_add(&effect_part_calls[kind], 1);
	__sync_fetch_and_add(&effect_part_took[kind], (unsigned long)took);
}

static void effect_parts_line(void)
{
	static const char *const names[EFFECT_PART_KINDS] = { "particle system", "sound", "object", "decal", "damage",
		"light", "other", "particles" };
	char text[400];
	int at = 0, kind;

	for (kind = 0; kind < EFFECT_PART_KINDS && at < (int)sizeof(text) - 50; kind++)
		if (effect_part_calls[kind])
			at += snprintf(text + at, sizeof(text) - at, " %s %lu/%.0f", names[kind], effect_part_calls[kind],
				effect_part_took[kind] / TICKS_PER_US / 1000.0);
	memset(effect_part_calls, 0, sizeof(effect_part_calls)), memset(effect_part_took, 0, sizeof(effect_part_took));
	if (at)
		platform_log("tick jobs: effect parts made since the last line, by kind (calls/ms):%s", text);
}

/* steps of making a decal (source/effects/decals.c) and the block caches' whole-list check (source/memory/
lruv_cache.c, every cache: decal vertices, textures, sounds): calls and time, on any thread */
#define DECAL_STEPS 4
static unsigned long decal_step_calls[DECAL_STEPS], decal_step_took[DECAL_STEPS];

void tick_decal_step_note(int step, unsigned long long took)
{
	if (step < 0 || step >= DECAL_STEPS)
		return;
	__sync_fetch_and_add(&decal_step_calls[step], 1);
	__sync_fetch_and_add(&decal_step_took[step], (unsigned long)took);
}

static void decal_steps_line(void)
{
	static const char *const names[DECAL_STEPS] = { "ray", "texture look", "vertices' block", "block caches' list check" };
	char text[300];
	int at = 0, step;

	for (step = 0; step < DECAL_STEPS; step++)
		if (decal_step_calls[step])
			at += snprintf(text + at, sizeof(text) - at, " %s %lu/%.0f", names[step], decal_step_calls[step],
				decal_step_took[step] / TICKS_PER_US / 1000.0);
	memset(decal_step_calls, 0, sizeof(decal_step_calls)), memset(decal_step_took, 0, sizeof(decal_step_took));
	if (at)
		platform_log("tick jobs: decal steps since the last line (calls/ms; the list check is inside the block's time):%s",
			text);
}

static void lock_callers_line(void)
{
	char text[400];
	int at = 0, shown, slot;

	for (shown = 0; shown < 6 && at < (int)sizeof(text) - 40; shown++)
	{
		int best = -1;

		for (slot = 0; slot < LOCK_CALLERS; slot++)
			if (lock_callers[slot].caller && lock_callers[slot].takes &&
				(best < 0 || lock_callers[slot].held > lock_callers[best].held))
				best = slot;
		if (best < 0)
			break;
		at += snprintf(text + at, sizeof(text) - at, " %08lx %lu/%lu/%.0f/%.0f/%.0f", (unsigned long)lock_callers[best].caller,
			lock_callers[best].takes, lock_callers[best].waits, lock_callers[best].held / TICKS_PER_US / 1000.0,
			lock_callers[best].waited / TICKS_PER_US / 1000.0, lock_callers[best].longest / TICKS_PER_US);
		lock_callers[best].takes = 0;
	}
	for (slot = 0; slot < LOCK_CALLERS; slot++)
		lock_callers[slot].caller = NULL, lock_callers[slot].takes = lock_callers[slot].waits = 0,
			lock_callers[slot].held = lock_callers[slot].waited = lock_callers[slot].longest = 0;
	if (at)
		platform_log("tick jobs: shared lock by caller, longest held first (address takes/waited/held ms/waited ms/the longest hold us):%s", text);
		{
			extern unsigned long unit_slice_not_noted[6];

			platform_log("tick jobs: units under the lock for their time slice, by reason: no notes %lu, side out of "
				"range %lu, the drawing's side %lu, no place %lu, notes full %lu", unit_slice_not_noted[0],
				unit_slice_not_noted[2], unit_slice_not_noted[3], unit_slice_not_noted[4], unit_slice_not_noted[5]);
		}
		{
			extern unsigned long prop_links_noted[2][2][2];
			extern void prop_links_fault_line(void);

			/* (a think's job owns its actor's props: a link made or cut in ANOTHER actor's list from a job is a write
			nothing orders against that actor's own think) */
			platform_log("tick jobs: prop links from jobs, own actor's list / another's: thinks add %lu/%lu, cut "
				"%lu/%lu; object jobs add %lu/%lu, cut %lu/%lu", prop_links_noted[0][0][0], prop_links_noted[0][0][1],
				prop_links_noted[0][1][0], prop_links_noted[0][1][1], prop_links_noted[1][0][0],
				prop_links_noted[1][0][1], prop_links_noted[1][1][0], prop_links_noted[1][1][1]);
			if (prop_links_noted[0][0][1] | prop_links_noted[0][1][1] | prop_links_noted[1][0][1] | prop_links_noted[1][1][1])
				prop_links_fault_line();
			memset(prop_links_noted, 0, sizeof(prop_links_noted));
		}
	effect_parts_line();
	decal_steps_line();
}

/* the objects phase's shared lock (below: tick_shared_enter) */
static struct
{
	volatile unsigned long owner;
	int depth;
	unsigned long takes, waits;
} __attribute__((aligned(128))) shared;
static int mode = -1;
static boolean (*saved_update)(long object_index);
static struct
{
	unsigned long long count[TYPES], sum[TYPES], longest[TYPES];
	unsigned long long tick_sum, tick_largest, ticks, jobs, largest;
	long largest_definition;
	int largest_type;
	long last_tick;
	unsigned long long tick_jobs_sum, tick_jobs_largest_sum;
	unsigned long long window_start;
} st;

/* the yardstick (1: the ideal): each tick's sum of root jobs and its
largest job, kept for the window, so the "tick jobs" line can give the distribution of the best time any schedule could
reach on the console's six hardware threads: no less than the largest job, no less than the sum over the threads'
worth of work (three cores of two threads: the bench's measured 6-against-1 speed, HALO_XENON_TICK_MT_WORTH, 3.2
unless set: job_sched's integer blocks 2.77 x 1.15) */
#define YARD_TICKS 512
static struct { unsigned int sum[YARD_TICKS], largest[YARD_TICKS]; int count; } yard;

/* (the actors' thinks as jobs: tick_actors_run, below) */
static struct
{
	int mode;                   /* -1 not read */
	const long *actors, *units;
	void (*think)(long actor_index);
	unsigned short *last_us;    /* by actor absolute index */
	struct sched_block *blocks;
	int deferred;               /* mode 4: thinks listed this tick, to run in the objects pass's graph */
	int place_base;             /* a think's place in the phase's order: this + its number (one graph: after the roots') */
	unsigned long lost, edges;
	unsigned long ticks, thinks;
	/* (sum: added to from several threads, so 32 bits: the console has no 64-bit atomic add; a window's thinks stay
	far below its 86 s) */
	unsigned long sum;
	unsigned long long largest_sum, tick_largest;
} ta = { -1 };
static void tick_sched_line(void);
static void phase_steps_line(void);
static void tick_actors_line(void);
static void yard_note(unsigned long long sum, unsigned long long largest)
{
	if (yard.count < YARD_TICKS && sum)
	{
		yard.sum[yard.count] = (unsigned int)(sum / TICKS_PER_US);
		yard.largest[yard.count++] = (unsigned int)(largest / TICKS_PER_US);
	}
}

static int yard_compare(const void *a, const void *b)
{
	unsigned int x = *(const unsigned int *)a, y = *(const unsigned int *)b;

	return x < y ? -1 : x > y;
}

/* where the objects pass's time goes on the game's thread (the loss against the ideal, split): the list and the
phase's begin, the jobs (wall time from the first handed out to the last done), the lists' apply at the phase's end,
and the riders and late roots after it; and the time jobs spent waiting for the shared lock (all threads' sum) */
static struct { unsigned long long begin, jobs, apply, after; unsigned long lock_wait, ticks; } split;   /* (lock_wait: 32 bits, added to from several threads) */

static void split_line(void)
{
	if (!split.ticks)
		return;
	platform_log("tick jobs: the objects pass on the game's thread, us a tick: list and begin %.0f, jobs (wall) %.0f, "
		"apply %.0f, riders and late roots %.0f; waiting for the shared lock (every thread) %.0f",
		split.begin / TICKS_PER_US / split.ticks, split.jobs / TICKS_PER_US / split.ticks,
		split.apply / TICKS_PER_US / split.ticks, split.after / TICKS_PER_US / split.ticks,
		split.lock_wait / TICKS_PER_US / split.ticks);
	memset(&split, 0, sizeof(split));
}

static void yard_line(void)
{
	split_line();
	static unsigned int ideal[YARD_TICKS];
	const double worth = 3.2;
	int i, n = yard.count;

	if (n < 8)
		return;
	for (i = 0; i < n; i++)
	{
		unsigned int spread = (unsigned int)(yard.sum[i] / worth);

		ideal[i] = spread > yard.largest[i] ? spread : yard.largest[i];
	}
	qsort(yard.sum, n, sizeof(unsigned int), yard_compare);
	qsort(yard.largest, n, sizeof(unsigned int), yard_compare);
	qsort(ideal, n, sizeof(unsigned int), yard_compare);
	platform_log("tick jobs: yardstick over %d ticks, us median/95th/worst: all root jobs %u/%u/%u; the largest job "
		"%u/%u/%u; the ideal on six hardware threads (worth %.2f) %u/%u/%u", n, yard.sum[n / 2], yard.sum[n * 95 / 100],
		yard.sum[n - 1], yard.largest[n / 2], yard.largest[n * 95 / 100], yard.largest[n - 1], worth, ideal[n / 2],
		ideal[n * 95 / 100], ideal[n - 1]);
	yard.count = 0;
}

int tick_objects_mode(void)
{
	if (mode < 0)
	{
		const char *text = getenv("HALO_XENON_TICK_MT");

		mode = text ? atoi(text) : 0;
		if (mode)
			platform_log("tick: HALO_XENON_TICK_MT=%d: the objects phase's roots timed as jobs%s", mode,
				mode == 2 ? ", from a list" : " on the game's thread");
	}
	return mode;
}

/* which type the largest root of a tick is, and how long those are: what to split first (its own short line: the
"tick jobs" line's by-type part is cut by the log's line length) */
static struct { unsigned long ticks; unsigned long long sum; } largest_by_type[TYPES];
static int tick_largest_type;

static void largest_line(void)
{
	char text[300];
	int at = 0, type;

	for (type = 0; type < TYPES && at < (int)sizeof(text) - 50; type++)
		if (largest_by_type[type].ticks)
			at += snprintf(text + at, sizeof(text) - at, " %s %lu ticks %.0f us", type_names[type],
				largest_by_type[type].ticks, largest_by_type[type].sum / TICKS_PER_US / largest_by_type[type].ticks);
	if (at)
		platform_log("tick jobs: the largest root of a tick, by type (ticks it was the largest, its mean):%s", text);
	memset(largest_by_type, 0, sizeof(largest_by_type));
	{
		/* (and every type's jobs a tick, mean and longest: the long line's by-type part, whole) */
		at = 0;
		for (type = 0; type < TYPES && at < (int)sizeof(text) - 50; type++)
			if (st.count[type])
				at += snprintf(text + at, sizeof(text) - at, " %s %llu %.0f/%.0f", type_names[type], st.count[type],
					st.sum[type] / TICKS_PER_US / st.count[type], st.longest[type] / TICKS_PER_US);
		if (at)
			platform_log("tick jobs: roots by type (jobs in the window, mean/longest us):%s", text);
	}
}

static boolean timed_update(long object_index)
{
	struct object_header_datum *header = object_header_get(object_index);
	int type = header && header->type < TYPES - 1 ? header->type : TYPES - 1;
	long definition = header && header->datum ? header->datum->definition_index : NONE;
	long tick = game_time_get();
	unsigned long long start = tick_now(), took;
	boolean result = saved_update(object_index);

	took = tick_clock_between(start, tick_now());
	if (tick != st.last_tick)
	{
		st.last_tick = tick;
		st.ticks++;
		st.tick_jobs_sum += st.tick_sum;
		st.tick_jobs_largest_sum += st.tick_largest;
		yard_note(st.tick_sum, st.tick_largest);
		if (st.tick_largest)
			largest_by_type[tick_largest_type].ticks++, largest_by_type[tick_largest_type].sum += st.tick_largest;
		st.tick_sum = 0;
		st.tick_largest = 0;
	}
	st.tick_sum += took;
	if (took > st.tick_largest)
		st.tick_largest = took, tick_largest_type = type;
	st.count[type]++;
	st.sum[type] += took;
	if (took > st.longest[type])
		st.longest[type] = took;
	st.jobs++;
	if (took > st.largest)
	{
		st.largest = took;
		st.largest_type = type;
		st.largest_definition = definition;
	}
	return result;
}

boolean (*tick_objects_job(boolean (*update)(long object_index)))(long object_index)
{
	if (!tick_objects_mode())
		return update;
	saved_update = update;
	return timed_update;
}

static void sides_look(void);

void tick_jobs_lines(void)
{
	sides_look();
	char text[900];
	int at = 0, type;
	unsigned long long now;

	if (mode <= 0 && ta.mode <= 0)
		return;
	now = tick_now();
	if (!st.window_start)
		st.window_start = now;
	if (tick_clock_between(st.window_start, now) / TICKS_PER_US < 10.0e6 || (!st.ticks && !ta.ticks))
		return;
	if (mode <= 0 || !st.ticks)
	{
		/* (only the actors' thinks are jobs) */
		tick_actors_line();
		st.window_start = now;
		return;
	}
	for (type = 0; type < TYPES && at < (int)sizeof(text) - 80; type++)
		if (st.count[type])
			at += snprintf(text + at, sizeof(text) - at, "; %s %llu %.1f/%.0f", type_names[type], st.count[type],
				st.sum[type] / TICKS_PER_US / st.count[type], st.longest[type] / TICKS_PER_US);
	platform_log("tick jobs: %llu ticks, %.1f roots a tick, %.2f ms of roots a tick, the largest of a tick %.0f us on "
		"average, the longest %.0f us (%s, definition %08lx); by type: jobs, mean/longest us%s",
		st.ticks, (double)st.jobs / st.ticks, st.tick_jobs_sum / TICKS_PER_US / 1000.0 / st.ticks,
		st.tick_jobs_largest_sum / TICKS_PER_US / st.ticks, st.largest / TICKS_PER_US, type_names[st.largest_type],
		(unsigned long)st.largest_definition, text);
	largest_line();
	yard_line();
	phase_steps_line();
	tick_sched_line();
	tick_actors_line();
	if (mode == 2)
	{
		extern void object_nodes_phase_counts(unsigned long *peak_bytes, unsigned long *full);
		unsigned long peak, full;

		object_nodes_phase_counts(&peak, &full);
		platform_log("tick jobs: node matrices pending: the largest a phase %lu KB, block full %lu times; shared lock "
			"taken %lu, waited %lu", peak / 1024, full, shared.takes, shared.waits);
		shared.takes = shared.waits = 0;
		lock_callers_line();
		{
			extern void ai_notice_queue_line(void);
			extern void ai_after_thinks_line(void);

			ai_notice_queue_line();
			ai_after_thinks_line();
			ai_claims_line();
			ai_speech_queue_line();
			hits_after_line();
			tick_beside_line();
			tick_was_line();
			ai_examined_line();
			if (hung_passed_by)
				platform_log("tick jobs: infection forms a vehicle met in the step in which they had latched on to somebody: %lu",
					hung_passed_by);
		}
		{
			extern void relink_queue_counts(unsigned long *applied, unsigned long *skipped, unsigned long *full);
			unsigned long applied, skipped, relink_full;

			extern void object_slots_counts(unsigned long shared[2], unsigned long overflow[2]);
			extern void damage_queue_counts(unsigned long *applied, unsigned long *full);
			extern void garbage_queue_counts(unsigned long *applied, unsigned long *full);
			unsigned long slots_shared[2], slots_overflow[2], damage_applied, damage_full, garbage_applied, garbage_full;

			relink_queue_counts(&applied, &skipped, &relink_full);
			object_slots_counts(slots_shared, slots_overflow);
			damage_queue_counts(&damage_applied, &damage_full);
			platform_log("tick jobs: re-links queued and applied %lu, skipped %lu, done at once (queue full) %lu; new "
				"objects in their job's slots %lu, past the share %lu; damage dealt after the phase %lu, at once (queue "
				"full) %lu; new props in their think's slots %lu, past the share %lu", applied, skipped, relink_full, slots_shared[0],
				slots_overflow[0], damage_applied, damage_full, slots_shared[1], slots_overflow[1]);
			garbage_queue_counts(&garbage_applied, &garbage_full);
			platform_log("tick jobs: put on the garbage list or off it after the phase %lu, at once (queue full) %lu", garbage_applied,
				garbage_full);
		}
	}
	{
		unsigned long long keep = now;

		memset(&st, 0, sizeof(st));
		st.window_start = keep;
		st.last_tick = -1;
	}
}

/* ---------- mode 2: the roots as a list */

/* (every object's number has its place in the lists. 4,096 until 2026-12-22: a job's sixth new object may lie past that, object_slots.c, and
for it nothing of what the lists keep would have held) */
#define TICK_ROOTS MAXIMUM_OBJECTS_PER_MAP
#define TICK_KIND_OBJECTS 3   /* (the scheduler's kind: job_sched.h) */
/* (on the heap, made at the first pass on the game's thread: the console's program has little room) */
static long *tick_roots;
static boolean tick_dont_update;
static boolean (*tick_update)(long object_index);
static int unsafe = -1, refused_said;
static volatile int parallel_phase;
static unsigned long phase_seed;
static void job_seeds_for(long root_index);
static unsigned long seed_mix(unsigned long x);
unsigned long *get_global_random_seed_address(void);

/* the side the objects phase's jobs run on (halo_side): while the phase runs, a job thread's is 1 + its slot */
static volatile int phase_running;
/* the bounds cache read-only during the phase (object_bounds_cache.c; off: HALO_XENON_TICK_MT_BOUNDS=0) */
static int bounds_read_only = 1;
void object_bounds_cache_phase(int begin);
void object_nodes_phase(int begin);
void relink_queue_phase(int begin);
void unit_time_slice_phase(int begin);
void object_slots_phase(int begin, long place_count, long think_count);
void damage_queue_phase(int begin);
void garbage_queue_phase(int begin);
void ai_notice_queue_phase(int begin);
void ai_after_thinks_phase(int begin);

/* (draw-reads, item S) nonzero while the frame's drawing blocks may run on the scheduler's loops
(tick_draw_blocks_phase): they take their slot's side by the same rule as the tick's blocks (halo_side_rule.h) */
static volatile int draw_blocks_running;

int halo_draw_side(void);

int halo_side(void)
{
	int slot = -1;

	if (phase_running || draw_blocks_running)
		slot = job_sched_current_slot();
	return halo_side_rule(phase_running, draw_blocks_running, slot, halo_draw_side());
}

/* nonzero while any thread may be on a side other than 0: a jobs phase runs, or the drawing's side is on (looked at
each tick). 1: only the scheduler's blocks can be, each on its slot's side; 2: also something else, so the whole rule is
asked (2 until the first look). The console answers from it in place (halo_linux_source_fixups.h, halo_side_of) */
int halo_sides_any = 2;
int halo_side_kinds = 7;
static int sides_draw = 1;

static void sides_any_set(void)
{
	if (!phase_running && !draw_blocks_running)
		halo_sides_any = sides_draw ? 2 : 0;
	else
		halo_sides_any = sides_draw ? 2 : 1;
}

/* (each tick, on the game's thread: whether the drawing's side is on) */
static void sides_look(void)
{
	int halo_draw_side_on(void);

	sides_draw = halo_draw_side_on() ? 1 : 0;
	sides_any_set();
}

/* (draw-reads, item S) around the part of a frame in which drawing blocks may run on the scheduler's loops, on the
game's thread: per-side state is then looked up by side (halo_sides_any), as during the tick's objects phase */
void tick_draw_blocks_phase(int begin)
{
	draw_blocks_running = begin != 0;
	sides_any_set();
}

int halo_side_of_slow(int kind)
{
	int side = halo_side();

	return side < 2 || (halo_side_kinds & kind) ? side : 0;
}

/* the phase of the tick's new objects (tick_objects_update_new): an object has its first update wherever it is made, in a
cluster nobody sees too */
static boolean phase_of_new;

/* the original loop's test for a root, asked again when its turn comes */
static boolean root_still_due(long object_index)
{
	struct object_header_datum *header = object_header_try_and_get(object_index);

	return header &&
		(phase_of_new || TEST_FLAG(header->flags, _object_header_active_bit)) &&
		!TEST_FLAG(header->flags, _object_header_being_created_bit) &&
		header->datum->object.parent_object_index == NONE &&
		(!tick_dont_update || (TEST_FLAG(_object_mask_unit, header->type) && unit_get(object_index)->unit.player_index != NONE));
}

/* the absolute index of the root whose job made an object active during the phase (-1 none), by the object's absolute
index; and the root each thread is running (its side's) */
static short *activated_by;   /* (on the heap with tick_roots) */
/* which pass's list an object last stood in, by absolute index (a root, a rider, what a unit carries) */
static unsigned char *listed_in;
static unsigned char listed_pass;
/* by absolute index: 1 + the place of the job that let the object go, or hung it on another, in this phase (0 none):
tick_object_rehung */
static short *rehung_by;

/* the lists a pass works with, made once on the game's thread */
static boolean tick_lists_made(void)
{
	if (tick_roots)
		return TRUE;
	tick_roots = calloc(TICK_ROOTS, sizeof(*tick_roots));
	activated_by = calloc(TICK_ROOTS, sizeof(*activated_by));
	listed_in = calloc(TICK_ROOTS, sizeof(*listed_in));
	rehung_by = calloc(TICK_ROOTS, sizeof(*rehung_by));
	if (tick_roots && activated_by && listed_in && rehung_by)
		return TRUE;
	/* (calloc's memory: the brackets keep out the game's own free) */
	(free)(tick_roots);
	(free)(activated_by);
	(free)(listed_in);
	(free)(rehung_by);
	tick_roots = NULL;
	activated_by = NULL;
	listed_in = NULL;
	rehung_by = NULL;
	return FALSE;
}
static short running_root[HALO_SIDES];
/* the place in the phase's list of the root each side runs (-1 none): the re-link queue's order */
static short running_place[HALO_SIDES];

/* whether the phase's jobs run with their own random sequences and the shared lock (on several threads, or the order
test): what the jobs all share is then decided after the phase (units.c's time slice) */
int tick_job_semantics(void)
{
	return parallel_phase;
}

/* the actor whose think each side runs (-1 none), and the prop links jobs make and cut: [0 a think, 1 an object's
job][0 add, 1 cut][0 in the job's own actor's list, 1 in another's] (a count only: props.c calls it) */
static long running_actor[HALO_SIDES];
unsigned long prop_links_noted[2][2][2];
/* who made or cut the last link in another's list: the return addresses above props.c (read against the build's map) */
static void *prop_links_by[10];

/* (a function's callers, by the stack's own chain: every job is deeper than this) */
static __attribute__((noinline)) void prop_links_by_note(void)
{
	prop_links_by[0] = __builtin_return_address(1);
	prop_links_by[1] = __builtin_return_address(2);
	prop_links_by[2] = __builtin_return_address(3);
	prop_links_by[3] = __builtin_return_address(4);
	prop_links_by[4] = __builtin_return_address(5);
	prop_links_by[5] = __builtin_return_address(6);
	prop_links_by[6] = __builtin_return_address(7);
	prop_links_by[7] = __builtin_return_address(8);
	prop_links_by[8] = __builtin_return_address(9);
	prop_links_by[9] = __builtin_return_address(10);
}

/* (the word FAULT is what the test runs stop at: halo_dd20 printed 74 such links and crashed ten seconds later) */
void prop_links_fault_line(void)
{
	char text[160];
	int at = 0, level;

	for (level = 0; level < 10 && at < (int)sizeof(text) - 20; level++)
		at += snprintf(text + at, sizeof(text) - at, " %lx", (unsigned long)prop_links_by[level]);
	platform_log("tick jobs: FAULT: jobs changed the list of props of an actor that is not theirs; the last by%s", text);
}

void tick_prop_link_note(long actor_index, int cut)
{
	int side;

	if (!phase_running)
		return;
	side = halo_side();
	if (side < 0 || side >= HALO_SIDES || running_place[side] < 0)
		return;
	if (running_actor[side] != -1)
		__sync_fetch_and_add(&prop_links_noted[0][cut != 0][running_actor[side] != actor_index], 1);
	else
		__sync_fetch_and_add(&prop_links_noted[1][cut != 0][1], 1);
	if (running_actor[side] != actor_index)
		prop_links_by_note();
}

/* the actor whose think the caller is in; NONE: it is in none */
long tick_job_actor(void)
{
	const int side = phase_running ? halo_side() : -1;

	return side >= 0 && side < HALO_SIDES && running_place[side] >= 0 ? running_actor[side] : NONE;
}

int tick_job_place(void)
{
	int side;

	if (!phase_running)
		return -1;
	side = halo_side();
	return side >= 0 && side < HALO_SIDES ? running_place[side] : -1;
}

/* which of the phase's thinks the caller is in, from 0 on; -1: in none of them */
int tick_job_think(void)
{
	return tick_job_actor() == NONE ? -1 : tick_job_place() - ta.place_base;
}

void tick_object_activated(long object_index)
{
	short by, was, index = (short)DATUM_INDEX_TO_ABSOLUTE_INDEX(object_index);

	if (!phase_running || index < 0 || index >= TICK_ROOTS)
		return;
	by = running_root[halo_side() < HALO_SIDES ? halo_side() : 0];
	/* (the lowest root wins: the one whose job ran first in the original order) */
	do
	{
		was = activated_by[index];
		if (was >= 0 && was <= by)
			return;
	} while (!__sync_bool_compare_and_swap(&activated_by[index], was, by));
}

short tick_job_root(void)
{
	int side = halo_side();

	return phase_running && side >= 0 && side < HALO_SIDES ? running_root[side] : -1;
}

/* (HALO_XENON_TICK_MT_REHUNG=0, for a test: the fault said below, back again) */
int tick_rehung_planted(void)
{
	static int planted = -1;

	if (planted < 0)
		planted = getenv("HALO_XENON_TICK_MT_REHUNG") && getenv("HALO_XENON_TICK_MT_REHUNG")[0] == '0';
	return planted;
}

/* the calling thread's job lets the object go, or hangs it on another (objects.c, before it is done). It is that job's from
here to the phase's end, whatever it hangs on by then: nobody else has a turn for it in this phase, and the job goes on working
on it. By its parents alone it was nobody's: whoever got out of a vehicle was asked where he is, was told his place as the phase
began, which had been measured inside the vehicle, found himself outside the level, and was put down at the vehicle's far edge
instead of where he had climbed out (the player in three levels' opening films, 5.3 units off, and everyone who leaves a
dropship; 2026-12-22) */
void tick_object_rehung(long object_index)
{
	const int place = tick_job_place();
	const long absolute = DATUM_INDEX_TO_ABSOLUTE_INDEX(object_index);

	if (place < 0 || !rehung_by || absolute < 0 || absolute >= TICK_ROOTS || tick_rehung_planted())
		return;
	rehung_by[absolute] = (short)(place + 1);
	/* (seen before the new parent is) */
	__atomic_thread_fence(__ATOMIC_RELEASE);
}

/* a vehicle on the move has found this biped among those near it (physics.c), but he hangs on somebody: an infection form that has latched
on in this very phase, and is in the lists of who stands where only until the phase's end. The original never finds it there. Pushed as if
it were loose, its new place in the level would be written where its place on the body belongs: it would be drawn far away and go on
hurting (2026-12-22, from a review of this code; no play has shown it yet: the count in the
log says when it was met). HALO_XENON_TICK_MT_HUNG=0, for a test: that fault back again */
int tick_hangs_on_somebody(long object_index)
{
	static int planted = -1;

	if (object_get(object_index)->object.parent_object_index == NONE)
		return FALSE;
	if (planted < 0)
		planted = getenv("HALO_XENON_TICK_MT_HUNG") && getenv("HALO_XENON_TICK_MT_HUNG")[0] == '0';
	__sync_fetch_and_add(&hung_passed_by, 1ul);
	return !planted;
}

/* another job has let the object go or hung it elsewhere in this phase: its matrices are that job's to work out */
int tick_object_in_others_hands(long object_index)
{
	const int place = tick_job_place();
	const long absolute = DATUM_INDEX_TO_ABSOLUTE_INDEX(object_index);

	return place >= 0 && rehung_by && absolute >= 0 && absolute < TICK_ROOTS && rehung_by[absolute] &&
		rehung_by[absolute] != place + 1;
}

int tick_object_hung_later(long first_object_index, long second_object_index)
{
	const long first = DATUM_INDEX_TO_ABSOLUTE_INDEX(first_object_index), second = DATUM_INDEX_TO_ABSOLUTE_INDEX(second_object_index);

	return tick_job_place() >= 0 && rehung_by && first >= 0 && first < TICK_ROOTS && second >= 0 && second < TICK_ROOTS &&
		rehung_by[second] && rehung_by[first] > rehung_by[second];
}

/* whether the calling thread's job owns the object: the phase runs and the object's root is the root the job runs, or another
the same job has the turn of; or the job has hung it elsewhere itself (object_nodes_phase.c) */
int tick_job_owns(long object_index)
{
	int side, depth;
	short root;

	if (!phase_running)
		return 0;
	side = halo_side();
	if (side >= HALO_SIDES || side == 1)
		return 0;
	root = running_root[side];
	for (depth = 0; depth < 16 && object_index != NONE; depth++)
	{
		struct object_header_datum *header = object_header_try_and_get(object_index);
		const long absolute = DATUM_INDEX_TO_ABSOLUTE_INDEX(object_index);
		long parent;

		if (!header)
			return 0;
		/* (the parent first: whoever sees the new one must see the mark that was set before it, tick_object_rehung) */
		parent = header->datum->object.parent_object_index;
		if (parent != NONE)
			__atomic_thread_fence(__ATOMIC_ACQUIRE);
		if (rehung_by && absolute >= 0 && absolute < TICK_ROOTS && rehung_by[absolute])
			return rehung_by[absolute] == running_place[side] + 1;
		if (parent == NONE)
			/* (or has its turn in the same job: soldiers who stand in one place, tick_beside.c) */
			return DATUM_INDEX_TO_ABSOLUTE_INDEX(object_index) == root ||
				tick_beside_together(root, (short)DATUM_INDEX_TO_ABSOLUTE_INDEX(object_index));
		object_index = parent;
	}
	return 0;
}

/* (object_links.c: an item's own update beside its carrier's is what put its links wrong) */
static void note_item_turn(int what, long object_index)
{
	if (object_links_mode && TEST_FLAG(_object_mask_item, object_header_get(object_index)->type))
		object_links_note(what, object_index, object_get(object_index)->object.parent_object_index);
}

/* one object's update in the job at a place of the list; root: the absolute index of the root the job works on */
static void run_update(long object_index, short root, int place)
{
	int side;

	/* (after the side is set: the activation note reads this side's) */
	side = halo_side() < HALO_SIDES ? halo_side() : 0;
	running_root[side] = root;
	running_place[side] = (short)place;
	if (parallel_phase)
		job_seeds_for(DATUM_INDEX_TO_ABSOLUTE_INDEX(object_index));
	note_item_turn(_object_link_turn, object_index);
	tick_update(object_index);
	note_item_turn(_object_link_turn_over, object_index);
	running_root[side] = -1;
	running_place[side] = -1;
}

/* the turn of one a unit carries, in its carrier's job (tick_carried.c) */
static void run_carried(short absolute_index, int place)
{
	struct object_header_datum *header = (struct object_header_datum *)object_header_data->data + absolute_index;
	long object_index = DATUM_INDEX_NEW(absolute_index, header->identifier);

	if (phase_of_new && header->datum->object.parent_object_index != NONE)
	{
		/* (its first update it has in its carrier's hand too, when the carrier's own put it there: objects_update's loop) */
		SET_FLAG(header->flags, _object_header_do_not_update_bit, FALSE);
		run_update(object_index, tick_root_of(object_index), place);
	}
	else if (root_still_due(object_index))
		run_update(object_index, absolute_index, place);
}

/* the turn of the root at a place of the list, and of what it carries */
static void run_root_at(int place)
{
	const short root = (short)DATUM_INDEX_TO_ABSOLUTE_INDEX(tick_roots[place]);
	short carried;

	/* (by index, as the original loop would come to them) */
	for (carried = tick_carried_first(place); carried >= 0 && carried < root; carried = tick_carried_next(carried))
		run_carried(carried, place);
	if (root_still_due(tick_roots[place]))
		run_update(tick_roots[place], root, place);
	for (; carried >= 0; carried = tick_carried_next(carried))
		run_carried(carried, place);
}

static void run_roots(void *data, int first, int count)
{
	int i, place;

	(void)data;
	for (i = first; i < first + count; i++)
		/* (one who stands in another's place has his turn after him, in that one's job: tick_beside.c) */
		if (tick_beside_first(i) == i)
			for (place = i; place >= 0; place = tick_beside_next(place))
				run_root_at(place);
}

/* ---------- the roots as blocks of the frame's scheduler (HALO_XENON_TICK_SCHED=1 with mode 2 and
HALO_XENON_TICK_MT_UNSAFE=1; job_sched.c).
Blocks: consecutive roots merged until a block is about `target` long; a root longer than that alone. Each root's
expected time is what it took the last time it ran (kept by the object's absolute index): a frame is like the one
before it. The target is not a fixed number: with S threads, blocks of length b end a tick of total work W about
W/S + b after its start (the last block's wait) and cost W/b x o of hand-out spread over S threads, so the time is
least at b = sqrt(W x o / S), from this tick's expected W and the scheduler's measured hand-out cost o a block.
Blocks are independent (the objects phase's roots), taken longest first. */
#define SCHED_ROOT_BLOCKS 1024
#define ACTOR_SLOTS_FOR_GRAPH 1024   /* (ACTOR_SLOTS, below) */
static struct
{
	int on;                      /* -1 not read */
	unsigned short *root_us;     /* by absolute index: the root's last time, us (65535: longer) */
	short *place_of;             /* by absolute index: the root's place in this tick's list (one graph with the thinks) */
	unsigned int *cost_ns;       /* this tick's list, expected */
	struct sched_range *ranges;
	struct sched_block *blocks;
	unsigned long ticks, blocks_made, target_sum_us;
} ts = { -1 };

static int tick_sched_on(void)
{
	if (ts.on < 0)
	{
		const char *text = getenv("HALO_XENON_TICK_SCHED");

		ts.on = text && text[0] == '1';
		if (ts.on)
		{
			job_sched_on_hang(tick_shared_owner_line);
			ts.root_us = calloc(TICK_ROOTS, sizeof(*ts.root_us));
			ts.cost_ns = calloc(TICK_ROOTS, sizeof(*ts.cost_ns));
			ts.ranges = calloc(SCHED_ROOT_BLOCKS, sizeof(*ts.ranges));
			ts.blocks = calloc(SCHED_ROOT_BLOCKS + ACTOR_SLOTS_FOR_GRAPH, sizeof(*ts.blocks));
			ts.place_of = calloc(TICK_ROOTS, sizeof(*ts.place_of));
			if (!ts.root_us || !ts.cost_ns || !ts.ranges || !ts.blocks || !ts.place_of || job_sched_start(SCHED_SLOTS) < 2)
			{
				platform_log("tick: HALO_XENON_TICK_SCHED=1: no room or no scheduler loops: the roots run in order on the game's thread");
				ts.on = 0;
			}
			else
				platform_log("tick: HALO_XENON_TICK_SCHED=1: the objects phase's roots as blocks of the frame's scheduler "
					"(%d loops), cut from each root's last time", job_sched_made());
		}
	}
	return ts.on;
}

static void sched_roots_block(struct sched_block *block, struct sched_thread *self)
{
	int i;

	(void)self;
	for (i = block->first; i < block->first + block->count; i++)
	{
		unsigned long long began = tick_now(), us;
		long absolute = DATUM_INDEX_TO_ABSOLUTE_INDEX(tick_roots[i]);

		run_roots(NULL, i, 1);
		us = (unsigned long long)((tick_clock_between(began, tick_now())) / TICKS_PER_US);
		if (absolute >= 0 && absolute < TICK_ROOTS)
			ts.root_us[absolute] = (unsigned short)(us > 65535 ? 65535 : us);
	}
}

static unsigned int integer_root(unsigned long long x)
{
	unsigned long long r = 0, bit = 1ull << 62;

	while (bit > x)
		bit >>= 2;
	for (; bit; bit >>= 2)
		if (x >= r + bit)
			x -= r + bit, r = (r >> 1) + bit;
		else
			r >>= 1;
	return (unsigned int)r;
}

static void think_block(struct sched_block *block, struct sched_thread *self);
#define ACTOR_SLOTS 1024

static void run_roots_as_sched_blocks(int root_count)
{
	struct sched_graph graph;
	unsigned long long work_ns = 0;
	unsigned int overhead_ns = job_sched_overhead_ns(), target_ns;
	int i, made, threads = job_sched_made();
	int thinks = ta.mode == 4 ? ta.deferred : 0;

	for (i = 0; i < root_count; i++)
	{
		long absolute = DATUM_INDEX_TO_ABSOLUTE_INDEX(tick_roots[i]);
		unsigned int us = absolute >= 0 && absolute < TICK_ROOTS ? ts.root_us[absolute] : 0;

		/* (a root never run yet: a microsecond, so it joins its neighbours' block) */
		ts.cost_ns[i] = (us ? us : 1) * 1000u;
		work_ns += ts.cost_ns[i];
		if (thinks && absolute >= 0 && absolute < TICK_ROOTS)
			ts.place_of[absolute] = (short)i;
	}
	for (i = 0; i < thinks; i++)
	{
		long absolute = DATUM_INDEX_TO_ABSOLUTE_INDEX(ta.actors[i]);

		work_ns += (absolute >= 0 && absolute < ACTOR_SLOTS && ta.last_us[absolute] ? ta.last_us[absolute] : 1) * 1000u;
	}
	if (!overhead_ns)
		overhead_ns = 1;
	target_ns = integer_root(work_ns * overhead_ns / (unsigned long long)(threads > 0 ? threads : 1));
	if (!target_ns)
		target_ns = 1;
	made = job_sched_cut(ts.cost_ns, root_count, target_ns, ts.ranges, SCHED_ROOT_BLOCKS);
	/* (one graph for the tick's thinks and roots, HALO_XENON_TICK_AI=4: the thinks' blocks first, then the roots'; a
	think comes before the block that holds its own unit's root and before nothing else, so a think waits for no one and
	a root only for its own actor) */
	memset(ts.blocks, 0, sizeof(*ts.blocks) * (size_t)(thinks + made));
	for (i = 0; i < made; i++)
	{
		struct sched_block *block = &ts.blocks[thinks + i];

		block->proc = sched_roots_block;
		block->first = ts.ranges[i].first;
		block->count = ts.ranges[i].count;
		block->kind = TICK_KIND_OBJECTS;
		block->cost_ns = ts.ranges[i].cost_ns;
	}
	for (i = 0; i < thinks; i++)
	{
		struct sched_block *block = &ts.blocks[i];
		long absolute = DATUM_INDEX_TO_ABSOLUTE_INDEX(ta.actors[i]);
		short root = tick_root_of(ta.units[i]);

		block->proc = think_block;
		block->first = i;
		block->count = 1;
		block->kind = TICK_KIND_OBJECTS + 1;
		block->cost_ns = (absolute >= 0 && absolute < ACTOR_SLOTS && ta.last_us[absolute] ? ta.last_us[absolute] : 1) * 1000u;
		if (root >= 0 && root < TICK_ROOTS)
		{
			int place = ts.place_of[root], low = 0, high = made - 1;

			/* (the unit's root is in this tick's list at that place: a rider's or an inactive unit's is not) */
			if (place >= 0 && place < root_count && DATUM_INDEX_TO_ABSOLUTE_INDEX(tick_roots[place]) == root)
			{
				/* (in whose job it has its turn) */
				place = tick_beside_first(place);
				while (low < high)
				{
					int middle = (low + high + 1) / 2;

					if (ts.ranges[middle].first <= place)
						low = middle;
					else
						high = middle - 1;
				}
				block->successors[0] = thinks + low;
				block->successor_count = 1;
				ts.blocks[thinks + low].predecessors++;
				ta.edges++;
			}
		}
	}
	graph.blocks = ts.blocks;
	graph.count = thinks + made;
	job_sched_priorities(&graph);
	ts.ticks++;
	ts.blocks_made += (unsigned long)made;
	ts.target_sum_us += target_ns / 1000u;
	job_sched_run(&graph, 0);
	if (thinks)
	{
		ta.deferred = 0;
		ta.largest_sum += ta.tick_largest;
	}
}

static void tick_sched_line(void)
{
	if (ts.on > 0 && ts.ticks)
	{
		platform_log("tick jobs: scheduler blocks: %.1f a tick, target %.0f us on average (from the tick's work, the "
			"hand-out cost %u ns a block and %d loops)", (double)ts.blocks_made / ts.ticks,
			(double)ts.target_sum_us / ts.ticks, job_sched_overhead_ns(), job_sched_made());
		ts.ticks = ts.blocks_made = ts.target_sum_us = 0;
		job_sched_lines();
	}
}

/* a phase of jobs begins and ends: what the jobs change that others read is held in per-side lists and applied at the
end, in the jobs' order (the objects phase's roots, and the actors' thinks: tick_actors_run) */
/* (each step's time at a phase's begin [0] and end [1], for the "phase steps" line: the serial part of a pass) */
enum { PS_CLEAR, PS_NODES, PS_RELINK, PS_SLICE, PS_SLOTS, PS_DAMAGE, PS_GARBAGE, PS_NOTICE, PS_SPEECH, PS_HITS, PS_BOUNDS, PS_STEPS };
static struct { unsigned long long ticks[2][PS_STEPS]; unsigned long phases; } phase_steps;
#define PHASE_STEP(side, step, call) do { unsigned long long from_ = tick_now(); call; \
	phase_steps.ticks[side][step] += tick_clock_between(from_, tick_now()); if (side) tick_slowest_lap(_slowest_applied + step); } while (0)

static void phase_steps_line(void)
{
	static const char *const names[PS_STEPS] = { "clear", "nodes", "re-link", "time slice", "slots", "damage", "garbage",
		"AI notices", "AI speech", "hits", "bounds" };
	char text[400];
	int at = 0, step;

	if (!phase_steps.phases)
		return;
	for (step = 0; step < PS_STEPS && at < (int)sizeof(text) - 40; step++)
		at += snprintf(text + at, sizeof(text) - at, " %s %.0f/%.0f", names[step],
			phase_steps.ticks[0][step] / TICKS_PER_US / phase_steps.phases,
			phase_steps.ticks[1][step] / TICKS_PER_US / phase_steps.phases);
	platform_log("tick jobs: phase steps, us a phase at its begin/end:%s (%lu phases)", text, phase_steps.phases);
	memset(&phase_steps, 0, sizeof(phase_steps));
}

static void jobs_phase_begin(int place_count, int think_count)
{
	PHASE_STEP(0, PS_CLEAR, (memset(activated_by, 0xff, TICK_ROOTS * sizeof(*activated_by)),
		fast_clear(rehung_by, TICK_ROOTS * sizeof(*rehung_by)),
		memset(running_root, 0xff, sizeof(running_root)), memset(running_place, 0xff, sizeof(running_place)),
		memset(running_actor, 0xff, sizeof(running_actor))));
	PHASE_STEP(0, PS_NODES, object_nodes_phase(1));
	PHASE_STEP(0, PS_RELINK, relink_queue_phase(1));
	PHASE_STEP(0, PS_SLICE, unit_time_slice_phase(1));
	PHASE_STEP(0, PS_SLOTS, object_slots_phase(1, place_count, think_count));
	PHASE_STEP(0, PS_DAMAGE, damage_queue_phase(1));
	PHASE_STEP(0, PS_GARBAGE, garbage_queue_phase(1));
	PHASE_STEP(0, PS_NOTICE, (ai_after_thinks_phase(1), ai_examined_phase(1), ai_notice_queue_phase(1)));
	PHASE_STEP(0, PS_SPEECH, ai_speech_queue_phase(1));
	PHASE_STEP(0, PS_HITS, hits_after_phase(1));
	tick_was_phase(1);
	phase_running = 1;
	sides_any_set();
	if (bounds_read_only)
		PHASE_STEP(0, PS_BOUNDS, object_bounds_cache_phase(1));
	phase_steps.phases++;
}

static void jobs_phase_end(void)
{
	phase_running = 0;
	sides_any_set();
	tick_beside_forget();
	tick_was_phase(0);
	PHASE_STEP(1, PS_RELINK, relink_queue_phase(0));
	PHASE_STEP(1, PS_NODES, object_nodes_phase(0));
	PHASE_STEP(1, PS_SLICE, unit_time_slice_phase(0));
	PHASE_STEP(1, PS_SLOTS, object_slots_phase(0, 0, 0));
	PHASE_STEP(1, PS_DAMAGE, damage_queue_phase(0));
	PHASE_STEP(1, PS_GARBAGE, garbage_queue_phase(0));
	/* (what a think does to others first: what is told to them next finds them as the original loop would have left them) */
	PHASE_STEP(1, PS_NOTICE, (ai_examined_phase(0), ai_after_thinks_phase(0), ai_notice_queue_phase(0)));
	PHASE_STEP(1, PS_SPEECH, ai_speech_queue_phase(0));
	/* (last: a hit's projectile finds everything else where the tick has put it) */
	PHASE_STEP(1, PS_HITS, hits_after_phase(0));
	if (bounds_read_only)
		PHASE_STEP(1, PS_BOUNDS, object_bounds_cache_phase(0));
}

/* ---------- the actors' thinks as jobs (source/ai/actors.c actors_update; HALO_XENON_TICK_AI, off unless set):
  1  the thinks after every actor's first part, in order on the game's thread, nothing else changed (what the new
     order alone does to the game)
  2  as jobs with the jobs' semantics (a side and random sequences a job, shared changes held and applied after), one
     at a time on the game's thread, in the order HALO_XENON_TICK_MT_ORDER says (1 the list's, 2 reversed, 3 shuffled):
     the state after must not depend on it
  3  as blocks of the frame's scheduler, one a think (its expected time its last one's), on every loop
A think's job owns its actor, its props and its unit: the unit's root is the job's root for the per-side state. */

int tick_actors_mode(void)
{
	if (ta.mode < 0)
	{
		const char *text = getenv("HALO_XENON_TICK_AI");

		ta.mode = text ? atoi(text) : 0;
		if (ta.mode)
		{
			ta.last_us = calloc(ACTOR_SLOTS, sizeof(*ta.last_us));
			ta.blocks = calloc(ACTOR_SLOTS, sizeof(*ta.blocks));
			if (!ta.last_us || !ta.blocks || !tick_lists_made() ||
				(ta.mode >= 3 && job_sched_start(SCHED_SLOTS) < 2))
			{
				platform_log("tick: HALO_XENON_TICK_AI=%d: no room or no scheduler loops: the actors as before", ta.mode);
				ta.mode = 0;
			}
			else
			{
				/* (4: one graph with the roots, which needs the objects pass on the scheduler) */
				if (ta.mode == 4 && !(tick_objects_mode() == 2 && tick_sched_on() && getenv("HALO_XENON_TICK_MT_UNSAFE") &&
					getenv("HALO_XENON_TICK_MT_UNSAFE")[0] == '1'))
				{
					platform_log("tick: HALO_XENON_TICK_AI=4 without the roots on the scheduler (HALO_XENON_TICK_MT=2, "
						"HALO_XENON_TICK_MT_UNSAFE=1, HALO_XENON_TICK_SCHED=1): the thinks in a graph of their own, as 3");
					ta.mode = 3;
				}
				platform_log("tick: HALO_XENON_TICK_AI=%d: the actors' thinks %s", ta.mode, ta.mode == 1 ? "after every "
					"actor's first part, in order" : ta.mode == 2 ? "as jobs one at a time (HALO_XENON_TICK_MT_ORDER)" :
					ta.mode == 3 ? "as blocks of the frame's scheduler" : "and the object roots in one graph: a think "
					"before its own unit's root only");
			}
		}
	}
	return ta.mode;
}

short tick_root_of(long object_index)
{
	int depth;

	for (depth = 0; depth < 16 && object_index != NONE; depth++)
	{
		struct object_header_datum *header = object_header_try_and_get(object_index);
		long parent;

		if (!header)
			return -1;
		parent = header->datum->object.parent_object_index;
		if (parent == NONE)
			return (short)DATUM_INDEX_TO_ABSOLUTE_INDEX(object_index);
		object_index = parent;
	}
	return -1;
}

static void think_one(int place)
{
	unsigned long long began = tick_now(), took;
	long absolute = DATUM_INDEX_TO_ABSOLUTE_INDEX(ta.actors[place]);
	int side;

	if (ta.mode >= 2)
	{
		side = halo_side() < HALO_SIDES ? halo_side() : 0;
		running_root[side] = tick_root_of(ta.units[place]);
		/* (in one graph with the roots a think's place comes after every root's: a think and a root never share one,
		so their queued changes are applied in an order that does not depend on the threads: review of 2026-12-17) */
		running_place[side] = (short)(ta.place_base + place);
		job_seeds_for(0x4000 + absolute);
		running_actor[side] = ta.actors[place];
		actor_copy_before_think(ta.actors[place]);
		ta.think(ta.actors[place]);
		running_actor[side] = -1;
		running_root[side] = -1;
		running_place[side] = -1;
	}
	else
		ta.think(ta.actors[place]);
	took = tick_clock_between(began, tick_now());
	if (absolute >= 0 && absolute < ACTOR_SLOTS)
	{
		unsigned long long us = (unsigned long long)(took / TICKS_PER_US);

		ta.last_us[absolute] = (unsigned short)(us > 65535 ? 65535 : us ? us : 1);
	}
	__sync_fetch_and_add(&ta.sum, (unsigned long)took);
	/* (the tick's largest: a lost update between threads only makes the line's figure a little low) */
	if (took > ta.tick_largest)
		ta.tick_largest = took;
}

static void think_block(struct sched_block *block, struct sched_thread *self)
{
	(void)self;
	think_one(block->first);
}

void tick_actors_run(const long *actors, const long *units, int count, void (*think)(long actor_index))
{
	int i;

	ta.actors = actors, ta.units = units, ta.think = think;
	ta.ticks++;
	ta.thinks += (unsigned long)count;
	ta.tick_largest = 0;
	if (count > ACTOR_SLOTS)
		count = ACTOR_SLOTS;
	if (ta.mode == 4)
	{
		/* (run in the objects pass's graph, later this tick: run_roots_as_sched_blocks. Thinks listed and not run
		because no objects pass came are counted, not run late) */
		if (ta.deferred)
			ta.lost += (unsigned long)ta.deferred;
		ta.deferred = count;
		return;
	}
	if (ta.mode == 1 || count <= 0)
	{
		for (i = 0; i < count; i++)
			think_one(i);
		ta.largest_sum += ta.tick_largest;
		return;
	}
	jobs_phase_begin(count, count);
	{
		extern void object_side_marks_prepare(void);

		object_side_marks_prepare();
	}
	actor_copies_begin(actors, count);
	ai_claims_begin();
	phase_seed = *get_global_random_seed_address();
	parallel_phase = 1;
	{
		struct sched_graph graph;

		memset(ta.blocks, 0, sizeof(*ta.blocks) * (size_t)count);
		for (i = 0; i < count; i++)
		{
			long absolute = DATUM_INDEX_TO_ABSOLUTE_INDEX(actors[i]);

			ta.blocks[i].proc = think_block;
			ta.blocks[i].first = i;
			ta.blocks[i].count = 1;
			ta.blocks[i].kind = TICK_KIND_OBJECTS + 1;
			ta.blocks[i].cost_ns = (absolute >= 0 && absolute < ACTOR_SLOTS && ta.last_us[absolute] ?
				ta.last_us[absolute] : 1) * 1000u;
		}
		graph.blocks = ta.blocks;
		graph.count = count;
		job_sched_priorities(&graph);
		job_sched_run(&graph, 0);
	}
	parallel_phase = 0;
	actor_copies_end();
	ai_claims_end();
	*get_global_random_seed_address() = seed_mix(phase_seed + 1);
	jobs_phase_end();
	ta.largest_sum += ta.tick_largest;
}

/* the thinks' steps (source/ai/actors.c actor_update_rest): time and the longest single call by step, a side's own
counts (no sharing between threads), added up for the line */
#define THINK_STEPS 18
static struct { unsigned long sum[THINK_STEPS], longest[THINK_STEPS]; } __attribute__((aligned(128))) think_steps[HALO_SIDES];

unsigned long long tick_clock(void) { return tick_now(); }

void tick_think_step_note(int step, unsigned long long took)
{
	int side = halo_side();

	if (side < 0 || side >= HALO_SIDES || step < 0 || step >= THINK_STEPS)
		return;
	think_steps[side].sum[step] += (unsigned long)took;
	if ((unsigned long)took > think_steps[side].longest[step])
		think_steps[side].longest[step] = (unsigned long)took;
}

/* the decision step's two parts (source/ai/actors.c actor_decision_loop): choosing an action and starting it, by the
action, and the longest single calls with the action's and the actor type's names: a side's own, added up for the line */
#define DECISION_ACTIONS 32
#define DECISION_LONGEST 3
static struct
{
	unsigned long sum[2][DECISION_ACTIONS], calls[2][DECISION_ACTIONS];
	struct tick_decision_parts now, all;   /* the one this side is in; every one since the last line (tick_decision.h) */
	struct decision_call { unsigned long took; int perform; char const *action, *type; struct tick_decision_parts of; }
		longest[DECISION_LONGEST];
} __attribute__((aligned(128))) decisions[HALO_SIDES];
static char const *decision_action_names[DECISION_ACTIONS];
__thread struct tick_decision_parts *tick_decision_now;

unsigned long long tick_decision_begin(void)
{
	int side = halo_side();

	if (side >= 0 && side < HALO_SIDES)
	{
		memset(&decisions[side].now, 0, sizeof(decisions[side].now));
		tick_decision_now = &decisions[side].now;
	}
	return tick_clock();
}

void tick_decision_note(int perform, short action, char const *action_name, char const *type_name, unsigned long long took)
{
	int side = halo_side(), at;

	tick_decision_now = NULL;
	if (side < 0 || side >= HALO_SIDES || action < 0 || action >= DECISION_ACTIONS)
		return;
	perform = perform != 0;
	decisions[side].all.path_ticks += decisions[side].now.path_ticks;
	decisions[side].all.sight_ticks += decisions[side].now.sight_ticks;
	decisions[side].all.paths += decisions[side].now.paths;
	decisions[side].all.sights += decisions[side].now.sights;
	decisions[side].sum[perform][action] += (unsigned long)took;
	decisions[side].calls[perform][action]++;
	decision_action_names[action] = action_name;
	for (at = DECISION_LONGEST - 1; at >= 0 && decisions[side].longest[at].took < (unsigned long)took; at--)
		;
	if (++at < DECISION_LONGEST)
	{
		memmove(&decisions[side].longest[at + 1], &decisions[side].longest[at],
			(DECISION_LONGEST - 1 - at) * sizeof(decisions[side].longest[0]));
		decisions[side].longest[at].took = (unsigned long)took;
		decisions[side].longest[at].perform = perform;
		decisions[side].longest[at].action = action_name;
		decisions[side].longest[at].type = type_name;
		decisions[side].longest[at].of = decisions[side].now;
	}
}

static void decisions_line(unsigned long ticks)
{
	char text[700];
	int at = 0, part, action, side, k;
	struct decision_call top[DECISION_LONGEST];
	struct tick_decision_parts all;

	memset(top, 0, sizeof(top));
	memset(&all, 0, sizeof(all));
	for (side = 0; side < HALO_SIDES; side++)
	{
		all.path_ticks += decisions[side].all.path_ticks, all.sight_ticks += decisions[side].all.sight_ticks;
		all.paths += decisions[side].all.paths, all.sights += decisions[side].all.sights;
	}

	for (part = 0; part < 2; part++)
		for (action = 0; action < DECISION_ACTIONS && at < (int)sizeof(text) - 70; action++)
		{
			unsigned long long sum = 0;
			unsigned long calls = 0;

			for (side = 0; side < HALO_SIDES; side++)
				sum += decisions[side].sum[part][action], calls += decisions[side].calls[part][action];
			/* (under 20 us a tick not said) */
			if (calls && sum / TICKS_PER_US / ticks >= 20.0)
				at += snprintf(text + at, sizeof(text) - at, " %s %s %.0f/%.1f", part ? "start" : "choose",
					decision_action_names[action] ? decision_action_names[action] : "?", sum / TICKS_PER_US / ticks,
					(double)calls / ticks);
		}
	for (side = 0; side < HALO_SIDES; side++)
		for (k = 0; k < DECISION_LONGEST; k++)
		{
			int place;

			for (place = 0; place < DECISION_LONGEST && top[place].took >= decisions[side].longest[k].took; place++)
				;
			if (place < DECISION_LONGEST && decisions[side].longest[k].took)
			{
				memmove(&top[place + 1], &top[place], (DECISION_LONGEST - 1 - place) * sizeof(top[0]));
				top[place] = decisions[side].longest[k];
			}
		}
	memset(decisions, 0, sizeof(decisions));
	if (at)
		platform_log("tick jobs: decisions, us a tick / calls a tick:%s", text);
	if (all.paths || all.sights)
		platform_log("tick jobs: decisions made of, us a tick / a tick: path searches %.0f/%.1f, sight tests %.0f/%.1f",
			all.path_ticks / TICKS_PER_US / ticks, (double)all.paths / ticks, all.sight_ticks / TICKS_PER_US / ticks,
			(double)all.sights / ticks);
	for (k = 0; k < DECISION_LONGEST && top[k].took; k++)
		platform_log("tick jobs: decisions' longest %d: %s %s (%s) %.0f us: %u path searches %.0f us, made straight %.0f, led "
			"round obstacles %.0f, %u sight tests %.0f us",
			k + 1, top[k].perform ? "start" : "choose", top[k].action, top[k].type, top[k].took / TICKS_PER_US,
			top[k].of.paths, top[k].of.path_ticks / TICKS_PER_US, top[k].of.straight_ticks / TICKS_PER_US,
			top[k].of.round_ticks / TICKS_PER_US, top[k].of.sights, top[k].of.sight_ticks / TICKS_PER_US);
}

static void think_steps_line(unsigned long ticks)
{
	static const char *const names[THINK_STEPS] = { "input", "perception", "situation", "emotion", "clear orders",
		"decision", "action", "swarm", "clear output", "action control", "communication", "conversation", "destination",
		"look affects move", "move", "look", "combat", "unit control" };
	char text[700];
	int at = 0, step, side;

	for (step = 0; step < THINK_STEPS && at < (int)sizeof(text) - 60; step++)
	{
		unsigned long long sum = 0;
		unsigned long longest = 0;

		for (side = 0; side < HALO_SIDES; side++)
		{
			sum += think_steps[side].sum[step];
			if (think_steps[side].longest[step] > longest)
				longest = think_steps[side].longest[step];
		}
		if (sum)
			at += snprintf(text + at, sizeof(text) - at, " %s %.0f/%.0f", names[step], sum / TICKS_PER_US / ticks,
				longest / TICKS_PER_US);
	}
	memset(think_steps, 0, sizeof(think_steps));
	if (at)
		platform_log("tick jobs: think steps, us a tick (all thinks) / longest single call:%s", text);
}

static void tick_actors_line(void)
{
	if (ta.mode > 0 && ta.ticks)
	{
		think_steps_line(ta.ticks);
		decisions_line(ta.ticks);
		platform_log("tick jobs: actors' thinks: %.1f a tick, %.2f ms a tick, the largest of a tick %.0f us on average "
			"(HALO_XENON_TICK_AI=%d); in the roots' graph: %.1f a tick come before their unit's root, %lu not run (no "
			"objects pass)", (double)ta.thinks / ta.ticks, ta.sum / TICKS_PER_US / 1000.0 / ta.ticks,
			ta.largest_sum / TICKS_PER_US / ta.ticks, ta.mode, (double)ta.edges / ta.ticks, ta.lost);
		ta.lost = ta.edges = 0;
		ta.ticks = ta.thinks = 0;
		ta.sum = ta.largest_sum = 0;
	}
}

/* the first root_count roots of the list as jobs on several threads: what they all change under one lock, each its own random sequences seeded from the phase's start (variant B). Between jobs_phase_begin and
jobs_phase_end */
static void run_roots_on_threads(int root_count)
{
	extern void object_side_marks_prepare(void);

	object_side_marks_prepare();
	phase_seed = *get_global_random_seed_address();
	parallel_phase = 1;
	run_roots_as_sched_blocks(root_count);
	parallel_phase = 0;
	/* (the global sequence moves on by one number a phase, the same at any thread count) */
	*get_global_random_seed_address() = seed_mix(phase_seed + 1);
}

/* (fewer are done sooner one after another: a phase costs about 0.35 ms, a shotgun pellet's first update 0.3 to 0.5, the most
of it the marks and dust where it lands: c40 and d20, 2026-12-22) */
#define NEW_AT_ONCE 4
#define NEW_EXPECTED_US 300

/* (scenery's first update is next to nothing, 4 us, and a script makes a hundred and more at once) */
static boolean new_worth_a_job(struct object_header_datum const *header)
{
	return TEST_FLAG(header->flags, _object_header_being_created_bit) &&
		header->type != _object_type_scenery && header->type != _object_type_placeholder && header->type != _object_type_sound_scenery &&
		header->datum->object.parent_object_index == NONE;
}

/* a new object's first update comes in the phase: objects_update's loop leaves it */
static void new_object_listed(long absolute_index)
{
	struct object_header_datum *header = (struct object_header_datum *)object_header_data->data + absolute_index;

	SET_FLAG(header->flags, _object_header_do_not_update_bit, FALSE);
	SET_FLAG(header->flags, _object_header_being_created_bit, FALSE);
}

/* the first updates of the objects made in this tick, as jobs of a phase of their own when there are several: a shotgun's
fifteen pellets took 4 to 7 ms one after another, the next encounter's grunts, elites and vehicles that a script brings 3.6
to 5.5 ms (c40 at ticks 15689 and 16242). The objects that stand by themselves; their bit is cleared, and objects_update's
loop does the others as ever (and those these make) */
void tick_objects_update_new(boolean (*update)(long object_index))
{
	struct object_header_datum *object_header = (struct object_header_datum *)object_header_data->data;
	int root_count = 0, i;

	if (!tick_roots || unsafe <= 0 || !tick_sched_on())
		return;
	tick_carried_begin(TICK_ROOTS);
	for (i = 0; i < object_header_data->count && root_count + tick_carried_count() < TICK_ROOTS; ++i, ++object_header)
		if (object_header->identifier && new_worth_a_job(object_header))
		{
			const long object_index = DATUM_INDEX_NEW(i, object_header->identifier);

			/* (a soldier's rifle has its first update in his job: tick_carried.c) */
			if (!tick_carried_note(object_header, object_index))
				tick_roots[root_count++] = object_index;
		}
	if (root_count < NEW_AT_ONCE)
		return;
	root_count = tick_carried_give(tick_roots, root_count);
	tick_beside_find(tick_roots, root_count, TICK_ROOTS);
	for (i = 0; i < root_count; i++)
	{
		const long absolute = DATUM_INDEX_TO_ABSOLUTE_INDEX(tick_roots[i]);
		short carried;

		new_object_listed(absolute);
		for (carried = tick_carried_first(i); carried >= 0; carried = tick_carried_next(carried))
			new_object_listed(carried);
		/* (what the slot's last object took says nothing of this one; no times are kept without the scheduler) */
		if (ts.root_us && absolute >= 0 && absolute < TICK_ROOTS)
			ts.root_us[absolute] = NEW_EXPECTED_US;
	}
	tick_dont_update = FALSE;
	tick_update = update;
	ta.place_base = 0;
	phase_of_new = TRUE;
	jobs_phase_begin(root_count, 0);
	run_roots_on_threads(root_count);
	tick_slowest_lap(_slowest_new);
	jobs_phase_end();
	phase_of_new = FALSE;
}

void tick_objects_update_passes(boolean dont_update_object, boolean (*deferred)(long object_index),
	boolean (*update)(long object_index))
{
	static long riders[64];
	struct object_header_datum *object_header = (struct object_header_datum *)object_header_data->data;
	long rider_count = 0, rider_index;
	int root_count = 0;
	short i;
	boolean riding = vehicle_riding_enabled();
	unsigned long long split_at = tick_now(), split_now;

	if (unsafe < 0)
		unsafe = getenv("HALO_XENON_TICK_MT_UNSAFE") && getenv("HALO_XENON_TICK_MT_UNSAFE")[0] == '1';
	if (!tick_lists_made())
	{
		/* (no room: the original loop, in order) */
		for (i = 0; i < object_header_data->count; ++i, ++object_header)
			if (object_header->identifier && TEST_FLAG(object_header->flags, _object_header_active_bit) &&
				!TEST_FLAG(object_header->flags, _object_header_being_created_bit))
			{
				update(DATUM_INDEX_NEW(i, object_header->identifier));
			}
		return;
	}
	tick_carried_begin(TICK_ROOTS);
	if (!++listed_pass)
	{
		memset(listed_in, 0, TICK_ROOTS * sizeof(*listed_in));
		listed_pass = 1;
	}
	for (i = 0; i < object_header_data->count; ++i, ++object_header)
	{
		long object_index;

		/* (all of them: jobs_phase_begin copies every object's place right after this) */
		objects_ask_ahead(object_header, (struct object_header_datum *)object_header_data->data + object_header_data->count);
		if (!object_header->identifier || !TEST_FLAG(object_header->flags, _object_header_active_bit) ||
			TEST_FLAG(object_header->flags, _object_header_being_created_bit))
			continue;
		object_index = DATUM_INDEX_NEW(i, object_header->identifier);
		if (i < TICK_ROOTS)
			listed_in[i] = listed_pass;
		if (riding && rider_count < (long)(sizeof(riders) / sizeof(riders[0])) && deferred(object_index))
			riders[rider_count++] = object_index;
		else if (root_count + tick_carried_count() >= TICK_ROOTS)
			update(object_index);
		else if (!tick_carried_note(object_header, object_index))
			tick_roots[root_count++] = object_index;
	}
	root_count = tick_carried_give(tick_roots, root_count);
	tick_beside_find(tick_roots, root_count, TICK_ROOTS);
	tick_dont_update = dont_update_object;
	tick_update = update;
	bounds_read_only = !(getenv("HALO_XENON_TICK_MT_BOUNDS") && getenv("HALO_XENON_TICK_MT_BOUNDS")[0] == '0');
	ta.place_base = ta.mode == 4 ? root_count : 0;
	jobs_phase_begin(root_count + (ta.mode == 4 ? ta.deferred : 0), ta.mode == 4 ? ta.deferred : 0);
	split_now = tick_now(), split.begin += tick_clock_between(split_at, split_now), split_at = split_now;
	tick_slowest_lap(_slowest_list);
	if (tick_sched_on() && !unsafe)
	{
		if (!refused_said++)
			platform_log("tick: HALO_XENON_TICK_SCHED=1 without HALO_XENON_TICK_MT_UNSAFE=1: the roots run in order on the "
				"game's thread");
		run_roots(NULL, 0, root_count);
	}
	else if (tick_sched_on())
	{
		if (!refused_said++)
			platform_log("tick: the objects phase's jobs on several threads (HALO_XENON_TICK_MT=2, HALO_XENON_TICK_SCHED=1, "
				"HALO_XENON_TICK_MT_UNSAFE=1): shared changes under one lock, a random sequence a job");
		run_roots_on_threads(root_count);
	}
	else
		run_roots(NULL, 0, root_count);
	split_now = tick_now(), split.jobs += tick_clock_between(split_at, split_now), split_at = split_now;
	tick_slowest_lap(_slowest_jobs);
	jobs_phase_end();
	split_now = tick_now(), split.apply += tick_clock_between(split_at, split_now), split_at = split_now;
	for (rider_index = 0; rider_index < rider_count; rider_index++)
	{
		long object_index = riders[rider_index];

		if (root_still_due(object_index))
			update(object_index);
	}
	/* roots made active during the pass (an object dropped or let go by another's update: a30, tick 873, a weapon)
	that its list could not hold: updated now, in index order, serially, after the list and the riders, when it lies
	after the root whose job made it active, as in the original loop (Blood Gulch, tick 227: updating every such
	root changed the game) */
	{
		int late = 0;

		object_header = (struct object_header_datum *)object_header_data->data;
		for (i = 0; i < object_header_data->count; ++i, ++object_header)
		{
			long object_index;

			if (!object_header->identifier || !TEST_FLAG(object_header->flags, _object_header_active_bit) ||
				TEST_FLAG(object_header->flags, _object_header_being_created_bit) || object_header->datum->object.parent_object_index != NONE)
				continue;
			object_index = DATUM_INDEX_NEW(i, object_header->identifier);
			if (i >= TICK_ROOTS || listed_in[i] == listed_pass)
				continue;
			/* (as the original loop: updated in the pass only if it lies after the root that made it active) */
			if (activated_by[i] < 0 || i <= activated_by[i])
				continue;
			late++;
			if (!tick_dont_update || (TEST_FLAG(_object_mask_unit, object_header->type) && unit_get(object_index)->unit.player_index != NONE))
				update(object_index);
		}
	}
	split.after += tick_clock_between(split_at, tick_now());
	split.ticks++;
	tick_slowest_lap(_slowest_riders);
}

/* ---------- the phase's jobs on several threads: one nestable lock over what they all change, and
each job's own random sequences */

#include <pthread.h>
#include <sched.h>

/* (the holder's alone: the caller table's slot of the outermost take and when it began) */
static int shared_held_slot = -1;
static unsigned long long shared_held_from;

void tick_shared_enter(void)
{
	unsigned long me;
	int waited = 0;
	unsigned long waited_for = 0, near_since = 0;

	if (!parallel_phase)
		return;
	me = (unsigned long)pthread_self();
	if (__atomic_load_n(&shared.owner, __ATOMIC_ACQUIRE) == me)
	{
		shared.depth++;
		return;
	}
	{
		unsigned long long wait_from = 0;

		for (;;)
		{
			unsigned long expected = 0;

			/* (looked at before it is asked for: asking takes the lock's line from the thread that holds it) */
			if (!__atomic_load_n(&shared.owner, __ATOMIC_RELAXED) &&
				__atomic_compare_exchange_n(&shared.owner, &expected, me, 0, __ATOMIC_ACQUIRE, __ATOMIC_RELAXED))
				break;
			if (!waited)
			{
				wait_from = tick_now();
				__atomic_add_fetch(&shared.waits, 1, __ATOMIC_RELAXED);
			}
			waited = 1;
			wait_near(&near_since);
		}
		if (waited)
			__sync_fetch_and_add(&split.lock_wait, waited_for = (unsigned long)(tick_clock_between(wait_from, tick_now())));
	}
	shared.depth = 1;
	shared.takes++;
	shared_held_slot = lock_caller_note(__builtin_return_address(0), waited, waited_for);
	shared_held_from = tick_now();
}

/* (a block hangs, job_sched_on_hang) who has the lock, taken where, for how long */
static void tick_shared_owner_line(const struct sched_block *block, int slot)
{
	const int held = shared_held_slot;

	(void)slot;
	if (!block && __atomic_load_n(&shared.owner, __ATOMIC_RELAXED))
		platform_log("tick jobs: the shared lock is held by thread %08lx, taken at %08lx, %.0f ms ago", shared.owner,
			held >= 0 ? (unsigned long)lock_callers[held].caller : 0ul, (double)(tick_clock_between(shared_held_from, tick_now())) / 49875.0);
}

void tick_shared_leave(void)
{
	/* (whatever the phase is now: a thread that took the lock while the jobs ran must let it go even if it leaves after
	the phase ended: any thread's allocation takes it, not only the jobs') */
	if (__atomic_load_n(&shared.owner, __ATOMIC_RELAXED) != (unsigned long)pthread_self())
		return;
	if (--shared.depth == 0)
	{
		if (shared_held_slot >= 0)
		{
			unsigned long held = (unsigned long)(tick_clock_between(shared_held_from, tick_now()));

			lock_callers[shared_held_slot].held += held;
			if (held > lock_callers[shared_held_slot].longest)
				lock_callers[shared_held_slot].longest = held;
		}
		__atomic_store_n(&shared.owner, 0, __ATOMIC_RELEASE);
	}
}

/* each side's sequences for the job it runs: seeded from the phase's start and the root's index (variant B) */
static unsigned long job_seeds[HALO_SIDES][2] __attribute__((aligned(128)));

unsigned long *tick_job_random_seed(int local)
{
	int side;

	if (!parallel_phase)
		return NULL;
	side = halo_side();
	if (side == 1 || side >= HALO_SIDES)
		return NULL;
	return &job_seeds[side][local ? 1 : 0];
}

static unsigned long seed_mix(unsigned long x)
{
	x ^= x >> 16;
	x *= 0x7feb352dul;
	x ^= x >> 15;
	x *= 0x846ca68bul;
	x ^= x >> 16;
	return x & 0xfffffffful;
}

static void job_seeds_for(long root_index)
{
	int side = halo_side();

	if (side == 1 || side >= HALO_SIDES)
		return;
	job_seeds[side][0] = seed_mix(phase_seed ^ ((unsigned long)root_index * 0x9e3779b9ul));
	job_seeds[side][1] = seed_mix(phase_seed ^ ((unsigned long)root_index * 0x85ebca6bul) ^ 0x5bd1e995ul);
}
