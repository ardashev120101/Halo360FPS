/*
XENON_ROOMS.H

Halo 360 FPS (2026-12-24): the heap's large blocks have rooms of their own, from the top of the heap's
memory down; the C library keeps only the small ones, from the bottom up.

Before, it held both: parts of a level (up to 8.6 MB each), pictures, vertices, and among them some 4,000 small blocks. A small block that is
still needed keeps a hole from closing, and the next small one settles in the hole that a large one leaves. After one play of all ten levels on
one start 50 to 85 of its 249 MB were such holes, no one of them large enough for a level's part of 7 MB, and the heap stood at its end
(console one, the night to 2026-12-24).

- A block of XENON_ROOM_LEAST bytes or more is a room of whole pages of 4 KB. Nothing is written beside or into it.
- Unless it was asked for on a border of its own (the graphics chip's pictures), it begins some cache lines after its first page's start, each time
  another number of them. A first-level cache has 256 lines in 64 sets, and the set comes from the address: if all began on a page, the first lines of
  all, their counts and roots, would share two of the 64. It costs 2 KB a block on average.
- It goes into the smallest gap between two rooms that holds it, at the gap's upper end; into none: below the lowest room.
- There is no fixed border. The heap may grow to the lowest room, a room may lie down to the heap's end but for the last XENON_ROOMS_LEFT, which
  stay the small blocks': who asks for a large one can do without it and does (a part read ahead, a picture kept), who asks for a small one cannot.
- Any thread, at any time; one lock around the table and the border, held for a walk over some hundred entries, a few us.
*/
#ifndef XENON_ROOMS_H
#define XENON_ROOMS_H

#include <stddef.h>
#include <stdint.h>

#define XENON_ROOM_LEAST (32u << 10)
#define XENON_ROOMS_LEFT (2u << 20)

struct xenon_rooms_state
{
	uint32_t rooms, bytes;           /* how many there are, and what was asked for in all */
	uint32_t pages_bytes;            /* what they lie in */
	uint32_t gaps, gaps_bytes, largest_gap;
	uint32_t between;                /* from the heap's end to the lowest room */
	uint32_t taken, taken_most;      /* the heap and all from the lowest room up, gaps too: now, and the most since the start */
	uint32_t refused;
	uint32_t next_shift;             /* the bytes after its first page's start at which the next one will begin */
};

/* the heap's memory: from bottom to top, the C library's part of it up to heap_end so far. Before this nothing is a room */
void xenon_rooms_open(uintptr_t bottom, uintptr_t heap_end, uintptr_t top);
/* the C library's heap is to end there: 0: it may not */
int xenon_rooms_heap_to(uintptr_t end);

/* alignment: a power of two; NULL: no room for it, or they are not open yet */
void *xenon_room_take(size_t bytes, size_t alignment);
void xenon_room_give(void *room);
/* the same room with another size, if it need not move: 0: it would have to */
int xenon_room_resize(void *room, size_t bytes);
/* whether a block that is in use is a room (and not the C library's) */
int xenon_room_is(const void *block);
size_t xenon_room_bytes(const void *room);

void xenon_rooms_look(struct xenon_rooms_state *state);
/* how much of the heap's memory is taken: the C library's heap, and all from the lowest room up */
uint32_t xenon_rooms_taken(void);

#endif
