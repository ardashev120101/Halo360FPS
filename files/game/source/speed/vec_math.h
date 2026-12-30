/*
VEC_MATH.H

Halo 360 FPS (2026-12-28): what the vector versions of the game's functions share (vec_bounds.c, vec_pose.c, vec_boxes.c). For those files
alone.

The game is compiled with -ffp-contract=off: every product and every sum is rounded by itself. So here: a product is vmaddfp with -0 added
(one rounding, as fmuls; a nought keeps its sign), a sum vaddfp, a difference vsubfp, in the order of the game's own source. The vector unit
counts numbers below 2^-126 as nought (non-Java mode, as the console starts every thread; VRSAVE is not used); each file says why no such
number can change what it gives.

A few functions count what they looked at (looked_at, left, boxes), for the tests' records. The counts stay in everybody's program, where nobody
reads them: so what runs there is the very machine code that was tested.
*/
#ifndef __VEC_MATH_H
#define __VEC_MATH_H

/* a function that is never put in line. The five and what they call: in the program with the tests they have more callers than in everybody's, where the compiler put a frame's loop and
the boxes' preparation into their one caller each, so that players would have run other machine code than the one that all the tests ran on (seen 2026-12-29) */
#define VEC_ALONE __attribute__((noinline))
#include <altivec.h>

typedef __vector float vf;
typedef __vector unsigned int vu;
typedef __vector signed int vi;
typedef __vector signed short vs;
typedef __vector unsigned char vb;

#define VEC_INLINE static __inline__ __attribute__((always_inline))

/* a vector of one bit pattern in every lane */
#define VEC_BITS(x) ((vu){ (x), (x), (x), (x) })
/* a power of two as its bits: 2^N */
#define VEC_POWER_BITS(n) ((unsigned)((n) + 127) << 23)

VEC_INLINE vf vec_product(vf a, vf b)
{
	return vec_madd(a, b, (vf)VEC_BITS(0x80000000u));
}

/* a cache line asked for (dcbt, which clang leaves out for this processor's flags); it never traps */
VEC_INLINE void vec_touch(void const *address)
{
	__asm__ volatile("dcbt 0, %0" : : "r"(address));
}

/* the 12 bytes at p in lanes 0 to 2 (lane 3 is any number); only lines that hold some of those 12 bytes are read */
VEC_INLINE vf vec_load12(float const *p)
{
	return vec_perm(vec_ld(0, p), vec_ld(11, p), vec_lvsl(0, p));
}

/* every lane all ones: the branch is on the vector compare's own condition bits, no number leaves the vector unit */
VEC_INLINE int vec_every(vu mask)
{
	return vec_all_eq(mask, VEC_BITS(0xffffffffu));
}

/* some lane of `mask` under `lanes` not nought */
VEC_INLINE int vec_some(vu mask, vu lanes)
{
	return vec_any_ne(vec_and(mask, lanes), VEC_BITS(0));
}

#define VEC_LANE(k) ((vu){ (k) == 0 ? ~0u : 0, (k) == 1 ? ~0u : 0, (k) == 2 ? ~0u : 0, (k) == 3 ? ~0u : 0 })

/* two vectors' first or last halves, lane by lane in turn (words and 16-bit halves). Written out as the instructions they are: clang turns merges of merges
into permutes, each with a mask of its own, eight for one turn, and these push everything else out of the registers (2026-12-28, the gauge) */
VEC_INLINE vf vec_first_words(vf a, vf b)
{
	vf r;

	__asm__("vmrghw %0,%1,%2" : "=v"(r) : "v"(a), "v"(b));
	return r;
}

VEC_INLINE vf vec_last_words(vf a, vf b)
{
	vf r;

	__asm__("vmrglw %0,%1,%2" : "=v"(r) : "v"(a), "v"(b));
	return r;
}

VEC_INLINE vs vec_first_halves(vs a, vs b)
{
	vs r;

	__asm__("vmrghh %0,%1,%2" : "=v"(r) : "v"(a), "v"(b));
	return r;
}

VEC_INLINE vs vec_last_halves(vs a, vs b)
{
	vs r;

	__asm__("vmrglh %0,%1,%2" : "=v"(r) : "v"(a), "v"(b));
	return r;
}

/* four vectors turned: row k holds lane k of a, b, c, d */
#define VEC_TURN(a, b, c, d, row0, row1, row2, row3) \
	do \
	{ \
		vf const turn_a = (a), turn_b = (b), turn_c = (c), turn_d = (d); \
		vf const turn_ac_first = vec_first_words(turn_a, turn_c), turn_bd_first = vec_first_words(turn_b, turn_d); \
		vf const turn_ac_last = vec_last_words(turn_a, turn_c), turn_bd_last = vec_last_words(turn_b, turn_d); \
		(row0) = vec_first_words(turn_ac_first, turn_bd_first); \
		(row1) = vec_last_words(turn_ac_first, turn_bd_first); \
		(row2) = vec_first_words(turn_ac_last, turn_bd_last); \
		(row3) = vec_last_words(turn_ac_last, turn_bd_last); \
	} while (0)

#endif
