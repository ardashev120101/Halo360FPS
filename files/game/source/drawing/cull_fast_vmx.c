/*
CULL_FAST_VMX.C

Halo 360 FPS experiment (2026-12-08): cull_fast.h's box
against planes on the vector unit, four planes a vector. The game is compiled
for plain 32-bit PowerPC; only this function is allowed the vector unit
(target attribute), and it uses only the vector registers a call may change
(v0-v19), so nothing else needs to save them.

Products are vmaddfp with -0 added (one rounding, as fmuls: a nought keeps its
sign), the greatest and least of each pair vmaxfp/vminfp, the sums vaddfp in the
source's order, and the compares vcmpgtfp against d. Not-a-number or infinite
in a sum or in d: -1 (the caller's own loop).

Tiny numbers: the vector unit may treat denormal inputs and results as nought
(its non-Java mode; under qemu's vector unit 960,593 answers of 1,250,000 in cases with tiny inputs
differed). So every input (the six box
numbers, the planes' sixteen or twenty-four) that is not nought must be at least
2^-51 in size, else -1. Then every product is nought (a nought factor, the same
sign as the scalar unit's) or at least 2^-102, a multiple of 2^-126, and so is
every sum of them (rounding keeps a multiple of 2^-126), so no product or sum is
denormal and nothing is flushed. The test is on the bits (integer compares),
which a non-Java mode does not change.
*/

#if defined(__powerpc__) || defined(__PPC__)

#include "cull_fast.h"

typedef float cull_v4 __attribute__((vector_size(16)));
typedef unsigned int cull_v4u __attribute__((vector_size(16)));

#define CULL_VMX __attribute__((target("altivec"), noinline))
#define CULL_VMX_INLINE static __inline__ __attribute__((target("altivec"), always_inline))

/* __CR6_EQ_REV: some lane true; __CR6_LT: every lane true */
#define CULL_ANY 1
#define CULL_ALL 2

CULL_VMX_INLINE void cull_vmx_group(cull_v4 i, cull_v4 j, cull_v4 k, cull_v4 d, float const *box,
	cull_v4 *most, cull_v4 *least)
{
	cull_v4 low, high, x0, x1, y0, y1, z0, z1;
	cull_v4 const nought = { -0.0f, -0.0f, -0.0f, -0.0f };
	cull_v4 a0, a1, b0, b1, c0, c1;

	(void)d;
	__builtin_memcpy(&low, box, 16);       /* x0 x1 y0 y1 */
	__builtin_memcpy(&high, box + 2, 16);  /* y0 y1 z0 z1 */
	x0 = __builtin_shufflevector(low, low, 0, 0, 0, 0);
	x1 = __builtin_shufflevector(low, low, 1, 1, 1, 1);
	y0 = __builtin_shufflevector(low, low, 2, 2, 2, 2);
	y1 = __builtin_shufflevector(low, low, 3, 3, 3, 3);
	z0 = __builtin_shufflevector(high, high, 2, 2, 2, 2);
	z1 = __builtin_shufflevector(high, high, 3, 3, 3, 3);
	a0 = __builtin_altivec_vmaddfp(x0, i, nought);
	a1 = __builtin_altivec_vmaddfp(x1, i, nought);
	b0 = __builtin_altivec_vmaddfp(y0, j, nought);
	b1 = __builtin_altivec_vmaddfp(y1, j, nought);
	c0 = __builtin_altivec_vmaddfp(z0, k, nought);
	c1 = __builtin_altivec_vmaddfp(z1, k, nought);
	*most = (__builtin_altivec_vmaxfp(a0, a1) + __builtin_altivec_vmaxfp(b0, b1)) + __builtin_altivec_vmaxfp(c0, c1);
	*least = (__builtin_altivec_vminfp(a0, a1) + __builtin_altivec_vminfp(b0, b1)) + __builtin_altivec_vminfp(c0, c1);
}

CULL_VMX int cull_fast_vmx(float const *planes, int plane_count, float const *box)
{
	cull_v4 r0, r1, r2, r3, t0, t1, t2, t3, i, j, k, d, most, least;
	cull_v4 const largest = { 3.40282347e38f, 3.40282347e38f, 3.40282347e38f, 3.40282347e38f };
	cull_v4u const none = { 0, 0, 0, 0 };
	cull_v4u out, any, all, tiny;
	cull_v4u const magnitude = { 0x7fffffff, 0x7fffffff, 0x7fffffff, 0x7fffffff };
	cull_v4u const smallest = { 0x26000000, 0x26000000, 0x26000000, 0x26000000 };   /* 2^-51 */

	__builtin_memcpy(&r0, planes, 16);
	__builtin_memcpy(&r1, planes + 4, 16);
	__builtin_memcpy(&r2, planes + 8, 16);
	__builtin_memcpy(&r3, planes + 12, 16);
	/* (not nought and under 2^-51: the bits without the sign are between 0 and smallest) */
#define CULL_TINY(v) (((cull_v4u)(v) & magnitude) - (cull_v4u){ 1, 1, 1, 1 } < smallest - (cull_v4u){ 1, 1, 1, 1 })
	{
		cull_v4 low, high;

		__builtin_memcpy(&low, box, 16);
		__builtin_memcpy(&high, box + 2, 16);
		tiny = (cull_v4u)(CULL_TINY(r0) | CULL_TINY(r1) | CULL_TINY(r2) | CULL_TINY(r3) | CULL_TINY(low) | CULL_TINY(high));
	}
	t0 = __builtin_shufflevector(r0, r1, 0, 4, 1, 5);  /* i0 i1 j0 j1 */
	t1 = __builtin_shufflevector(r2, r3, 0, 4, 1, 5);  /* i2 i3 j2 j3 */
	t2 = __builtin_shufflevector(r0, r1, 2, 6, 3, 7);  /* k0 k1 d0 d1 */
	t3 = __builtin_shufflevector(r2, r3, 2, 6, 3, 7);  /* k2 k3 d2 d3 */
	i = __builtin_shufflevector(t0, t1, 0, 1, 4, 5);
	j = __builtin_shufflevector(t0, t1, 2, 3, 6, 7);
	k = __builtin_shufflevector(t2, t3, 0, 1, 4, 5);
	d = __builtin_shufflevector(t2, t3, 2, 3, 6, 7);
	cull_vmx_group(i, j, k, d, box, &most, &least);
	/* lanes outside [-largest, largest] (infinite, not-a-number): non-zero */
	out = (cull_v4u)__builtin_altivec_vcmpbfp(most, largest) | (cull_v4u)__builtin_altivec_vcmpbfp(least, largest) |
		(cull_v4u)__builtin_altivec_vcmpbfp(d, largest);
	any = (cull_v4u)__builtin_altivec_vcmpgtfp(most, d);
	all = (cull_v4u)__builtin_altivec_vcmpgtfp(least, d);
	if (plane_count > 4)
	{
		cull_v4 r4, r5, most2, least2;

		__builtin_memcpy(&r4, planes + 16, 16);
		__builtin_memcpy(&r5, planes + 20, 16);
		tiny |= (cull_v4u)(CULL_TINY(r4) | CULL_TINY(r5));
		t0 = __builtin_shufflevector(r4, r5, 0, 4, 1, 5);  /* i4 i5 j4 j5 */
		t2 = __builtin_shufflevector(r4, r5, 2, 6, 3, 7);  /* k4 k5 d4 d5 */
		i = __builtin_shufflevector(t0, t0, 0, 1, 0, 1);
		j = __builtin_shufflevector(t0, t0, 2, 3, 2, 3);
		k = __builtin_shufflevector(t2, t2, 0, 1, 0, 1);
		d = __builtin_shufflevector(t2, t2, 2, 3, 2, 3);
		cull_vmx_group(i, j, k, d, box, &most2, &least2);
		out |= (cull_v4u)__builtin_altivec_vcmpbfp(most2, largest) | (cull_v4u)__builtin_altivec_vcmpbfp(least2, largest) |
			(cull_v4u)__builtin_altivec_vcmpbfp(d, largest);
		any |= (cull_v4u)__builtin_altivec_vcmpgtfp(most2, d);
		all |= (cull_v4u)__builtin_altivec_vcmpgtfp(least2, d);
	}
	/* (each predicate goes straight to a branch on CR6) */
	if (!__builtin_altivec_vcmpequw_p(CULL_ALL, out | tiny, none))
	{
		return -1;
	}
	if (!__builtin_altivec_vcmpequw_p(CULL_ALL, all, none))
	{
		return 0;
	}
	if (!__builtin_altivec_vcmpequw_p(CULL_ALL, any, none))
	{
		/* (keeps this a branch: as a select the compiler reads CR with mfcr, 34 cycles) */
		__asm__ volatile("");
		return 1;
	}
	return 2;
}

#endif
