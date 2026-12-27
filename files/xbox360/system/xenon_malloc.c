/*
XENON_MALLOC.C

Halo 360 FPS (2026-12-24): what malloc and its relatives end in on the console. A large block becomes a room (xenon_rooms.h), a small one is
the C library's, as every one was before. The link leads the library's own functions through here (-Wl,--wrap), so this holds for everybody: the game, the layer, libxenon, the library itself.

What the library's functions do to one another matters here. Its calloc and memalign ask malloc and then read or cut up the few bytes that the
library keeps before each of its blocks; a room has none. So calloc is not the library's any more, and memalign's question is judged by what it
would ask malloc for. Its realloc and malloc only call free, with blocks of their own.
*/

#include <errno.h>
#include <reent.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "xenon_rooms.h"

void *__real__malloc_r(struct _reent *reent, size_t bytes);
void *__real__realloc_r(struct _reent *reent, void *block, size_t bytes);
void *__real__memalign_r(struct _reent *reent, size_t alignment, size_t bytes);
void __real__free_r(struct _reent *reent, void *block);
size_t __real__malloc_usable_size_r(struct _reent *reent, void *block);

/* xenon_memory_held.c: who holds what (HALO_XENON_MEMORY_LOG=1) */
void xenon_memory_held_note(void *block, size_t bytes, const void *frame);
void xenon_memory_held_strike(void *block);
/* xenon_memory.c: the log's lines */
void xenon_memory_taken_changed(void);
void xenon_memory_refused(size_t bytes);

/* what the library's memalign adds to its question to malloc, at the most (newlib's mallocr.c: the block's own words, rounded up, and MINSIZE) */
#define MEMALIGN_ADDS 32u

static int rooms_open;

void xenon_malloc_open(uintptr_t bottom, uintptr_t heap_end, uintptr_t top)
{
	xenon_rooms_open(bottom, heap_end, top);
	__atomic_store_n(&rooms_open, 1, __ATOMIC_RELEASE);
}

static int is_large(size_t bytes)
{
	return bytes >= XENON_ROOM_LEAST && __atomic_load_n(&rooms_open, __ATOMIC_ACQUIRE);
}

static void *room(struct _reent *reent, size_t bytes, size_t alignment)
{
	void *const block = xenon_room_take(bytes ? bytes : 1, alignment);

	if (block)
		xenon_memory_taken_changed();
	else
	{
		xenon_memory_refused(bytes);
		reent->_errno = ENOMEM;
	}
	return block;
}

static void *take(struct _reent *reent, size_t bytes)
{
	return is_large(bytes) ? room(reent, bytes, 0) : __real__malloc_r(reent, bytes);
}

static void give(struct _reent *reent, void *block)
{
	if (!xenon_room_is(block))
	{
		__real__free_r(reent, block);
		return;
	}
	xenon_room_give(block);
	xenon_memory_taken_changed();
}

void *__wrap__malloc_r(struct _reent *reent, size_t bytes)
{
	void *const block = take(reent, bytes);

	xenon_memory_held_note(block, bytes, __builtin_frame_address(0));
	return block;
}

void *__wrap__calloc_r(struct _reent *reent, size_t count, size_t size)
{
	size_t bytes;
	void *block;

	if (__builtin_mul_overflow(count, size, &bytes))
	{
		reent->_errno = ENOMEM;
		return NULL;
	}
	block = take(reent, bytes);
	if (block)
		memset(block, 0, bytes);
	xenon_memory_held_note(block, bytes, __builtin_frame_address(0));
	return block;
}

void *__wrap__memalign_r(struct _reent *reent, size_t alignment, size_t bytes)
{
	void *const block = is_large(bytes + alignment + MEMALIGN_ADDS) && bytes + alignment >= bytes ? room(reent, bytes, alignment) :
		__real__memalign_r(reent, alignment, bytes);

	xenon_memory_held_note(block, bytes, __builtin_frame_address(0));
	return block;
}

void __wrap__free_r(struct _reent *reent, void *block)
{
	if (!block)
		return;
	xenon_memory_held_strike(block);
	give(reent, block);
}

void *__wrap__realloc_r(struct _reent *reent, void *block, size_t bytes)
{
	const int was_room = block && xenon_room_is(block);
	void *other;

	if (!block)
		other = take(reent, bytes);
	else if (!was_room && !is_large(bytes))
		/* (one that moves is struck off by the free inside) */
		other = __real__realloc_r(reent, block, bytes);
	else if (was_room && is_large(bytes) && xenon_room_resize(block, bytes))
		other = block;
	else
	{
		const size_t held = was_room ? xenon_room_bytes(block) : __real__malloc_usable_size_r(reent, block);

		other = take(reent, bytes);
		if (other)
		{
			memcpy(other, block, held < bytes ? held : bytes);
			xenon_memory_held_strike(block);
			give(reent, block);
		}
	}
	xenon_memory_held_note(other, bytes, __builtin_frame_address(0));
	return other;
}

size_t __wrap__malloc_usable_size_r(struct _reent *reent, void *block)
{
	return block && xenon_room_is(block) ? xenon_room_bytes(block) : __real__malloc_usable_size_r(reent, block);
}
