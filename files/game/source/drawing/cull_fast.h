/*
CULL_FAST.H

Halo 360 FPS experiment (2026-12-08): a box against up to
six planes without the box's eight corners and without a branch per corner,
for render_frustum_cube_visible (four planes) and structure_culling_box_test
(six planes). Both ask, plane by plane, whether every corner, or any corner, has
(x * n.i + y * n.j) + z * n.k above d (the compiler tests "dot > d" for the
source's "dot - d > 0", which is the same for every input).

Why the answer is the same, to the last bit: each rounding (a product, a sum)
never turns an order round, so the greatest of the eight corner sums is the sum
of the greatest products, the least the sum of the least, each in the source's
order. "Any corner above" is then "greatest above", "all above" is "least
above". The greatest and least of two products are picked with fsel (scalar) or
vmaxfp/vminfp (vector); a product equal in both (a nought of either sign) gives
a sum that compares the same. A plane's answer is d taken off the sum in double,
whose sign is the float compare's (two floats never differ by less than a
double can hold). Not-a-number or infinite anywhere: the answer is -1 and the
caller runs the source's loop.

Answers: 0 some plane has every corner above it (outside), 1 some corner above
some plane, 2 no corner above any plane. The same three values both callers
return.

The console's vector unit counts tiny (denormal) numbers as nought (VSCR NJ is
set on every thread), so the vector version gives such calls back
(cull_fast_vmx.c). Checked on the console (its check mode,
0 disagreements in 15.9 million calls each way).
*/
#ifndef __CULL_FAST_H
#define __CULL_FAST_H

#if defined(__powerpc__) || defined(__PPC__)
static __inline__ __attribute__((always_inline)) double cull_fast_sel(double test, double at_least_zero, double below_zero)
{
	double result;

	__asm__("fsel %0, %1, %2, %3" : "=f"(result) : "f"(test), "f"(at_least_zero), "f"(below_zero));
	return result;
}

static __inline__ __attribute__((always_inline)) float cull_fast_self(double test, float at_least_zero, float below_zero)
{
	float result;

	__asm__("fsel %0, %1, %2, %3" : "=f"(result) : "f"(test), "f"(at_least_zero), "f"(below_zero));
	return result;
}
#else
#define cull_fast_sel(test, at_least_zero, below_zero) ((test) >= 0.0 ? (at_least_zero) : (below_zero))
#define cull_fast_self(test, at_least_zero, below_zero) ((test) >= 0.0 ? (at_least_zero) : (below_zero))
#endif

/* planes: four floats each (n.i n.j n.k d), plane_count of them; box: x0 x1 y0 y1 z0 z1 */
static __inline__ __attribute__((always_inline)) int cull_fast_scalar(float const *planes, int plane_count, float const *box)
{
	float x0 = box[0], x1 = box[1], y0 = box[2], y1 = box[3], z0 = box[4], z1 = box[5];
	double any = 0.0, all = 0.0, check = 0.0;
	int plane;

#ifdef __clang__
#pragma clang loop unroll_count(2)
#endif
	for (plane = 0; plane < plane_count; plane++, planes += 4)
	{
		float i = planes[0], j = planes[1], k = planes[2], d = planes[3];
		float a0 = x0 * i, a1 = x1 * i, b0 = y0 * j, b1 = y1 * j, c0 = z0 * k, c1 = z1 * k;
		double da = (double)a0 - (double)a1, db = (double)b0 - (double)b1, dc = (double)c0 - (double)c1;
		float most = cull_fast_self(da, a0, a1) + cull_fast_self(db, b0, b1);
		float least = cull_fast_self(da, a1, a0) + cull_fast_self(db, b1, b0);
		double above, below;

		most = most + cull_fast_self(dc, c0, c1);
		least = least + cull_fast_self(dc, c1, c0);
		above = (double)most - (double)d;
		below = (double)least - (double)d;
		check += above;
		check += below;
		/* (above > 0: 1) */
		any += cull_fast_sel(-above, 0.0, 1.0);
		all += cull_fast_sel(-below, 0.0, 1.0);
	}
	if (!(check - check == 0.0))
	{
		return -1;
	}
	return all > 0.0 ? 0 : any > 0.0 ? 1 : 2;
}

/* the vector unit (AltiVec); four or six planes. Defined in cull_fast_vmx.c, compiled with the vector
unit allowed for that function alone */
int cull_fast_vmx(float const *planes, int plane_count, float const *box);

#endif
