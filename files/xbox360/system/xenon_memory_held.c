/*
XENON_MEMORY_HELD.C

Halo 360 FPS (2026-12-23): who holds the heap's memory at its fullest (HALO_XENON_MEMORY_LOG=1).

xenon_memory.c tells of each time the heap grows by 1 MB or more, and who asked then. That leaves out what found place in a hole, all that is
smaller, and what has been given back since. Here every block is noted with those who asked for it (the return addresses up the stack) and struck
off when it is given back, and each time the sum is higher than ever, by 1 MB or more, it is kept what each of them held then. The log tells of that
moment with every status line while it still changes.

Every request comes by here (xenon_malloc.c). Without the setting each asks one word more than before.
*/

#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "xbox360/places.h"   /* XENON_STACK_ADDRESS */

#define CALLERS 8
#define OWNERS 2048u               /* powers of two */
#define BLOCKS (1u << 17)
#define STEP (1024u * 1024)        /* the fullest moment, to 1 MB */
#define TOLD 60

struct owner
{
	uint32_t callers[CALLERS];     /* the first is 0: a free place */
	uint32_t bytes, blocks;
	uint32_t bytes_fullest, blocks_fullest;
};
struct block { uintptr_t at; uint32_t bytes, owner; };

static struct owner *owners;       /* NULL: nothing is noted */
static struct block *blocks;
static uint32_t block_count, bytes_now, not_noted;
static struct { uint32_t bytes, blocks, not_noted, told; } fullest;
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

/* ---------- the blocks: a table with open places, never more than three quarters full */

#define HOME(at) ((uint32_t)((at) >> 3) * 2654435761u >> 15)

static struct block *block_place(uintptr_t at)
{
	uint32_t place = HOME(at);

	while (blocks[place].at && blocks[place].at != at)
		place = (place + 1) & (BLOCKS - 1);
	return &blocks[place];
}

static void block_strike(void *block)
{
	struct block *const found = block_place((uintptr_t)block);
	uint32_t hole = (uint32_t)(found - blocks), next = hole;

	if (!found->at)
		return;     /* (from before the log began, or not noted) */
	owners[found->owner].bytes -= found->bytes;
	owners[found->owner].blocks--;
	bytes_now -= found->bytes;
	block_count--;
	/* (those that had to go further because of it move up) */
	for (;;)
	{
		next = (next + 1) & (BLOCKS - 1);
		if (!blocks[next].at)
			break;
		if (((next - HOME(blocks[next].at)) & (BLOCKS - 1)) < ((next - hole) & (BLOCKS - 1)))
			continue;
		blocks[hole] = blocks[next];
		hole = next;
	}
	blocks[hole].at = 0;
}

static uint32_t owner_of(const uint32_t callers[CALLERS])
{
	uint32_t hash = 0, place, tries, k;

	for (k = 0; k < CALLERS; k++)
		hash = (hash ^ callers[k]) * 16777619u;
	for (tries = 0, place = (hash >> 8) & (OWNERS - 1); tries < OWNERS; tries++, place = (place + 1) & (OWNERS - 1))
	{
		if (!owners[place].callers[0])
			memcpy(owners[place].callers, callers, sizeof(owners[place].callers));
		if (!memcmp(owners[place].callers, callers, sizeof(owners[place].callers)))
			return place;
	}
	return OWNERS;
}

static void block_note(void *block, size_t bytes, const uintptr_t *frame)
{
	uint32_t callers[CALLERS] = { 0 }, owner, k;
	struct block *place;

	/* (each function's frame begins with the address of its caller's, whose second word is where it goes back to) */
	for (k = 0; k < CALLERS; k++)
	{
		const uintptr_t *next = (const uintptr_t *)frame[0];

		if (next <= frame || !XENON_STACK_ADDRESS(next) || ((uintptr_t)next & 7))
			break;
		callers[k] = next[1];
		frame = next;
	}
	enter();
	block_strike(block);
	owner = callers[0] && block_count < BLOCKS / 4 * 3 ? owner_of(callers) : OWNERS;
	if (owner == OWNERS)
		not_noted++;
	else
	{
		place = block_place((uintptr_t)block);
		place->at = (uintptr_t)block, place->bytes = (uint32_t)bytes, place->owner = owner;
		owners[owner].bytes += (uint32_t)bytes;
		owners[owner].blocks++;
		bytes_now += (uint32_t)bytes;
		block_count++;
		if (bytes_now >= fullest.bytes + STEP)
		{
			for (k = 0; k < OWNERS; k++)
				owners[k].bytes_fullest = owners[k].bytes, owners[k].blocks_fullest = owners[k].blocks;
			fullest.bytes = bytes_now, fullest.blocks = block_count, fullest.not_noted = not_noted;
		}
	}
	leave();
}

/* ---------- from every request (xenon_malloc.c) */

void xenon_memory_held_note(void *block, size_t bytes, const void *frame)
{
	if (owners && block)
		block_note(block, bytes, frame);
}

/* (before it is given back: another thread may have it the moment after) */
void xenon_memory_held_strike(void *block)
{
	if (!owners || !block)
		return;
	enter();
	block_strike(block);
	leave();
}

/* ---------- the log */

void xenon_memory_held_start(void)
{
	struct owner *room = calloc(OWNERS, sizeof(*room));

	blocks = calloc(BLOCKS, sizeof(*blocks));
	if (!room || !blocks)
	{
		printf("xenon: memory: no room to note who holds what\n");
		return;
	}
	__atomic_store_n(&owners, room, __ATOMIC_RELEASE);
}

/* the fullest moment, if it is another one than was told of last */
void xenon_memory_held_lines(void)
{
	static struct owner told[TOLD];
	uint32_t count = 0, k, n, rest_bytes = 0, rest_blocks = 0, askers = 0, all, all_blocks, lost;

	if (!owners || fullest.bytes == fullest.told)
		return;
	enter();
	fullest.told = all = fullest.bytes, all_blocks = fullest.blocks, lost = fullest.not_noted;
	for (k = 0; k < OWNERS; k++)
	{
		struct owner one = owners[k];

		if (!one.bytes_fullest)
			continue;
		askers++;
		/* (the largest first; who falls off the end goes to the rest) */
		for (n = 0; n < count; n++)
			if (one.bytes_fullest > told[n].bytes_fullest)
			{
				struct owner next = told[n];

				told[n] = one, one = next;
			}
		if (count < TOLD)
			told[count++] = one;
		else
			rest_bytes += one.bytes_fullest, rest_blocks += one.blocks_fullest;
	}
	leave();
	printf("xenon: memory: held at the fullest: %lu KB in %lu blocks, by %lu askers (%lu blocks not noted)\n", (unsigned long)all >> 10,
		(unsigned long)all_blocks, (unsigned long)askers, (unsigned long)lost);
	for (n = 0; n < count; n++)
	{
		char text[CALLERS * 9 + 1];
		int at = 0;

		text[0] = 0;
		for (k = 0; k < CALLERS && told[n].callers[k]; k++)
			at += snprintf(text + at, sizeof(text) - at, " %lx", (unsigned long)told[n].callers[k]);
		printf("xenon: memory: held: %lu KB in %lu blocks, from%s\n", (unsigned long)told[n].bytes_fullest >> 10, (unsigned long)told[n].blocks_fullest, text);
	}
	printf("xenon: memory: held: the rest: %lu KB in %lu blocks\n", (unsigned long)rest_bytes >> 10, (unsigned long)rest_blocks);
}
