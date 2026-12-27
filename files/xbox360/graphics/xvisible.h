/* How much of a light can be seen (2026-12-03). The GPU's own pixel counter hangs it, so the depth picture is copied to memory and the processor counts
   there, one frame later, when the GPU has finished with it. Shared by the game's drawing
   (xgpu_visibility.inl) and its test.

   A copy of depth is 32x32 tiles of 4096 bytes (the order of any of the GPU's copies); each
   word holds depth in its top 24 bits and stencil in the low 8 (xsdk docs/HARDWARE.md,
   "Depth resolves"). A line of the processor's cache, 128 bytes, is 16 pixels across by 2 down.

   Written anew 2026-12-22. Until then every pixel was looked at by itself, 7 to 14 ns each, and a light may be as large as the
   screen: the explosions of The Maw's end were counted for 12 ms a picture while the GPU waited for work, Two Betrayals' heavy fight
   for 3.4 (halo_dd92, whole levels). Now:
     - the lines that all the tests need are noted first, their old cache lines thrown away, and the new ones asked for while the
       ones before them are counted;
     - four pixels are compared at a time;
     - of a rectangle of more than XVISIBLE_LOOKED pixels every second, fourth ... line is looked at, evenly over it, and the count is
       that part's, multiplied up. The game makes a number from 0 to 255 of it (rasterizer_lights.c), and moves the light's
       brightness towards that a step at a time: a whole light stays whole, a hidden one hidden, one in between is off by half a step on
       average */
#ifndef XVISIBLE_H
#define XVISIBLE_H
#include <stdint.h>
#include <string.h>
#if defined(__ALTIVEC__) && defined(__powerpc__)
#include <altivec.h>
#define XVISIBLE_VECTORS 1
#undef bool
#undef vector
#undef pixel
#endif

#define XVISIBLE_ACROSS 1280u
#define XVISIBLE_DOWN 720u
#define XVISIBLE_BYTES (1280u * 736u * 4u)
#define XVISIBLE_LINE 128u
#define XVISIBLE_LINES (XVISIBLE_BYTES / XVISIBLE_LINE)
#define XVISIBLE_LOOKED 32768u   /* (pixels of one test that are looked at, at the most: about 1,000 lines) */
#define XVISIBLE_NOTED 8192u     /* lines noted before they are counted */
#define XVISIBLE_AHEAD 12u       /* lines asked for ahead of the one counted: some 1,200 cycles of work, memory takes 500 */

/* one test: the rectangle of whole pixels, and what is asked of each */
struct xvisible_test
{
	int x0, x1, y0, y1;          /* from, and the first past it */
	uint32_t depth;              /* as the copy has it, in the upper 24 bits */
	uint32_t reference, mask;    /* the stencil test's: the reference already masked */
	unsigned int function;       /* a bit each: the reference is less, equal, greater */
	unsigned int every, turn;    /* of each column of lines one in `every` is looked at, `turn` lines higher up in the next column */
};

struct xvisible_sum { uint32_t seen[4], looked[4]; } __attribute__((aligned(16)));

/* the depth a draw at z (0 to 1) has in the buffer */
static uint32_t xvisible_depth(float z)
{
	if (!(z > 0.0f))
		return 0;
	if (z >= 1.0f)
		return 0xFFFFFFu;
	return (uint32_t)((double)z * 16777215.0 + 0.5);
}

/* the first pixel at or past an edge. Pixels' middles are at whole numbers here (libxenon's setting),
   edges are rounded to a sixteenth first: both measured */
static int xvisible_edge(float at, int limit)
{
	int sixteenths;

	if (!(at > 0.0f))
		return 0;
	if (at >= (float)limit)
		return limit;
	sixteenths = (int)(at * 16.0f + 0.5f);
	return (sixteenths + 15) >> 4;
}

/* pixels of the rectangle (in screen pixels, edges at any fraction) at depth z or nearer that pass the stencil test (the GPU's
   numbers: 0 never, 1 less, 2 equal, 3 less or equal, 4 greater, 5 not equal, 6 greater or equal, 7 always; the reference is the
   left side): what drawing the rectangle would have counted */
static void xvisible_set(struct xvisible_test *t, float left, float top, float right, float bottom, float z, unsigned int function,
	unsigned int reference, unsigned int mask)
{
	unsigned int pixels, every = 1;

	t->x0 = xvisible_edge(left, XVISIBLE_ACROSS);
	t->x1 = xvisible_edge(right, XVISIBLE_ACROSS);
	t->y0 = xvisible_edge(top, XVISIBLE_DOWN);
	t->y1 = xvisible_edge(bottom, XVISIBLE_DOWN);
	t->depth = xvisible_depth(z) << 8;
	t->mask = mask & 0xFFu;
	t->reference = reference & mask & 0xFFu;
	t->function = function & 7u;
	pixels = t->x1 > t->x0 && t->y1 > t->y0 ? (unsigned int)(t->x1 - t->x0) * (unsigned int)(t->y1 - t->y0) : 0;
	while (pixels / every > XVISIBLE_LOOKED)
		every *= 2u;
	/* (a line is 16 pixels by 2: with these turns the lines looked at lie as far from one another as they can, 30 pixels for one in 32.
	Rows of them, the first try, met a level horizon all at once: off by 5 of 255) */
	t->every = every;
	t->turn = every <= 4u ? every / 2u : every == 8u ? 3u : every == 16u ? 7u : 13u;
}

/* a line's number in the copy, from its place in lines */
static inline uint32_t xvisible_line(unsigned int across, unsigned int down)
{
	return (((down >> 4) * 40u + (across >> 1)) << 5) | ((down & 15u) << 1) | ((across ^ (down >> 2)) & 1u);
}

static inline unsigned int xvisible_within(int from, int to)
{
	return from <= 0 ? 0u : from >= to ? (unsigned int)to : (unsigned int)from;
}

/* one line, whose first pixel is x, y, into the sums */
#ifdef XVISIBLE_VECTORS
struct xvisible_rule { __vector unsigned int depth, reference, mask, less, equal, more, greater; };

/* a word from memory in every lane (never one just written: the processor would wait for it) */
static inline __vector unsigned int xvisible_all(const uint32_t *word)
{
	const __vector unsigned int v = vec_lde(0, (const unsigned int *)word);

	return vec_splat(vec_perm(v, v, vec_lvsl(0, (const unsigned char *)word)), 0);
}

static const uint32_t xvisible_yes[2][4] __attribute__((aligned(16))) = { { 0, 0, 0, 0 }, { ~0u, ~0u, ~0u, ~0u } };
/* four pixels of which this many are left of the rectangle; and of which this many are left of its end */
static const uint32_t xvisible_from[5][4] __attribute__((aligned(16))) = { { ~0u, ~0u, ~0u, ~0u }, { 0, ~0u, ~0u, ~0u }, { 0, 0, ~0u, ~0u },
	{ 0, 0, 0, ~0u }, { 0, 0, 0, 0 } };
static const uint32_t xvisible_until[5][4] __attribute__((aligned(16))) = { { 0, 0, 0, 0 }, { ~0u, 0, 0, 0 }, { ~0u, ~0u, 0, 0 },
	{ ~0u, ~0u, ~0u, 0 }, { ~0u, ~0u, ~0u, ~0u } };

static inline __vector unsigned int xvisible_passes(const struct xvisible_rule *rule, __vector unsigned int word)
{
	const __vector unsigned int low = vec_sr(vec_splat_u32(-1), vec_splat_u32(-8));   /* (a shift takes the last five bits: 24) */
	const __vector unsigned int there = vec_andc(word, low), value = vec_and(word, rule->mask);
	const __vector unsigned int hidden = vec_sel((__vector unsigned int)vec_cmpgt(rule->depth, there),
		(__vector unsigned int)vec_cmpgt(there, rule->depth), rule->greater);
	const __vector unsigned int stencil = vec_or(vec_or(vec_and((__vector unsigned int)vec_cmpgt(value, rule->reference), rule->less),
		vec_and((__vector unsigned int)vec_cmpeq(value, rule->reference), rule->equal)),
		vec_and((__vector unsigned int)vec_cmpgt(rule->reference, value), rule->more));

	return vec_andc(stencil, hidden);
}
#else
static inline int xvisible_pass(const struct xvisible_test *t, uint32_t word, int greater)
{
	const uint32_t there = word & 0xFFFFFF00u, value = word & t->mask;

	return (greater ? t->depth >= there : t->depth <= there) &&
		(t->function >> (value > t->reference ? 0 : value == t->reference ? 1 : 2) & 1u);
}
#endif

/* the lines noted since the last time, counted */
static void xvisible_look(const unsigned char *copy, const struct xvisible_test *tests, struct xvisible_sum *sums, const uint32_t *noted,
	unsigned int count, int greater)
{
	unsigned int at = 0;

	while (at < count)
	{
		const unsigned int number = noted[at] >> 16;
		const struct xvisible_test *const t = &tests[number];
		struct xvisible_sum *const sum = &sums[number];
#ifdef XVISIBLE_VECTORS
		const struct xvisible_rule rule = { xvisible_all(&t->depth), xvisible_all(&t->reference), xvisible_all(&t->mask),
			vec_ld(0, xvisible_yes[t->function & 1u]), vec_ld(0, xvisible_yes[t->function >> 1 & 1u]),
			vec_ld(0, xvisible_yes[t->function >> 2 & 1u]), vec_ld(0, xvisible_yes[greater != 0]) };
		__vector unsigned int seen = vec_ld(0, sum->seen), looked = vec_ld(0, sum->looked);
#endif

		for (; at < count && noted[at] >> 16 == number; at++)
		{
			const unsigned int across = noted[at] & 127u, down = noted[at] >> 7 & 511u;
			const uint32_t *const line = (const uint32_t *)(const void *)(copy + xvisible_line(across, down) * XVISIBLE_LINE);
			const int x = (int)across * 16, y = (int)down * 2;
			unsigned int word;

#ifdef XVISIBLE_VECTORS
			if (at + XVISIBLE_AHEAD < count)
				__asm__ volatile("dcbt 0,%0" : : "r"(copy + xvisible_line(noted[at + XVISIBLE_AHEAD] & 127u,
					noted[at + XVISIBLE_AHEAD] >> 7 & 511u) * XVISIBLE_LINE));
			if (x >= t->x0 && x + 16 <= t->x1 && y >= t->y0 && y + 2 <= t->y1)
			{
				for (word = 0; word < 32; word += 4)
					seen = vec_sub(seen, xvisible_passes(&rule, vec_ld((int)word * 4, (const unsigned int *)line)));
				looked = vec_add(looked, vec_splat_u32(8));
				continue;
			}
			for (word = 0; word < 32; word += 4)
			{
				/* (four pixels of one row: the two rows by turns) */
				const int left = x + (int)(word >> 3) * 4, row = y + (int)(word >> 2 & 1u);
				const __vector unsigned int inside = vec_and(vec_and(vec_ld(0, xvisible_from[xvisible_within(t->x0 - left, 4)]),
					vec_ld(0, xvisible_until[xvisible_within(t->x1 - left, 4)])), vec_ld(0, xvisible_yes[row >= t->y0 && row < t->y1]));

				seen = vec_sub(seen, vec_and(xvisible_passes(&rule, vec_ld((int)word * 4, (const unsigned int *)line)), inside));
				looked = vec_sub(looked, inside);
			}
#else
			for (word = 0; word < 32; word++)
			{
				const int column = x + (int)(word >> 3) * 4 + (int)(word & 3u), row = y + (int)(word >> 2 & 1u);

				if (column < t->x0 || column >= t->x1 || row < t->y0 || row >= t->y1)
					continue;
				sum->looked[word & 3u]++;
				sum->seen[word & 3u] += (uint32_t)xvisible_pass(t, line[word], greater);
			}
#endif
		}
#ifdef XVISIBLE_VECTORS
		vec_st(seen, 0, sum->seen);
		vec_st(looked, 0, sum->looked);
#endif
	}
}

static inline void xvisible_forget(const unsigned char *line)
{
#if defined(__powerpc__)
	__asm__ volatile("dcbf 0,%0" : : "r"(line));
#else
	(void)line;
#endif
}

/* all tests of a frame: how many pixels of each can be seen. fresh: a bit a line, all 0 (which of the copy's lines the processor
   has thrown its old ones away for); noted: room for XVISIBLE_NOTED words; sums: one a test */
static void xvisible_count(const unsigned char *copy, const struct xvisible_test *tests, unsigned int test_count, int greater,
	uint32_t *fresh, uint32_t *noted, struct xvisible_sum *sums, unsigned int *counts)
{
	unsigned int number, count = 0;

	memset(sums, 0, test_count * sizeof(*sums));
	for (number = 0; number < test_count; number++)
	{
		const struct xvisible_test *t = &tests[number];
		unsigned int across, down;

		if (t->x1 <= t->x0 || t->y1 <= t->y0)
			continue;
		for (across = (unsigned int)t->x0 / 16u; across <= (unsigned int)(t->x1 - 1) / 16u; across++)
			for (down = (unsigned int)t->y0 / 2u + ((0u - (unsigned int)t->y0 / 2u - t->turn * across) & (t->every - 1u));
				down <= (unsigned int)(t->y1 - 1) / 2u; down += t->every)
			{
				const uint32_t line = xvisible_line(across, down);

				if (count == XVISIBLE_NOTED)
				{
#if defined(__powerpc__)
					__asm__ volatile("sync");
#endif
					xvisible_look(copy, tests, sums, noted, count, greater);
					count = 0;
				}
				if (!(fresh[line >> 5] >> (line & 31u) & 1u))
				{
					fresh[line >> 5] |= 1u << (line & 31u);
					xvisible_forget(copy + line * XVISIBLE_LINE);
				}
				noted[count++] = number << 16 | down << 7 | across;
			}
	}
#if defined(__powerpc__)
	__asm__ volatile("sync");
#endif
	xvisible_look(copy, tests, sums, noted, count, greater);
	for (number = 0; number < test_count; number++)
	{
		const struct xvisible_test *t = &tests[number];
		const struct xvisible_sum *s = &sums[number];
		const uint32_t seen = s->seen[0] + s->seen[1] + s->seen[2] + s->seen[3];
		const uint32_t looked = s->looked[0] + s->looked[1] + s->looked[2] + s->looked[3];
		const uint32_t whole = looked ? (uint32_t)(t->x1 - t->x0) * (uint32_t)(t->y1 - t->y0) : 0;

		/* (all of it was looked at, or a part: the same part of the whole) */
		counts[number] = looked == whole ? seen : (unsigned int)(((uint64_t)seen * whole + looked / 2u) / looked);
	}
}
#endif
