/*
XENON_STANDS.C: see xenon_stands.h.
*/

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

#include "xenon_stands.h"
#include "xbox360/system/xenon_waits.h"

#ifdef STANDS_TEST
#include "stands_test.h"
#else
#include "xbox360/places.h"
/* (xenon_threads.c) */
extern unsigned int xenon_thread_self(void);
extern const char *xenon_thread_role(unsigned int logical);
extern unsigned int xenon_threads_cothread_list(unsigned int hardware, unsigned char out[LOGICAL_THREADS]);
extern void xenon_thread_nap(void);
/* (the scheduler, game/source/scheduler/job_sched_frame.inc) the blocks at work and who has which lock */
extern void job_sched_hang_tell(void);

static inline uint64_t ticks_now(void)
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

static inline uint32_t ticks_low(void)
{
	uint32_t lower;

	__asm__ volatile("mftbl %0" : "=r"(lower));
	return lower;
}

/* (the program's memory, seen through the caches) */
#define STACK_ADDRESS(at) XENON_STACK_ADDRESS(at)
#endif

#define TICKS_PER_MS 49875u
/* the same wait, once round more: a turn given away comes back within this (47 ms the longest seen, wait_near.h) */
#define SAME_WAIT_MS 100u
#define FIRST_TOLD_MS 5000u
#define TOLD_AGAIN_MS 30000u
#define MOST_TOLD 3
#define MOST_CALLS 14

/* a line of its own for each: written at every nap by its thread, read by nobody while the game goes on */
static struct
{
	uint32_t place, frame;
	uint32_t since, last;      /* the time base's low word */
	uint32_t asleep;
} __attribute__((aligned(128))) stands[LOGICAL_THREADS];

static volatile uint32_t pictures;
volatile int xenon_stands_told;

void xenon_stand(const void *place, const void *frame)
{
	const unsigned int me = xenon_thread_self();
	const uint32_t now = ticks_low();

	if (stands[me].place != (uint32_t)(uintptr_t)place || stands[me].frame != (uint32_t)(uintptr_t)frame ||
		now - stands[me].last > SAME_WAIT_MS * TICKS_PER_MS)
	{
		stands[me].place = (uint32_t)(uintptr_t)place;
		stands[me].frame = (uint32_t)(uintptr_t)frame;
		stands[me].since = now;
	}
	stands[me].last = now;
}

void xenon_stand_sleeps(const void *place, const void *frame)
{
	const unsigned int me = xenon_thread_self();

	stands[me].place = (uint32_t)(uintptr_t)place;
	stands[me].frame = (uint32_t)(uintptr_t)frame;
	stands[me].since = ticks_low();
	stands[me].asleep = 1;
}

void xenon_stand_woke(void)
{
	const unsigned int me = xenon_thread_self();

	stands[me].asleep = 0;
	stands[me].last = ticks_low();
}

void xenon_stands_picture(void)
{

	pictures++;
}

/* the calls a function whose stack begins at `frame` is inside of, the innermost first. Each stack begins with the address of the
one it was called from, whose second word is where that one goes on */
static int calls_from(uint32_t frame, char *text, int room)
{
	int count, at = 0;

	for (count = 0; count < MOST_CALLS && at < room - 12; count++)
	{
		uint32_t next;

		if ((frame & 7) || !STACK_ADDRESS(frame))
			break;
		next = *(const volatile uint32_t *)(uintptr_t)frame;
		if (next <= frame || next - frame > 1u << 20 || !STACK_ADDRESS(next))
			break;
		at += snprintf(text + at, (size_t)(room - at), " %08x", (unsigned int)((const volatile uint32_t *)(uintptr_t)next)[1]);
		frame = next;
	}
	return at;
}

static void tell_thread(unsigned int thread, unsigned int hardware)
{
	const uint32_t now = ticks_low(), since = stands[thread].since, last = stands[thread].last;
	const int asleep = stands[thread].asleep != 0, waits = asleep || now - last <= SAME_WAIT_MS * TICKS_PER_MS;
	char text[12 + 9 * MOST_CALLS];
	int at;

	at = snprintf(text, sizeof(text), " %08x", (unsigned int)stands[thread].place);
	at += calls_from(stands[thread].frame, text + at, (int)sizeof(text) - at);
	text[at] = 0;
	printf("xenon: stands: %s (hardware thread %u) %s %u ms:%s\n", xenon_thread_role(thread), hardware,
		asleep ? "sleeps for" : waits ? "waits for" : "works; it waited last before", (unsigned int)((now - (waits ? since : last)) / TICKS_PER_MS),
		stands[thread].place ? text : " never waited");
}

static void tell(unsigned int ms)
{
	unsigned char threads[LOGICAL_THREADS];
	unsigned int hardware, index, count;

	printf("xenon: STANDS STILL: no picture for %u ms. Where every thread is (tools/measure/stands.py names the calls):\n", ms);
	tell_thread(0, 0);
	for (hardware = 1; hardware < 6; hardware++)
	{
		count = xenon_threads_cothread_list(hardware, threads);
		for (index = 0; index < count; index++)
			tell_thread(threads[index], hardware);
	}
	/* (last: it asks the heap for memory, whose lock may be what all wait for) */
	job_sched_hang_tell();
}

void xenon_stands_watch(void)
{
	static uint32_t seen;
	static uint64_t moved_at;
	static int told;
	const uint32_t now_seen = pictures;
	const uint64_t now = ticks_now();
	unsigned int ms;

	/* (nothing before the first picture: the start is told by its own lines) */
	if (now_seen != seen || !now_seen)
	{
		if (told)
			printf("xenon: stands: a picture again, after %u ms\n", (unsigned int)((now - moved_at) / TICKS_PER_MS));
		seen = now_seen, moved_at = now, told = 0;
		xenon_stands_told = 0;
		return;
	}
	ms = (unsigned int)((now - moved_at) / TICKS_PER_MS);
	if (told >= MOST_TOLD || ms < FIRST_TOLD_MS + (unsigned int)told * TOLD_AGAIN_MS)
		return;
	told++;
	xenon_stands_told = 1;
	tell(ms);
}
