/*
XENON_MEMORY.C

Halo 360 FPS: what the Xbox 360 build (libxenon) has in place of the Linux
layer's memory_watch.c and mcc_memory.c, and the limit on the C library's heap.

  - Write tracking (memory_watch.c's interface, game/source/platform/system/platform.h).
    The Linux build write-protects the pages the renderer has cached and
    counts the faults. There is no page protection here, so every page is
    reported as written in every frame: the renderer rebuilds what it caches
    each frame. Correct, and slow.
  - The Master Chief Collection's assets need 64-bit address space the console
    does not have: none can be reserved.
  - The heap. libxenon's own grows from the program's end with no limit. The
    game's own memory starts at XENON_HEAP_END (halo_port_capacity.h), and
    from there down lie the large blocks (xenon_rooms.h): the heap is stopped
    at the lowest of them: malloc then fails instead of running into it.
*/

#include <errno.h>
#include <malloc.h>
#include <stdlib.h>
#include <reent.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <sys/iosupport.h>

#include "xenon_rooms.h"
#include "xbox360/layer.h"
#include "halo_port_capacity.h" /* XENON_HEAP_END */

/* ---------- write tracking: everything changes every frame */

static volatile unsigned long watch_frame = 1;

void memory_watch_initialize(void)
{
}

void memory_watch_protect(unsigned long address, unsigned long size)
{
	(void)address; (void)size;
}

unsigned long memory_watch_generation(unsigned long address, unsigned long size)
{
	(void)address; (void)size;
	return watch_frame;
}

unsigned long memory_watch_serial(void)
{
	return watch_frame;
}

void memory_watch_prepare_write(void *address, unsigned long size)
{
	(void)address; (void)size;
}

void memory_watch_forget(void *address, unsigned long size)
{
	(void)address; (void)size;
}

void memory_watch_begin_frame(void)
{
	watch_frame++;
}

/* ---------- the heap's limit */

extern unsigned char heap_begin; /* (the linker script: the end of the program) */
static unsigned char *heap_top;
static unsigned long heap_refused;

/* (HALO_XENON_MEMORY_LOG=1, 2026-12-04, off by default: each growth or shrink of the heap by
1 MB or more and every refusal, with the return addresses up the stack, named on the Mac from the program's .symbols file; newlib's
totals with each status line) */
int memory_log; /* (read by xenon_d3d.inl: a line for each map texture handed to the GPU) */
void xenon_malloc_open(uintptr_t bottom, uintptr_t heap_end, uintptr_t top); /* xenon_malloc.c */
void xenon_memory_totals(const char *when);
void xenon_memory_held_start(void), xenon_memory_held_lines(void); /* xenon_memory_held.c: who holds what */
static unsigned long heap_at_log_start;
static unsigned long taken_told; /* of what the C library's heap and the rooms take together, what the log last told of */

unsigned long xenon_memory_heap_bytes(void)
{
	return xenon_rooms_taken();
}

__attribute__((noinline)) static void log_change(const char *what, ptrdiff_t increment)
{
	unsigned long *frame = __builtin_frame_address(0), *next;
	int depth;

	printf("xenon: memory: %s %ld KB, heap %lu KB, from", what, (long)increment >> 10, xenon_memory_heap_bytes() >> 10);
	for (depth = 0; depth < 12; depth++, frame = next)
	{
		next = (unsigned long *)frame[0];
		if (next <= frame || !XENON_STACK_ADDRESS(next) || ((unsigned long)next & 7))
			break;
		printf(" %lx", next[1]);
	}
	printf("\n");
}

/* what is taken may have changed, by the C library's heap or by a large block (xenon_malloc.c): a line when by 1 MB or more since the last */
void xenon_memory_taken_changed(void)
{
	const unsigned long taken = xenon_memory_heap_bytes();

	if (!memory_log || (taken < taken_told + 0x100000 && taken_told < taken + 0x100000))
		return;
	log_change("changed", (long)(taken - taken_told));
	taken_told = taken;
}

void xenon_memory_refused(size_t bytes)
{
	if (!heap_refused++)
		printf("xenon: the heap is full (%lu MB): an allocation is refused\n", xenon_memory_heap_bytes() >> 20);
	if (!memory_log)
		return;
	log_change("refused", (ptrdiff_t)bytes);
	if (heap_refused == 1)
		xenon_memory_totals("first refusal");
}

void xenon_memory_totals(const char *when)
{
	struct mallinfo info;
	struct xenon_rooms_state rooms;
	unsigned long arena_used, arena_lowest;
	extern void xenon_arena_use(unsigned long *used, unsigned long *lowest);

	if (!memory_log)
		return;
	info = mallinfo();
	xenon_rooms_look(&rooms);
	xenon_arena_use(&arena_used, &arena_lowest);
	printf("xenon: memory: %s: game memory in use %lu KB, lowest above the game state %08lx\n", when, arena_used >> 10,
		arena_lowest);
	{
		extern void xenon_arena_peaks(unsigned long *used, unsigned long *lowest);
		unsigned long used_most, lowest_ever;

		xenon_arena_peaks(&used_most, &lowest_ever);
		printf("xenon: memory: %s: high points since the start: heap %lu KB of %lu (free at its highest %lu KB); "
			"game memory in use %lu KB, lowest block ever above the game state %08lx\n", when,
			(unsigned long)rooms.taken_most >> 10, (unsigned long)(XENON_HEAP_END - (uintptr_t)&heap_begin) >> 10,
			(unsigned long)(XENON_HEAP_END - (uintptr_t)&heap_begin - rooms.taken_most) >> 10, used_most >> 10, lowest_ever);
	}
	/* (heap: the C library's and the rooms' together, as it was before they parted on 2026-12-24) */
	printf("xenon: memory: %s: heap %lu KB (%lu KB before the log started), in use %lu KB, free inside %lu KB "
		"(top %lu KB), refusals %lu\n", when, (unsigned long)rooms.taken >> 10, heap_at_log_start >> 10,
		(unsigned long)(info.uordblks + rooms.bytes) >> 10, (unsigned long)(info.fordblks + rooms.taken - (uint32_t)info.arena - rooms.bytes) >> 10,
		(unsigned long)info.keepcost >> 10, heap_refused);
	printf("xenon: memory: %s: large blocks %lu, %lu KB in %lu KB of pages; %lu gaps between them, %lu KB, the largest %lu KB; "
		"small blocks %lu KB of %lu KB; between the two %lu KB\n", when, (unsigned long)rooms.rooms, (unsigned long)rooms.bytes >> 10,
		(unsigned long)rooms.pages_bytes >> 10, (unsigned long)rooms.gaps, (unsigned long)rooms.gaps_bytes >> 10,
		(unsigned long)rooms.largest_gap >> 10, (unsigned long)info.uordblks >> 10,
		(unsigned long)((uintptr_t)heap_top - (uintptr_t)&heap_begin) >> 10, (unsigned long)rooms.between >> 10);
	xenon_memory_held_lines();
}

void xenon_memory_log_start(void)
{
	heap_at_log_start = taken_told = xenon_memory_heap_bytes();
	if (memory_log)
	{
		xenon_memory_held_start();
	}
	xenon_memory_totals("log started");
}

static void *limited_sbrk(struct _reent *reent, ptrdiff_t increment)
{
	unsigned char *previous;

	if (!heap_top)
		heap_top = &heap_begin;
	previous = heap_top;
	if (!xenon_rooms_heap_to((uintptr_t)heap_top + (uintptr_t)increment))
	{
		xenon_memory_refused((size_t)increment);
		reent->_errno = ENOMEM;
		return (void *)-1;
	}
	heap_top += increment;
	xenon_memory_taken_changed();
	return previous;
}

/* before the game's own start-up code: nothing has been allocated past what
libxenon's unlimited heap handed out, which this one carries on from */
void xenon_memory_initialize(void)
{
	if (__syscalls.sbrk_r != limited_sbrk)
	{
		heap_top = __syscalls.sbrk_r(_REENT, 0);
		xenon_malloc_open((uintptr_t)&heap_begin, (uintptr_t)heap_top, XENON_HEAP_END);
		__syscalls.sbrk_r = limited_sbrk;
	}
}

/* ---------- the Master Chief Collection's asset window: none on the console */

void *mcc_memory_reserve(uint32_t address, uint32_t size)
{
	(void)address; (void)size;
	return NULL;
}

void mcc_memory_release(void *allocation, uint32_t size)
{
	(void)allocation; (void)size;
}
