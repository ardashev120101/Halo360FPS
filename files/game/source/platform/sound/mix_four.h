/*
MIX_FOUR.H

Halo 360 FPS (2026-12-22): four floats at a time for the sound mixer's blocks (dsound_mix_blocks.inl, dsound_reverb_blocks.inl), on the
Xbox 360's vector unit and, for the tests, on a PC's. Only what those two need.

On the console a number that goes from one unit of the processor to another goes through memory, and reading it back at once stalls the
thread for some forty clocks. So nothing here takes a vector apart or makes one of single numbers but where it says so: use those outside
the loops.
*/

#ifndef MIX_FOUR_H
#define MIX_FOUR_H

typedef float mix_four __attribute__((vector_size(16)));
typedef unsigned int mix_bits __attribute__((vector_size(16)));

#define MIX_INLINE static inline __attribute__((always_inline))

/* one of a vector's four in all four places; the first two of a and of b by turns, and the last two; a's odd or even ones, then b's */
#define MIX_LANE(v, lane) __builtin_shufflevector((v), (v), (lane), (lane), (lane), (lane))
#define MIX_HIGH(a, b) __builtin_shufflevector((a), (b), 0, 4, 1, 5)
#define MIX_LOW(a, b) __builtin_shufflevector((a), (b), 2, 6, 3, 7)
#define MIX_EVENS(a, b) __builtin_shufflevector((a), (b), 0, 2, 4, 6)
#define MIX_ODDS(a, b) __builtin_shufflevector((a), (b), 1, 3, 5, 7)

#if defined(__ALTIVEC__)
#include <altivec.h>

/* a * b + c; c - a * b */
MIX_INLINE mix_four mix_madd(mix_four a, mix_four b, mix_four c)
{
	return (mix_four)vec_madd((vector float)a, (vector float)b, (vector float)c);
}

MIX_INLINE mix_four mix_nmsub(mix_four a, mix_four b, mix_four c)
{
	return (mix_four)vec_nmsub((vector float)a, (vector float)b, (vector float)c);
}

MIX_INLINE mix_four mix_least(mix_four a, mix_four b)
{
	return (mix_four)vec_min((vector float)a, (vector float)b);
}

MIX_INLINE mix_four mix_most(mix_four a, mix_four b)
{
	return (mix_four)vec_max((vector float)a, (vector float)b);
}

/* four floats from anywhere, and to anywhere */
MIX_INLINE mix_four mix_load(const float *at)
{
	return (mix_four)vec_perm(vec_ld(0, at), vec_ld(15, at), vec_lvsl(0, at));
}

MIX_INLINE void mix_store(float *at, mix_four v)
{
	const vector float turned = vec_perm((vector float)v, (vector float)v, vec_lvsr(0, at));

	vec_ste(turned, 0, at);
	vec_ste(turned, 4, at);
	vec_ste(turned, 8, at);
	vec_ste(turned, 12, at);
}

/* eight in a row */
MIX_INLINE void mix_load_two(const float *at, mix_four *first, mix_four *second)
{
	const vector unsigned char turn = vec_lvsl(0, at);
	const vector float a = vec_ld(0, at), b = vec_ld(16, at), c = vec_ld(31, at);

	*first = (mix_four)vec_perm(a, b, turn);
	*second = (mix_four)vec_perm(b, c, turn);
}

/* eight samples in a row, full scale 1 */
MIX_INLINE void mix_load_samples(const short *at, mix_four *first, mix_four *second)
{
	const vector signed short eight = vec_perm(vec_ld(0, at), vec_ld(15, at), vec_lvsl(0, at));

	*first = (mix_four)vec_ctf(vec_unpackh(eight), 15);
	*second = (mix_four)vec_ctf(vec_unpackl(eight), 15);
}

/* the lower 24 bits of each, as a part of 1 */
MIX_INLINE mix_four mix_part(mix_bits bits)
{
	const mix_bits part = { 0xffffff, 0xffffff, 0xffffff, 0xffffff };

	return (mix_four)vec_ctf((vector unsigned int)(bits & part), 24);
}

#else

typedef float mix_four_anywhere __attribute__((vector_size(16), aligned(4)));
typedef int mix_wholes __attribute__((vector_size(16)));

MIX_INLINE mix_four mix_madd(mix_four a, mix_four b, mix_four c)
{
	return a * b + c;
}

MIX_INLINE mix_four mix_nmsub(mix_four a, mix_four b, mix_four c)
{
	return c - a * b;
}

MIX_INLINE mix_four mix_least(mix_four a, mix_four b)
{
	const mix_bits less = (mix_bits)(a < b);

	return (mix_four)(((mix_bits)a & less) | ((mix_bits)b & ~less));
}

MIX_INLINE mix_four mix_most(mix_four a, mix_four b)
{
	const mix_bits more = (mix_bits)(a > b);

	return (mix_four)(((mix_bits)a & more) | ((mix_bits)b & ~more));
}

MIX_INLINE mix_four mix_load(const float *at)
{
	return *(const mix_four_anywhere *)at;
}

MIX_INLINE void mix_store(float *at, mix_four v)
{
	*(mix_four_anywhere *)at = v;
}

MIX_INLINE void mix_load_two(const float *at, mix_four *first, mix_four *second)
{
	*first = mix_load(at);
	*second = mix_load(at + 4);
}

MIX_INLINE void mix_load_samples(const short *at, mix_four *first, mix_four *second)
{
	const mix_wholes a = { at[0], at[1], at[2], at[3] }, b = { at[4], at[5], at[6], at[7] };

	*first = __builtin_convertvector(a, mix_four) * (1.0f / 32768.0f);
	*second = __builtin_convertvector(b, mix_four) * (1.0f / 32768.0f);
}

MIX_INLINE mix_four mix_part(mix_bits bits)
{
	return __builtin_convertvector((mix_wholes)(bits & 0xffffffu), mix_four) * (1.0f / 16777216.0f);
}

#endif

/* each without its sign */
MIX_INLINE mix_four mix_size(mix_four v)
{
	const mix_bits size = { 0x7fffffff, 0x7fffffff, 0x7fffffff, 0x7fffffff };

	return (mix_four)((mix_bits)v & size);
}

/* (outside the loops) one number four times; the last of a vector */
MIX_INLINE mix_four mix_all(float value)
{
	const mix_four v = { value, value, value, value };

	return v;
}

MIX_INLINE float mix_last(mix_four v)
{
	return v[3];
}

/* the sum of each of the four, side by side */
MIX_INLINE mix_four mix_sums(mix_four a, mix_four b, mix_four c, mix_four d)
{
	const mix_four ac = MIX_HIGH(a, c) + MIX_LOW(a, c), bd = MIX_HIGH(b, d) + MIX_LOW(b, d);

	return MIX_HIGH(ac, bd) + MIX_LOW(ac, bd);
}

/* what moves by the same step a frame: its values in four frames, and the step to the next four */
struct mix_slope
{
	mix_four now, step;
};

MIX_INLINE struct mix_slope mix_slope(float from, float step)
{
	const struct mix_slope slope = { { from, from + step, from + 2.0f * step, from + 3.0f * step },
		{ 4.0f * step, 4.0f * step, 4.0f * step, 4.0f * step } };

	return slope;
}

/* the one-pole filter y = a y' + b x, four frames at a time: each frame's share of the last output and of the inputs before it, worked out */
struct mix_pole
{
	mix_four b, a1, a2, a3, powers, last;
};

MIX_INLINE struct mix_pole mix_pole(float a, float b, float last)
{
	const struct mix_pole pole = { mix_all(b), mix_all(a), mix_all(a * a), mix_all(a * a * a), { a, a * a, a * a * a, a * a * a * a },
		mix_all(last) };

	return pole;
}

MIX_INLINE mix_four mix_pole_run(struct mix_pole *pole, mix_four x)
{
	const mix_four none = { 0.0f, 0.0f, 0.0f, 0.0f }, in = x * pole->b;
	mix_four y = mix_madd(pole->a1, __builtin_shufflevector(none, in, 3, 4, 5, 6), in);

	y = mix_madd(pole->a2, __builtin_shufflevector(none, in, 2, 3, 4, 5), y);
	y = mix_madd(pole->a3, __builtin_shufflevector(none, in, 1, 2, 3, 4), y);
	y = mix_madd(pole->powers, pole->last, y);
	pole->last = MIX_LANE(y, 3);
	return y;
}

#endif
