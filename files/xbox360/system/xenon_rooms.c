/*
XENON_ROOMS.C

Halo 360 FPS: the heap's large blocks (xenon_rooms.h). It only gives out addresses: the memory itself is never touched here.
*/

#include <stdio.h>
#include <string.h>

#include "xenon_rooms.h"

#define PAGE 4096u
#define LINE 128u
#define ROOMS 2048u

struct room { uintptr_t at, end, block; uint32_t bytes; };   /* its pages, and where in the first of them the block begins */

static struct room rooms[ROOMS];      /* the lowest first; between two there may be a gap, below the first lies the heap */
static uint32_t room_count, bytes_now, refused, shift;
static uintptr_t heap_bottom, heap_end, rooms_top;
static uintptr_t lowest;              /* the first room's begin, or rooms_top; read without the lock: the heap never reaches it (xenon_room_is) */
static uint32_t taken_most;
static volatile int lock;

static void enter(void)
{
	while (__atomic_exchange_n(&lock, 1, __ATOMIC_ACQUIRE))
		while (__atomic_load_n(&lock, __ATOMIC_RELAXED))
			;
}

static void leave(void)
{
	__atomic_store_n(&lock, 0, __ATOMIC_RELEASE);
}

uint32_t xenon_rooms_taken(void)
{
	return (uint32_t)(heap_end - heap_bottom + (rooms_top - lowest));
}

/* (with the lock: whenever one of the two ends has moved) */
static void ends_moved(void)
{
	__atomic_store_n(&lowest, room_count ? rooms[0].at : rooms_top, __ATOMIC_RELEASE);
	if (xenon_rooms_taken() > taken_most)
		taken_most = xenon_rooms_taken();
}

static uintptr_t gap_end(uint32_t below)
{
	return below + 1 < room_count ? rooms[below + 1].at : rooms_top;
}

/* the room whose block begins there, or room_count */
static uint32_t room_of(uintptr_t block)
{
	uint32_t from = 0, to = room_count;

	while (from < to)
	{
		uint32_t middle = (from + to) / 2;

		if (rooms[middle].block < block)
			from = middle + 1;
		else
			to = middle;
	}
	return from < room_count && rooms[from].block == block ? from : room_count;
}

static uintptr_t whole_pages(size_t bytes)
{
	return ((uintptr_t)bytes + PAGE - 1) & ~(uintptr_t)(PAGE - 1);
}

void xenon_rooms_open(uintptr_t bottom, uintptr_t end, uintptr_t top)
{
	enter();
	heap_bottom = bottom, heap_end = end, rooms_top = top & ~(uintptr_t)(PAGE - 1);
	ends_moved();
	leave();
}

int xenon_rooms_heap_to(uintptr_t end)
{
	int may;

	enter();
	may = end <= lowest;
	if (may)
	{
		heap_end = end;
		ends_moved();
	}
	leave();
	return may;
}

void *xenon_room_take(size_t bytes, size_t alignment)
{
	const uintptr_t mask = ~(uintptr_t)((alignment > PAGE ? alignment : PAGE) - 1);
	uintptr_t at = 0, left_over = (uintptr_t)-1, size;
	uint32_t place = 0, after, k;

	/* (rooms_top is 0 until they are open) */
	if (!bytes || !rooms_top || bytes > rooms_top - heap_bottom - PAGE)
		return NULL;
	enter();
	after = alignment > LINE ? 0 : shift;
	size = whole_pages(bytes + after);
	for (k = 0; k < room_count; k++)
	{
		const uintptr_t from = rooms[k].end, to = gap_end(k);

		if (to - from < size || to - from - size > left_over || ((to - size) & mask) < from)
			continue;
		at = (to - size) & mask, left_over = to - from - size, place = k + 1;
	}
	if (!at && lowest - heap_end >= size + XENON_ROOMS_LEFT && ((lowest - size) & mask) >= heap_end + XENON_ROOMS_LEFT)
		at = (lowest - size) & mask, place = 0;
	if (!at || room_count == ROOMS)
	{
		refused++;
		leave();
		return NULL;
	}
	memmove(&rooms[place + 1], &rooms[place], (room_count - place) * sizeof(rooms[0]));
	rooms[place].at = at, rooms[place].end = at + size, rooms[place].block = at + after, rooms[place].bytes = (uint32_t)bytes;
	room_count++;
	if (alignment <= LINE)
		shift = (shift + LINE) % PAGE;
	bytes_now += (uint32_t)bytes;
	ends_moved();
	leave();
	return (void *)(at + after);
}

void xenon_room_give(void *room)
{
	uint32_t place;

	enter();
	place = room_of((uintptr_t)room);
	if (place < room_count)
	{
		bytes_now -= rooms[place].bytes;
		room_count--;
		memmove(&rooms[place], &rooms[place + 1], (room_count - place) * sizeof(rooms[0]));
		ends_moved();
		leave();
		return;
	}
	leave();
	printf("xenon: rooms: FAULT: %08lx was given back and is none\n", (unsigned long)(uintptr_t)room);
}

int xenon_room_resize(void *room, size_t bytes)
{
	uint32_t place;
	int fits;

	if (!bytes || bytes > rooms_top - heap_bottom - PAGE)
		return 0;
	enter();
	place = room_of((uintptr_t)room);
	fits = place < room_count && gap_end(place) - rooms[place].at >= whole_pages(rooms[place].block - rooms[place].at + bytes);
	if (fits)
	{
		bytes_now += (uint32_t)bytes - rooms[place].bytes;
		rooms[place].end = rooms[place].at + whole_pages(rooms[place].block - rooms[place].at + bytes), rooms[place].bytes = (uint32_t)bytes;
	}
	leave();
	return fits;
}

int xenon_room_is(const void *block)
{
	/* (the heap's end is never above the lowest room, and neither passes a block that is in use: no lock) */
	return rooms_top && (uintptr_t)block >= __atomic_load_n(&lowest, __ATOMIC_ACQUIRE) && (uintptr_t)block < rooms_top;
}

size_t xenon_room_bytes(const void *room)
{
	uint32_t place;
	size_t bytes;

	enter();
	place = room_of((uintptr_t)room);
	bytes = place < room_count ? rooms[place].bytes : 0;
	leave();
	return bytes;
}

void xenon_rooms_look(struct xenon_rooms_state *state)
{
	uint32_t k;

	memset(state, 0, sizeof(*state));
	enter();
	for (k = 0; k < room_count; k++)
	{
		const uint32_t gap = (uint32_t)(gap_end(k) - rooms[k].end);

		state->pages_bytes += (uint32_t)(rooms[k].end - rooms[k].at);
		state->gaps += gap != 0, state->gaps_bytes += gap;
		if (gap > state->largest_gap)
			state->largest_gap = gap;
	}
	state->rooms = room_count, state->bytes = bytes_now, state->refused = refused, state->next_shift = shift;
	state->between = (uint32_t)(lowest - heap_end);
	state->taken = xenon_rooms_taken(), state->taken_most = taken_most;
	leave();
}
