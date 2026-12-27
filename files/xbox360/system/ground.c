/* ground.c: what a program stands on: memory, threads, the clock */
#include <stdatomic.h>
#include <stdio.h>
#include <sys/time.h>
#include <time.h>

#include "xbox360/behind.h"

/* ---------- memory */

enum { MB = 1024 * 1024, PAGE_MB = 16 };
static const uint32_t pages_of_16_mb = 0x80000000;   /* beside PAGE_READWRITE (xenia:src/xenia/xbox.h) */

void *behind_memory(uint32_t chip_address, uint32_t bytes)
{
	void *const piece = MmAllocatePhysicalMemoryEx(0, bytes, PAGE_READWRITE | pages_of_16_mb, chip_address, chip_address + bytes - 1, PAGE_MB * MB);

	if (piece && MmGetPhysicalAddress(piece) != chip_address)
	{
		MmFreePhysicalMemory(0, piece);
		return NULL;
	}
	return piece;
}

void behind_memory_left(struct door_memory *left, uint32_t look_for_pieces)
{
	MM_QUERY_STATISTICS_RESULT of = { .size = sizeof of };
	uint32_t mb;

	left->all_kb = left->free_kb = left->piece_mb = left->piece_at = 0;
	if (NT_SUCCESS(MmQueryStatistics(&of)))
	{
		left->free_kb = of.title.available_pages * 4;
		left->all_kb = (of.title.available_pages + of.title.physical_pages + of.title.virtual_pages + of.title.heap_pages + of.title.pool_pages + of.title.stack_pages + of.title.image_pages) * 4;
	}
	for (mb = 480; look_for_pieces && mb; mb -= PAGE_MB)
	{
		void *const piece = MmAllocatePhysicalMemoryEx(0, mb * MB, PAGE_READWRITE | pages_of_16_mb, 0, UINT32_MAX, PAGE_MB * MB);

		if (!piece)
			continue;
		left->piece_mb = mb;
		left->piece_at = MmGetPhysicalAddress(piece);
		MmFreePhysicalMemory(0, piece);
		break;
	}
}

/* ---------- threads */

extern void door_enter(void (*entry)(void *), void *argument, uint32_t own);   /* (doors.py: into ours) */

/* One start in five on console three (2026-12-26, 01:33 and 02:31) had none of these threads running, though the system had said yes to each: the level's loading waited for them for good, under a black screen. Ours looks at the
hardware thread's number at once and goes home when there is nothing to do for it, so one that begins on another hardware thread than it was asked for is lost without a word; and those of our helpers whose priority had been said
after they were made (aide) ran in the same starts. So: each goes to its place itself and says that it has begun, and whoever asked waits for that word and helps it along, step by step; a thread that comes late finds its work taken */
struct ours { void (*entry)(void *); void *argument; uint32_t hardware, number, which; };
static _Atomic uint32_t waits_for[XSDK_HARDWARE_THREADS];   /* the number of the work that has no thread yet; 0: none */
static volatile uint32_t began_on[XSDK_HARDWARE_THREADS], taken_by[XSDK_HARDWARE_THREADS];
static HANDLE handles[XSDK_HARDWARE_THREADS];

static uint32_t carries(void *data)
{
	const struct ours ours = *(const struct ours *)data;
	const uint32_t on = xsdk_thread_hardware_thread();
	uint32_t number = ours.number, tries;

	for (tries = 0; tries < 100 && xsdk_thread_hardware_thread() != ours.hardware; tries++)
	{
		(void)xsdk_thread_move(ours.hardware);
		if (xsdk_thread_hardware_thread() != ours.hardware)
			xsdk_thread_sleep(1);
	}
	if (!atomic_compare_exchange_strong(&waits_for[ours.hardware], &number, 0))
		return 0;
	began_on[ours.hardware] = on;
	__atomic_store_n(&taken_by[ours.hardware], ours.which + 1, __ATOMIC_RELEASE);
	door_enter(ours.entry, ours.argument, 0);
	return 0;
}

/* has it begun? Looks for so many microseconds, asleep in between when it takes longer */
static bool has_begun(uint32_t hardware, uint32_t microseconds)
{
	const uint64_t from = __builtin_ppc_get_timebase(), until = from + (uint64_t)microseconds * 49875 / 1000;

	while (!__atomic_load_n(&taken_by[hardware], __ATOMIC_ACQUIRE))
	{
		const uint64_t at = __builtin_ppc_get_timebase();

		if (at >= until)
			return false;
		if (at - from > 500 * 49875ull / 1000)
			xsdk_thread_sleep(1);
	}
	return true;
}

/* Ours wait without ever going to sleep, so no thread of a lower priority gets a turn on any of the six. While a page of the system's is open they are the lowest themselves: the system's own work for its page comes first, and the
   game, which stands still under it, has more than enough of what is left */
void ours_give_way(bool yes)
{
	uint32_t i;

	for (i = 0; i < XSDK_HARDWARE_THREADS; i++)
		if (handles[i])
			(void)xsdk_thread_set_priority(handles[i], yes ? XSDK_PRIORITY_MIN : 0, NULL);
}

uint32_t behind_thread(uint32_t hardware, void (*entry)(void *argument), void *argument, uint32_t stack_bytes)
{
	enum { MADE = 3, STEPS = 3 };
	static const char *const steps[STEPS] = { "at once", "when its priority was said once more", "when its place was said once more" };
	static struct ours all[16 * MADE];   /* (one that comes late still reads its own) */
	static _Atomic uint32_t numbers;
	const uint32_t number = atomic_fetch_add(&numbers, 1) + 1;
	const uint64_t from = __builtin_ppc_get_timebase();
	HANDLE made[MADE];
	NTSTATUS status = 0;
	uint32_t which, step;

	if (hardware >= XSDK_HARDWARE_THREADS)
		return 1;
	taken_by[hardware] = 0;
	atomic_store(&waits_for[hardware], number);
	for (which = 0; which < MADE; which++)
	{
		struct ours *const ours = &all[(number * MADE + which) % (16 * MADE)];

		*ours = (struct ours){ entry, argument, hardware, number, which };
		status = xsdk_thread_create_on(&made[which], stack_bytes, carries, ours, hardware);
		if (!NT_SUCCESS(status))
			break;
		for (step = 0; step < STEPS; step++)
		{
			if (step == 1)
				(void)xsdk_thread_set_priority(made[which], 0, NULL);
			if (step == 2)
				(void)xsdk_thread_place(made[which], hardware);
			if (!has_begun(hardware, step ? 50000 : 5000))
				continue;
			handles[hardware] = made[taken_by[hardware] - 1];
			if (step || which || began_on[hardware] != hardware)
				line("behind: our thread for hardware thread %u began on %u, %u us after it was asked for, %s, as number %u", (unsigned)hardware, (unsigned)began_on[hardware],
					(unsigned)((__builtin_ppc_get_timebase() - from) * 1000 / 49875), steps[step], (unsigned)taken_by[hardware]);
			return 0;
		}
	}
	line("behind: FAULT: no thread of ours begins on hardware thread %u, %u made (%08x)", (unsigned)hardware, (unsigned)which, (unsigned)status);
	atomic_store(&waits_for[hardware], 0);
	return NT_SUCCESS(status) ? 2 : (uint32_t)status;
}

void behind_turn(void)
{
	NtYieldExecution();
}

bool aide(uint32_t (*work)(void *), void *with, uint32_t hardware, int32_t above, uint32_t stack_bytes)
{
	HANDLE handle;

	return NT_SUCCESS(xsdk_thread_create_on(&handle, stack_bytes, work, with, hardware)) && NT_SUCCESS(xsdk_thread_set_priority(handle, above, NULL));
}

/* ---------- the clock */

void behind_time(struct door_time *time_now)
{
	struct timeval now;
	struct tm here, there;
	time_t seconds;

	gettimeofday(&now, NULL);
	seconds = now.tv_sec;
	localtime_r(&seconds, &here);
	gmtime_r(&seconds, &there);
	there.tm_isdst = here.tm_isdst;
	time_now->seconds = (uint64_t)now.tv_sec;
	time_now->microseconds = (uint32_t)now.tv_usec;
	time_now->zone_minutes = (int32_t)((mktime(&here) - mktime(&there)) / 60);
}
