/*
XENON_RANDOM.C

Halo 360 FPS (2026-12-24): numbers that nobody can guess. The keys of a run's internet play are made from
them, and what somebody can compute anew is no key.

The Xbox's processor has no source of them that we know of. What we have is its clock, 49.875 million ticks a second, and things that happen when they
like: the packets of the home network, a USB drive's answers, the player's fingers. The last bits of the clock at each of them cannot be known from outside.
They go into a pool of 128 words, and a number is the hash (BLAKE2b, libraries/monocypher) of the whole pool, of what was made before it, of the
clock and of this console's own address. A start alone has some hundred reads of the drive before the network begins; one good bit of each would do.

After each number the pool is replaced by another hash of itself, so that what is in memory later tells nothing of the numbers before.
Until 2026-12-24 this was a line of arithmetic on 32 bits of the clock, good enough to give two consoles two names, and nothing more.
*/

#include "xbox360/layer.h"
#include "xenon_random.h"

#include <stdint.h>
#include <string.h>

#include "libraries/monocypher/monocypher.h"

#define WORDS 128u                 /* a power of two */
#define KEY_SIZE 32u


static struct
{
	volatile uint32_t word[WORDS];
	volatile uint32_t at;          /* the next word that is stirred */
	unsigned char key[KEY_SIZE];   /* what the last number left */
	uint32_t made;
	volatile int lock;
} pool;

#ifdef XENON_RANDOM_CLOCK          
extern uint64_t XENON_RANDOM_CLOCK(void);
static uint64_t clock_ticks(void) { return XENON_RANDOM_CLOCK(); }
#else
static uint64_t clock_ticks(void)
{
	uint32_t upper, lower, again;

	do
	{
		__asm__ volatile("mftbu %0" : "=r"(upper));
		__asm__ volatile("mftbl %0" : "=r"(lower));
		__asm__ volatile("mftbu %0" : "=r"(again));
	}
	while (upper != again);
	return (uint64_t)upper << 32 | lower;
}
#endif

void xenon_random_stir(void)
{
	const uint32_t at = __atomic_fetch_add(&pool.at, 1u, __ATOMIC_RELAXED) % WORDS;
	const uint32_t was = pool.word[at];

	/* (turned, so that the clock's last bits come to stand on others each time round; two threads at one word at once lose one of the two moments) */
	pool.word[at] = (was << 7 | was >> 25) ^ (uint32_t)clock_ticks();
}

/* a hash of everything, for one use, told apart from every other by its number */
static void digest(unsigned char out[64], uint32_t what)
{
	crypto_blake2b_ctx context;
	const uint64_t now = clock_ticks();
	unsigned char card[6] = { 0 };
	uint32_t copy[WORDS];
	unsigned int i;

	for (i = 0; i < WORDS; i++)
		copy[i] = pool.word[i];
	if (sockets_card)
		sockets_card(card);
	crypto_blake2b_init(&context, 64);
	crypto_blake2b_update(&context, pool.key, sizeof(pool.key));
	crypto_blake2b_update(&context, (const unsigned char *)copy, sizeof(copy));
	crypto_blake2b_update(&context, (const unsigned char *)&now, sizeof(now));
	crypto_blake2b_update(&context, card, sizeof(card));
	crypto_blake2b_update(&context, (const unsigned char *)&pool.made, sizeof(pool.made));
	crypto_blake2b_update(&context, (const unsigned char *)&what, sizeof(what));
	crypto_blake2b_final(&context, out);
	crypto_wipe(copy, sizeof(copy));
}

void posix_random_bytes(void *buffer, unsigned int size)
{
	unsigned char *to = buffer, block[64];

	xenon_random_stir();
	/* (a few microseconds, and seldom two at once) */
	while (__atomic_exchange_n(&pool.lock, 1, __ATOMIC_ACQUIRE))
		;
	while (size)
	{
		const unsigned int part = size < sizeof(block) ? size : (unsigned int)sizeof(block);

		pool.made++;
		digest(block, 1);
		memcpy(to, block, part);
		to += part;
		size -= part;
	}
	pool.made++;
	digest(block, 2);
	memcpy(pool.key, block, sizeof(pool.key));
	crypto_wipe(block, sizeof(block));
	__atomic_store_n(&pool.lock, 0, __ATOMIC_RELEASE);
}
