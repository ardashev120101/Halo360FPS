/*
XENON_PALETTE_HASH.H

Halo 360 FPS (2026-12-21): a texture palette's 256 colours as one 32-bit number, asked for by every draw of a texture with a
palette (xenon_d3d.inl, xenon_texture_get). Sixteen words at a time in four chains that do not wait for each other; every
word changes the number wherever it stands (a bit changed anywhere, two words exchanged). The
number only tells palettes apart in the console's own table, so it need not be any other build's.
*/
#ifndef XENON_PALETTE_HASH_H
#define XENON_PALETTE_HASH_H

#ifdef __ALTIVEC__
#include <altivec.h>
#endif

#define XENON_PALETTE_COLOURS 256

static __inline__ unsigned int xenon_palette_fold(const unsigned int lanes[16])
{
	unsigned int hash = 2166136261u;
	int index;

	for (index = 0; index < 16; index++)
		hash = (hash ^ lanes[index]) * 16777619u;
	hash ^= hash >> 15;
	hash *= 2246822519u;
	return hash ^ hash >> 13;
}

/* the plain way: each lane is four chains of one word in sixteen */
static __inline__ unsigned int xenon_palette_hash_plain(const unsigned int *words)
{
	unsigned int lanes[16];
	int index, lane;

	for (lane = 0; lane < 16; lane++)
		lanes[lane] = 0x9E3779B9u * (unsigned int)(lane + 1);
	for (index = 0; index < XENON_PALETTE_COLOURS; index += 16)
		for (lane = 0; lane < 16; lane++)
		{
			const unsigned int mixed = (lanes[lane] ^ words[index + lane]) + 0x9E3779B9u;

			lanes[lane] = (mixed << 7 | mixed >> 25) + mixed;
		}
	return xenon_palette_fold(lanes);
}

static __inline__ unsigned int xenon_palette_hash(const void *palette)
{
#ifdef __ALTIVEC__
	/* (a palette lies on sixteen bytes; one that does not goes the plain way) */
	if (!((unsigned long)palette & 15))
	{
		unsigned int lanes[16] __attribute__((aligned(16)));
		const unsigned int *words = (const unsigned int *)palette;
		const vector unsigned int golden = { 0x9E3779B9u, 0x9E3779B9u, 0x9E3779B9u, 0x9E3779B9u };
		const vector unsigned int turn = vec_splat_u32(7);
		vector unsigned int a = { 0x9E3779B9u, 0x3C6EF372u, 0xDAA66D2Bu, 0x78DDE6E4u };
		vector unsigned int b = { 0x1715609Du, 0xB54CDA56u, 0x5384540Fu, 0xF1BBCDC8u };
		vector unsigned int c = { 0x8FF34781u, 0x2E2AC13Au, 0xCC623AF3u, 0x6A99B4ACu };
		vector unsigned int d = { 0x08D12E65u, 0xA708A81Eu, 0x454021D7u, 0xE3779B90u };
		int index;

		for (index = 0; index < XENON_PALETTE_COLOURS; index += 16)
		{
			a = vec_add(vec_xor(a, vec_ld(0, words + index)), golden);
			b = vec_add(vec_xor(b, vec_ld(16, words + index)), golden);
			c = vec_add(vec_xor(c, vec_ld(32, words + index)), golden);
			d = vec_add(vec_xor(d, vec_ld(48, words + index)), golden);
			a = vec_add(vec_rl(a, turn), a);
			b = vec_add(vec_rl(b, turn), b);
			c = vec_add(vec_rl(c, turn), c);
			d = vec_add(vec_rl(d, turn), d);
		}
		vec_st(a, 0, lanes);
		vec_st(b, 16, lanes);
		vec_st(c, 32, lanes);
		vec_st(d, 48, lanes);
		return xenon_palette_fold(lanes);
	}
#endif
	return xenon_palette_hash_plain((const unsigned int *)palette);
}

#endif
