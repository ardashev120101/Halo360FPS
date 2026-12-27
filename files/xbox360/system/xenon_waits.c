/*
XENON_WAITS.C

Halo 360 FPS: the low-priority wait and the wait sites' numbers (xenon_waits.h).
*/

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "xenon_waits.h"
#include "xbox360/crash/xenon_stands.h"

/* (xenon_threads.c) */
extern unsigned int xenon_thread_self(void);
extern const char *xenon_thread_role(unsigned int logical);
extern unsigned int xenon_threads_cothread_list(unsigned int hardware, unsigned char out[LOGICAL_THREADS]);   /* the threads placed
there, in the order of their numbers */
extern int xenon_threads_begun(unsigned int logical);
extern void xenon_threads_turn_to(unsigned int hardware, int logical);
extern void xenon_threads_napped(uint64_t ticks);
extern void xenon_threads_wait_entry(void);
extern void xenon_threads_leave_if_stopping(void);
extern void xenon_threads_hook_work(void);   /* thread 0's wait hook, or the idle work of its thread */
extern void xenon_threads_log_work(void);    /* the log writers' work, in a condition's wait */
extern int xenon_threads_logs_on(void);
extern void xenon_thread_own_priority(void);
extern int xenon_spin_turns;
extern int xenon_idle_work_thread;
extern volatile int xenon_threads_stopping;
extern int xenon_d3d_idle_ready(void) __attribute__((weak));

#define TIMEBASE_HZ 49875000ULL
#define BLOCKS_A_TICK 8   /* one time-base tick is 64 cycles; a dispatch block ("or 31,31,31") 8 */

/* a look's cost to the core's other thread, in time-base ticks (HALO_XENON_WAIT_LOOK_PS) */
static const float look_cost_ticks = 0.05f;

static inline unsigned int hardware_thread(void)
{
	unsigned int id;

	__asm__ volatile("mfspr %0, 1023" : "=r"(id));
	return id < 6 ? id : 0;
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

static inline uint32_t time_base_low(void)
{
	uint32_t lower;

	__asm__ volatile("mftbl %0" : "=r"(lower));
	return lower;
}

static inline void nap(uint32_t blocks)
{
	for (; blocks > 0; blocks--)
		__asm__ volatile("or 31,31,31");
}

/* ---------- sites: a thread and a kind of wait, each written only by its own thread */

#define SITES 48
struct site
{
	volatile uint32_t key;          /* 1 + logical thread * XW_KINDS + kind; 0 free */
	/* the policy's (kept) */
	float wait_mean;                /* ticks, idle waits */
	float interval_mean, interval_spread;
	uint64_t last_arrival;
	uint32_t arrivals, learned;
} __attribute__((aligned(128)));
static struct site sites[SITES];

static struct site *site_of(unsigned int logical, enum xenon_wait_kind kind)
{
	uint32_t key = 1 + logical * XW_KINDS + (uint32_t)kind, index;

	for (index = 0; index < SITES; index++)
	{
		uint32_t found = __atomic_load_n(&sites[index].key, __ATOMIC_ACQUIRE), zero = 0;

		if (found == key)
			return &sites[index];
		if (!found && __atomic_compare_exchange_n(&sites[index].key, &zero, key, 0, __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE))
			return &sites[index];
		if (__atomic_load_n(&sites[index].key, __ATOMIC_ACQUIRE) == key)
			return &sites[index];
	}
	return NULL;
}

/* the policy's view of one finished wait: how long it was idle, and when its work came */
static void learn(struct site *site, uint64_t began, uint64_t ended, int arrived)
{
	float waited = (float)(ended - began);

	site->wait_mean = site->learned++ ? site->wait_mean + (waited - site->wait_mean) * 0.125f : waited;
	if (!arrived)
		return;
	if (site->arrivals)
	{
		float interval = (float)(ended - site->last_arrival), off;

		if (site->arrivals == 1)
			site->interval_mean = interval, site->interval_spread = interval * 0.5f;
		off = interval - site->interval_mean;
		site->interval_mean += off * 0.125f;
		site->interval_spread += (fabsf(off) - site->interval_spread) * 0.125f;
	}
	site->last_arrival = ended;
	site->arrivals++;
}

/* ---------- the low-priority wait */

/* what each thread waits for, read by the other threads of its hardware thread: 0 running (or not started:
begun says which), 1 waiting for `word` to leave `seen` or for `deadline`, 2 in a wait of spin()'s kind */
static struct
{
	const volatile uint32_t *word;
	uint32_t seen;
	uint64_t deadline;
	volatile uint32_t state;
} __attribute__((aligned(32))) records[LOGICAL_THREADS];

void xenon_wait_record_spin(int on)
{
	records[xenon_thread_self()].state = on ? 2 : 0;
}

/* whether a thread without the turn could go on. GO_AT_ONCE: its word changed, its time came, or it has not started.
GO_LOOK: it waits in spin()'s way or gave its turn by xenon_thread_yield: it has to look for itself. GO_NOT: its word is as
it was. *now: the time, read when a deadline asks for it (nought before) */
enum { GO_NOT, GO_LOOK, GO_AT_ONCE };
static inline int could_go_on(unsigned int thread, uint64_t *now)
{
	if (!xenon_threads_begun(thread))
		return GO_AT_ONCE;
	if (records[thread].state != 1)
		return GO_LOOK;
	if (*records[thread].word != records[thread].seen)
		return GO_AT_ONCE;
	if (!records[thread].deadline)
		return GO_NOT;
	if (!*now)
		*now = time_base();
	return *now >= records[thread].deadline ? GO_AT_ONCE : GO_NOT;
}

/* (xenon_threads.c, turns_look) */
int xenon_wait_could_go_on(unsigned int thread)
{
	uint64_t now = 0;

	return could_go_on(thread, &now) != GO_NOT;
}

/* the co-thread of this hardware thread that gets the next turn (-1 none): the first after this one, going round in the
order of their numbers, that can go on; one that has to look for itself only once a nap of xenon_spin_turns blocks has
passed since the last turn, as spin() gives them. hardware_loop goes round the same way, so with the waits as they are
played (HALO_XENON_WAIT unset: a scheduler's loop beside threads that all look for themselves) a turn never passes over a
thread that can go on: each has one before any other has its second. (With "adaptive" one that looks for itself can be
passed over while others' words change; xenon_threads.c's turns_look says so if it lasts.)
Until 2026-12-21 the look began with the lowest number each time: two services that can always go on took every turn a
scheduler's loop gave, and a thread made after the loop had none: the check of the saves, without which the main menu takes
no button, halo_dd31 to dd52 */
static int cothread_ready(const unsigned char *list, unsigned int count, unsigned int me, uint32_t blocks_since_turn)
{
	unsigned int index, first = 0;
	uint64_t now = 0;

	while (first < count && list[first] <= me)
		first++;
	for (index = 0; index < count; index++)
	{
		unsigned int place = first + index, other = list[place < count ? place : place - count];
		int could;

		if (other == me)
			continue;
		could = could_go_on(other, &now);
		if (could == GO_AT_ONCE || (could == GO_LOOK && blocks_since_turn >= (uint32_t)xenon_spin_turns))
			return (int)other;
	}
	return -1;
}

/* the nap that makes the looks' cost and the expected pick-up delay equal for an idle wait of `ticks`:
sqrt(2 x ticks x a look's cost) ticks, in blocks */
static inline uint32_t best_nap(float ticks)
{
	float nap_ticks = ticks > 0.0f ? sqrtf(2.0f * ticks * look_cost_ticks) : 0.0f;

	return nap_ticks * BLOCKS_A_TICK < 1.0f ? 1 : nap_ticks * BLOCKS_A_TICK > 1e7f ? 10000000u :
		(uint32_t)(nap_ticks * BLOCKS_A_TICK);
}

int xenon_wait_word(enum xenon_wait_kind kind, const volatile uint32_t *word, uint32_t seen, uint64_t deadline)
{
	unsigned int hardware = hardware_thread(), me = xenon_thread_self();
	struct site *site = site_of(me, kind);
	uint64_t began = time_base(), idle_from = began, ended;
	uint32_t start = (uint32_t)began, stretch = start, since_hook = 0, since_turn = 0, since_list = 0, blocks = 1, cap, limit = 0;
	int result = 0, long_deadline = 0;
	int idle_thread = (int)hardware == xenon_idle_work_thread && xenon_d3d_idle_ready;
	int logs = kind == XW_CONDITION && xenon_threads_logs_on();
	int hooks = hardware == 0 || idle_thread || logs;
	unsigned char cothreads[LOGICAL_THREADS];
	unsigned int cothread_count = hardware ? xenon_threads_cothread_list(hardware, cothreads) : 0;

	if (deadline)
	{
		/* (the looks compare the time base's low word: a deadline over 40 s away is looked at again on the way) */
		long_deadline = deadline > began && deadline - began > 0x7FFFFFFFULL;
		limit = deadline <= began ? 0 : long_deadline ? 0x7FFFFFFFu : (uint32_t)(deadline - began);
	}
	records[me].word = word;
	records[me].seen = seen;
	records[me].deadline = deadline;
	__atomic_store_n(&records[me].state, 1, __ATOMIC_RELEASE);
	xenon_stand_sleeps(XENON_STAND_PLACE, XENON_STAND_FRAME);
	xenon_threads_wait_entry();
	/* (the longest nap of the adaptive way: from the site's mean idle wait) */
	cap = best_nap(site && site->learned ? site->wait_mean : 0.0f);
	__asm__ volatile("or 1,1,1");
	for (;;)
	{
		uint32_t now;

		if (*word != seen)
		{
			result = 1;
			break;
		}
		now = time_base_low();
		if (deadline && now - start >= limit)
		{
			if (!long_deadline)
				break;
			began = time_base();
			start = (uint32_t)began;
			long_deadline = deadline - began > 0x7FFFFFFFULL;
			limit = deadline <= began ? 0 : long_deadline ? 0x7FFFFFFFu : (uint32_t)(deadline - began);
			continue;
		}
		if (xenon_threads_stopping)
		{
			xenon_threads_napped(now - stretch);
			xenon_threads_leave_if_stopping();
		}
		/* (thread 0's wait hook and T1's idle work: as often as spin() did them; T1's at once when a batch is
		there, which is then this site's arrival) */
		{
			int work = idle_thread && xenon_d3d_idle_ready();

			if (work || (hooks && since_hook >= (uint32_t)xenon_spin_turns))
			{
				xenon_threads_napped(now - stretch);
				xenon_thread_own_priority();
				if (work && site)
				{
					uint64_t arrived = time_base();

					learn(site, idle_from, arrived, 1);
					cap = best_nap(site->wait_mean);
				}
				xenon_threads_hook_work();
				if (logs)
					xenon_threads_log_work();
				if (work)
					idle_from = time_base();
				__asm__ volatile("or 1,1,1");
				stretch = time_base_low();
				since_hook = 0;
				blocks = 1;
				continue;
			}
		}
		/* (a thread placed here since: the list again, as often as spin() would give a turn) */
		if (hardware && since_list >= (uint32_t)xenon_spin_turns)
			cothread_count = xenon_threads_cothread_list(hardware, cothreads), since_list = 0;
		if (cothread_count > 1)
		{
			int other = cothread_ready(cothreads, cothread_count, me, since_turn);

			if (other >= 0)
			{
				xenon_threads_napped(now - stretch);
				xenon_threads_turn_to(hardware, other);
				__asm__ volatile("or 1,1,1");
				cothread_count = xenon_threads_cothread_list(hardware, cothreads);
				stretch = time_base_low();
				since_turn = 0;
				continue;
			}
		}
		/* (the next nap: predicted, sized for the time left until the arrival, then one block; adaptive, from one
		block, doubling up to the cap) */
			blocks = blocks * 2 > cap ? cap : blocks * 2;
		if (deadline)
		{
			uint32_t left = limit - (now - start);

			if (left < 0x10000000u && blocks > left * BLOCKS_A_TICK)
				blocks = left ? left * BLOCKS_A_TICK : 1;
		}
		nap(blocks);
		since_hook += blocks;
		since_turn += blocks;
		since_list += blocks;
	}
	xenon_threads_napped(time_base_low() - stretch);
	__atomic_store_n(&records[me].state, 0, __ATOMIC_RELAXED);
	xenon_stand_woke();
	xenon_thread_own_priority();
	__atomic_thread_fence(__ATOMIC_ACQUIRE);
	ended = time_base();
	if (site)
	{
		learn(site, idle_from, ended, result);
	}
	return result;
}

