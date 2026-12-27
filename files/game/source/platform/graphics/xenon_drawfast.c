/*
XENON_DRAWFAST.C

Halo 360 FPS experiment "drawfast" (2026-12-09): the vector
versions of two hot loops of the console's drawing layer (xenon_drawfast.h has
the setting and its bits). Built for the console only. The installed game's
build is generic 32-bit PowerPC, without the vector unit; the AltiVec builds
(-mcpu=970 -maltivec) compile
the whole game for it. These functions carry a target attribute, so they use
the vector unit in either build, and they use only integer vector instructions
the Xbox 360's unit has (no vmul*, vmsum*, vsum*;
check each build's machine code) and only
the vector registers a call may change (v0-v19).

Also compiled into the bench (DRAWFAST_BENCH),
which checks each one against the code it replaces on the console.
*/

#if defined(HALO_XENON) || defined(DRAWFAST_BENCH)

#include "xenon_drawfast.h"

typedef unsigned int df_v4u __attribute__((vector_size(16)));
typedef unsigned short df_v8u16 __attribute__((vector_size(16)));
typedef unsigned char df_v16u8 __attribute__((vector_size(16)));
typedef int df_v4i __attribute__((vector_size(16)));

#define DF_VMX __attribute__((target("altivec"), noinline))

#ifndef DRAWFAST_BENCH
#include <stdlib.h>

/* the setting: a sum of the bits in xenon_drawfast.h, read once */
void platform_log(const char *format, ...);

long xenon_drawfast_bits = -1;

long xenon_drawfast_read(void)
{
	const char *setting = getenv("HALO_XENON_DRAWFAST");
	long bits = setting ? atol(setting) : 0;

	if (bits < 0)
		bits = 0;
	if (bits)
		platform_log("xenon: drawfast %ld (HALO_XENON_DRAWFAST: 1 index ranges, 2 vertex part sums, 4 visibility "
			"items, 8 batch lines, 16 decal colours, 32 check)", bits);
	xenon_drawfast_bits = bits;
	return bits;
}
#endif

/* ---------- 1. an indexed draw's index range */

DF_VMX void xenon_df_index_range(const unsigned short *indices, unsigned long count, unsigned long *smallest,
	unsigned long *largest)
{
	const unsigned short *at = indices, *end = indices + count;
	unsigned long low = 0xffff, high = 0;

	/* up to the first 16-byte boundary a word at a time */
	while (at < end && ((unsigned long)at & 15))
	{
		if (*at < low)
			low = *at;
		if (*at > high)
			high = *at;
		at++;
	}
	if (end - at >= 16)
	{
		df_v8u16 low0 = { 0xffff, 0xffff, 0xffff, 0xffff, 0xffff, 0xffff, 0xffff, 0xffff }, low1 = low0;
		df_v8u16 high0 = { 0, 0, 0, 0, 0, 0, 0, 0 }, high1 = high0;
		unsigned short lows[8] __attribute__((aligned(16))), highs[8] __attribute__((aligned(16)));
		int lane;

		/* two vectors a turn, two of each so that the next turn need not wait for this one */
		for (; end - at >= 16; at += 16)
		{
			df_v8u16 a = *(const df_v8u16 *)at, b = *(const df_v8u16 *)(at + 8);

			low0 = __builtin_altivec_vminuh(low0, a);
			high0 = __builtin_altivec_vmaxuh(high0, a);
			low1 = __builtin_altivec_vminuh(low1, b);
			high1 = __builtin_altivec_vmaxuh(high1, b);
		}
		*(df_v8u16 *)lows = __builtin_altivec_vminuh(low0, low1);
		*(df_v8u16 *)highs = __builtin_altivec_vmaxuh(high0, high1);
		for (lane = 0; lane < 8; lane++)
		{
			if (lows[lane] < low)
				low = lows[lane];
			if (highs[lane] > high)
				high = highs[lane];
		}
	}
	for (; at < end; at++)
	{
		if (*at < low)
			low = *at;
		if (*at > high)
			high = *at;
	}
	*smallest = low;
	*largest = high;
}

/* ---------- 2. the kept vertices' part sums

Each part keeps eight 32-bit lanes. The word at place i of a 64-word block goes to lane (i >> 2 & 1) * 4 +
(i & 3), and a lane takes a word as: s += w; s ^= s >> 7; s = s rotated left 13. Each of the three is one to one
in s for a given w, and s + w is one to one in w for a given s, so a range whose words differ in one place
always gives a different lane. The part's sum is FNV-1a over its eight lanes (once a part, not once a word).
Two vector accumulators a part (lanes 0-3, 4-7), taken in turn, so one step need not wait for the one before.
*/
#define DF_LANES 8

static unsigned int df_step(unsigned int s, unsigned int w)
{
	s += w;
	s ^= s >> 7;
	return (s << 13) | (s >> 19);
}

static void df_lanes_start(unsigned int *lanes)
{
	int k;

	for (k = 0; k < DF_LANES; k++)
		lanes[k] = 2166136261u + (unsigned int)k * 0x9e3779b9u;
}

static unsigned long df_lanes_end(const unsigned int *lanes)
{
	unsigned int h = 2166136261u;
	int k;

	for (k = 0; k < DF_LANES; k++)
		h = (h ^ lanes[k]) * 16777619u;
	return h;
}

void xenon_df_parts_reference(const unsigned long *base, const unsigned long *bytes, int part, unsigned long *out)
{
	unsigned int lanes[16][DF_LANES];
	int stream, one;

	for (one = 0; one < 16; one++)
		df_lanes_start(lanes[one]);
	for (stream = 0; stream < 2; stream++)
	{
		const unsigned int *words = (const unsigned int *)base[stream];
		unsigned long count = bytes[stream] / 4, index;

		for (index = 0; index < count; index++)
		{
			unsigned long block = index >> 6, i = index & 63;

			if (part < 0 || (long)(block & 15) == part)
				lanes[block & 15][(i >> 2 & 1) * 4 + (i & 3)] = df_step(lanes[block & 15][(i >> 2 & 1) * 4 + (i & 3)], words[index]);
		}
	}
	for (one = 0; one < 16; one++)
		if (part < 0 || part == one)
			out[one] = df_lanes_end(lanes[one]);
}

/* one block of n words (n <= 64) from at into a part's two accumulators. perm: lvsl of the stream's base
(every block of a stream is as far off a 16-byte boundary as its base). The loads are of the aligned 16 bytes
holding a group's first byte and of those holding its last, so nothing outside the words is read */
static __inline__ __attribute__((target("altivec"), always_inline)) void df_block(const unsigned int *at, unsigned long n,
	df_v16u8 perm, unsigned int *lanes)
{
	df_v4u a = *(df_v4u *)lanes, b = *(df_v4u *)(lanes + 4);
	const df_v4u seven = { 7, 7, 7, 7 }, thirteen = { 13, 13, 13, 13 };
	unsigned long groups = n >> 2, g, i;

	for (g = 0; g + 1 < groups; g += 2)
	{
		const unsigned char *p = (const unsigned char *)(at + 4 * g);
		df_v4u w0 = (df_v4u)__builtin_altivec_vperm_4si((df_v4i)__builtin_altivec_lvx(0, p),
			(df_v4i)__builtin_altivec_lvx(15, p), (df_v16u8)perm);
		df_v4u w1 = (df_v4u)__builtin_altivec_vperm_4si((df_v4i)__builtin_altivec_lvx(16, p),
			(df_v4i)__builtin_altivec_lvx(31, p), (df_v16u8)perm);

		a += w0;
		b += w1;
		a ^= (a >> seven);
		b ^= (b >> seven);
		a = (df_v4u)__builtin_altivec_vrlw((df_v4i)a, (df_v4i)thirteen);
		b = (df_v4u)__builtin_altivec_vrlw((df_v4i)b, (df_v4i)thirteen);
	}
	if (g < groups)
	{
		const unsigned char *p = (const unsigned char *)(at + 4 * g);
		df_v4u w0 = (df_v4u)__builtin_altivec_vperm_4si((df_v4i)__builtin_altivec_lvx(0, p),
			(df_v4i)__builtin_altivec_lvx(15, p), (df_v16u8)perm);

		a += w0;
		a ^= (a >> seven);
		a = (df_v4u)__builtin_altivec_vrlw((df_v4i)a, (df_v4i)thirteen);
		g++;
	}
	*(df_v4u *)lanes = a;
	*(df_v4u *)(lanes + 4) = b;
	/* the last words that do not fill a group: one at a time, into their lanes */
	for (i = groups * 4; i < n; i++)
		lanes[(i >> 2 & 1) * 4 + (i & 3)] = df_step(lanes[(i >> 2 & 1) * 4 + (i & 3)], at[i]);
}

DF_VMX void xenon_df_parts(const unsigned long *base, const unsigned long *bytes, int part, unsigned long *out)
{
	unsigned int lanes[16][DF_LANES] __attribute__((aligned(16)));
	int stream, one, first = part < 0 ? 0 : part, last = part < 0 ? 15 : part;

	for (one = first; one <= last; one++)
		df_lanes_start(lanes[one]);
	for (stream = 0; stream < 2; stream++)
	{
		const unsigned int *words = (const unsigned int *)base[stream];
		unsigned long count = bytes[stream] / 4, block, step = part < 0 ? 64 : 1024;
		df_v16u8 perm;

		if (!count)
			continue;
		perm = (df_v16u8)__builtin_altivec_lvsl(0, (const unsigned char *)words);
		for (block = part < 0 ? 0 : (unsigned long)part << 6; block < count; block += step)
		{
			unsigned long n = count - block < 64 ? count - block : 64;
			const unsigned char *next = (const unsigned char *)(words + block + step);

			/* (the next block's lines asked for now: a touch never faults) */
			__asm__ volatile("dcbt 0,%0" : : "r"(next));
			__asm__ volatile("dcbt 0,%0" : : "r"(next + 128));
			__asm__ volatile("dcbt 0,%0" : : "r"(next + 255));
			df_block(words + block, n, perm, lanes[(block >> 6) & 15]);
		}
	}
	for (one = first; one <= last; one++)
		out[one] = df_lanes_end(lanes[one]);
}

#ifndef DRAWFAST_BENCH
/* ---------- the game's calls, with HALO_XENON_DRAWFAST's 32 (check): each answer also made by the code it replaces
(the index scan of xenon_d3d_draw; the part sums' plain-C reference), the disagreements counted and logged every
65,536 calls */
static unsigned long df_index_calls, df_index_wrong, df_parts_calls, df_parts_wrong;

void xenon_df_index_range_game(const unsigned short *indices, unsigned long count, unsigned long *smallest,
	unsigned long *largest)
{
	xenon_df_index_range(indices, count, smallest, largest);
	if (xenon_drawfast_on(XENON_DF_CHECK))
	{
		unsigned long low, high;

		xenon_df_index_range_plain(indices, count, &low, &high);
		df_index_wrong += low != *smallest || high != *largest;
		if (++df_index_calls % 65536 == 0)
			platform_log("xenon: drawfast check: index ranges %lu, %lu differ", df_index_calls, df_index_wrong);
	}
}

void xenon_df_parts_game(const unsigned long *base, const unsigned long *bytes, int part, unsigned long *out)
{
	xenon_df_parts(base, bytes, part, out);
	if (xenon_drawfast_on(XENON_DF_CHECK))
	{
		unsigned long reference[16];
		int one;

		xenon_df_parts_reference(base, bytes, part, reference);
		for (one = 0; one < 16; one++)
			if (part < 0 || part == one)
				df_parts_wrong += reference[one] != out[one];
		if (++df_parts_calls % 65536 == 0)
			platform_log("xenon: drawfast check: part sums %lu calls, %lu parts differ", df_parts_calls, df_parts_wrong);
	}
}
#endif

/* ---------- 8. a batch's room, cleared a line at a time as it is taken

The batch is filled from its start, an item after another, with nothing written past an item's end. So a
128-byte line that begins inside an item was cleared by dcbz when that item was taken (this function, for every
item of the fill), and the part of it after that item is still nought when the next item is taken. dcbz makes
the line the cache's without reading it from memory, which plain stores into a line not in the cache must do.
The line the batch begins in is not the batch's alone (malloc's room before it), and a line that would run past
the batch's end is not either: those bytes are cleared with stores instead. */
void xenon_df_claim(unsigned char *base, unsigned long used, unsigned long bytes, unsigned long limit)
{
	unsigned char *start = base + used, *end = start + bytes, *stop = base + limit, *at;
	unsigned char *line = (unsigned char *)(((unsigned long)start + 127) & ~127UL);

	/* the first line, when it begins before the batch: by stores */
	if (line - 128 < base)
		for (at = start; at < line && at < end; at++)
			*at = 0;
	/* every line that begins inside the item (lines past the batch's end: their part inside it, by stores) */
	for (; line < end; line += 128)
	{
		if (line + 128 <= stop)
			__asm__ volatile("dcbz 0,%0" : : "r"(line) : "memory");
		else
			for (at = line; at < stop; at++)
				*at = 0;
	}
}

#endif
