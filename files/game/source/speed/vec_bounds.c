/*
VEC_BOUNDS.C

Halo 360 FPS (2026-12-28): vec_bounds.h. The game's own tests, whose answer "passed by" is given here for eight objects at once:

  the ray (source/math/real_math.c, fast_vector_intersects_sphere): p = point - center; c = ((p.x p.x + p.y p.y) + p.z p.z) - radius radius;
    c < 0: hit. b = (v.i p.x + v.j p.y) + v.k p.z; b >= 0: missed. a = (v.i v.i + v.j v.j) + v.k v.k; d = b b - a c; d <= 0: missed.
    n = -a - b; n < 0: hit; else hit if n n < d
  the ball (point_in_sphere): v = center - point; in reach if (v.x v.x + v.y v.y) + v.z v.z <= r r, r = the sphere's radius + the ball's

The same products, sums and compares in the same order, each rounded by itself. An answer "passed by" is only given where every number it rests on is
the one that the game's scalar code has, to the bit; whatever is not shown goes back to the game's own test. What could make them differ is only
that the vector unit counts numbers below 2^-126 as nought. Why none of those can lead to a wrong "passed by":

  The ray is looked at once (ray_fits; a ray that does not fit is left to the game's own test altogether): each part of the point is at least 2^-10
  in size; each part v of the vector is nought or at least 2^-60; a is at least 2^-40. Then, for any numbers in the table:
  - p: the point's part has a unit in the last place of at least 2^-33. A center's part of 2^-11 or more has one of at least 2^-34, so the
    difference is nought or at least 2^-34; a smaller one leaves at least 2^-11. (A center's part below 2^-126 changes no such difference.)
    So p's parts are nought or at least 2^-34, exactly rounded; their squares nought or at least 2^-68, and so are the squares' sums S.
  - c = S - radius radius. "Passed by" needs c > 2^-60, so S > 2^-60; a radius squared below 2^-126 is less than half a unit in S's last place and
    changes nothing whether it is counted or not. So c is the scalar's.
  - b: the products v p are nought or at least 2^-94, with a unit in the last place of at least 2^-117; sums of such are nought or at least 2^-117,
    exactly rounded. a likewise (its products are at least 2^-120).
  - d = b b - a c, where a c is at least 2^-100: if b b is below 2^-126, d is negative with it or without it; else b b is the scalar's, and so
    is d, which is nought or no smaller than a unit in the last place of the smaller of two numbers of like size, at least 2^-124.
  - n = -a - b is taken as s = a + b, its opposite to the bit (a is at least 2^-40): n >= 0 is s <= 0, and n n is s s. That could fall below 2^-126
    and count as nought: then n n >= d, which "passed by" needs, does not hold, for d is above nought there.
  - not a number, wherever it comes from: every compare that "passed by" needs is false with it.
  Infinities and overflows are the same in both units.

  The ball (ball_fits): each part of its center at least 2^-10, its radius too. Then the squares are as above, and r, a sum with a number of at least
  2^-10, is nought or at least 2^-34; its square is the scalar's.

The list is walked first (integer unit), up to VEC_BOUNDS_BATCH objects, each one's sphere asked for from memory as soon as its index is known; then
the spheres are tested. By then the indices written down in between have long left the processor's store queue, so the vector unit reads
them back without a wait, except at the end of a short list.
*/

#include "cseries.h"
#include "math/real_math.h"
#include "memory/data.h"
#include "objects/reference_lists.h"
#include "vec_math.h"
#include "vec_bounds.h"

#ifdef VEC_UNIT

typedef char vec_bounds_is_32_bytes[sizeof(struct object_bounds) == 32 ? 1 : -1];
typedef char vec_bounds_reference_is_12_bytes[sizeof(struct data_reference) == 12 ? 1 : -1];

/* up to VEC_BOUNDS_BATCH objects of the list written down with the places of their spheres, and these asked for from memory; what is left up to a
multiple of eight gets the last object again. The result is how many. (The list's steps are reference_list_get_next_datum_index's; a reference
that is not plainly the right one goes to datum_get itself, which says so as before) */
VEC_INLINE long list_batch(struct object_bounds const *table, struct data_array *references, long *object_index, long *reference_index,
	long listed[VEC_BOUNDS_BATCH], struct object_bounds const *spheres[VEC_BOUNDS_BATCH])
{
	char const *const all = (char const *)references->data;
	unsigned long const places = (unsigned short)references->count & 0x8000 ? 0 : (unsigned short)references->count;
	long object = *object_index, reference = *reference_index, last, count = 0, at;
	struct object_bounds const *sphere;

	do
	{
		sphere = &table[object & 0xffff];
		vec_touch(sphere);
		listed[count] = last = object;
		spheres[count] = sphere;
		count++;
		if (reference == NONE)
		{
			object = NONE;
		}
		else
		{
			unsigned long const absolute = (unsigned long)reference & 0xffff, identifier = (unsigned long)reference >> 16;
			struct data_reference const *next = (struct data_reference const *)(all + (absolute << 3) + (absolute << 2));

			if (__builtin_expect(absolute >= places || !identifier, 0) || *(unsigned short const *)&next->identifier != identifier)
			{
				next = (struct data_reference const *)datum_get(references, reference);
			}
			object = next->datum_index;
			reference = next->next_reference_index;
		}
	} while (object != NONE && count < VEC_BOUNDS_BATCH);
	*object_index = object;
	*reference_index = reference;
	for (at = count; at & 7; at++)
	{
		listed[at] = last;
		spheres[at] = sphere;
	}
	return count;
}

/* the spheres of four objects, one a lane, and which of them are known: the table's entry is this object's, of this epoch */
#define FOUR_SPHERES(at, x, y, z, radius, known, type) \
	do \
	{ \
		float const *const four_0 = (float const *)spheres[(at)], *const four_1 = (float const *)spheres[(at) + 1]; \
		float const *const four_2 = (float const *)spheres[(at) + 2], *const four_3 = (float const *)spheres[(at) + 3]; \
		vf four_a, four_b, four_c, four_d, four_ac, four_bd; \
		\
		four_a = vec_ld(0, four_0); \
		four_b = vec_ld(0, four_1); \
		four_c = vec_ld(0, four_2); \
		four_d = vec_ld(0, four_3); \
		VEC_TURN(four_a, four_b, four_c, four_d, x, y, z, radius); \
		four_a = vec_ld(16, four_0); \
		four_b = vec_ld(16, four_1); \
		four_c = vec_ld(16, four_2); \
		four_d = vec_ld(16, four_3); \
		four_ac = vec_first_words(four_a, four_c); \
		four_bd = vec_first_words(four_b, four_d); \
		(known) = vec_and((vu)vec_cmpeq((vu)vec_first_words(four_ac, four_bd), vec_ld(0, (unsigned int const *)&listed[(at)])), \
			(vu)vec_cmpeq((vu)vec_last_words(four_ac, four_bd), epochs)); \
		(type) = (vu)vec_first_words(vec_last_words(four_a, four_c), vec_last_words(four_b, four_d)); \
	} while (0)

/* the objects of eight that are not passed by, in order, to near[] */
#define EIGHT_LEFT(passed_0, passed_1) \
	if (!vec_every(vec_and((passed_0), (passed_1)))) \
	{ \
		EIGHT_LEFT_LANE(passed_0, 0, 0) \
		EIGHT_LEFT_LANE(passed_0, 1, 1) \
		EIGHT_LEFT_LANE(passed_0, 2, 2) \
		EIGHT_LEFT_LANE(passed_0, 3, 3) \
		EIGHT_LEFT_LANE(passed_1, 0, 4) \
		EIGHT_LEFT_LANE(passed_1, 1, 5) \
		EIGHT_LEFT_LANE(passed_1, 2, 6) \
		EIGHT_LEFT_LANE(passed_1, 3, 7) \
	}
#define EIGHT_LEFT_LANE(passed, lane, place) \
	if (k + (place) < count && !vec_some((passed), VEC_LANE(lane))) \
	{ \
		near[found++] = listed[k + (place)]; \
	}

/* lanes nought or of a size of at least LOW (bits); an infinity or not a number too */
VEC_INLINE vu nought_or_from(vf v, vu low)
{
	vu const size = vec_and((vu)v, VEC_BITS(0x7fffffffu));

	return vec_or((vu)vec_cmpeq(size, VEC_BITS(0)), vec_nor((vu)vec_cmpgt(low, size), (vu)vec_cmpgt(low, size)));
}

#define TWO_TO_MINUS_10 VEC_BITS(VEC_POWER_BITS(-10))
#define TWO_TO_MINUS_40 VEC_BITS(VEC_POWER_BITS(-40))
#define TWO_TO_MINUS_60 VEC_BITS(VEC_POWER_BITS(-60))

VEC_ALONE long vec_bounds_near_ray(struct object_bounds const *table, long epoch, struct data_array *references, long *object_index, long *reference_index,
	real_point3d const *point, real_vector3d const *vector, unsigned long types_asked, long near[VEC_BOUNDS_MOST], long *looked_at)
{
	long listed[VEC_BOUNDS_BATCH] __attribute__((aligned(16)));
	struct object_bounds const *spheres[VEC_BOUNDS_BATCH];
	unsigned long asked[4] __attribute__((aligned(16)));
	vu const last_lane = { 0, 0, 0, ~0u };
	vf const from = vec_load12((float const *)point), way = vec_load12((float const *)vector), zero = (vf)VEC_BITS(0);
	vf const px = vec_splat(from, 0), py = vec_splat(from, 1), pz = vec_splat(from, 2);
	vf const vx = vec_splat(way, 0), vy = vec_splat(way, 1), vz = vec_splat(way, 2);
	vf const a = vec_add(vec_add(vec_product(vx, vx), vec_product(vy, vy)), vec_product(vz, vz));
	vf const least = (vf)TWO_TO_MINUS_60;
	vu epochs, types;
	long found = 0;
	int fits;

	asked[0] = (unsigned long)epoch;
	asked[1] = types_asked;
	asked[2] = asked[3] = 0;
	/* (ray_fits: the point's three parts of a size, not nought; the vector's nought or of a size; a. Not a number in a: false) */
	fits = vec_every(vec_or(last_lane, vec_and(vec_and(nought_or_from(from, TWO_TO_MINUS_10), vec_nor((vu)vec_cmpeq(from, zero), (vu)vec_cmpeq(from, zero))),
		vec_and(nought_or_from(way, TWO_TO_MINUS_60), (vu)vec_cmpge(a, (vf)TWO_TO_MINUS_40)))));
	do
	{
		long const count = list_batch(table, references, object_index, reference_index, listed, spheres);
		long k;

		*looked_at += count;
		if (!fits)
		{
			for (k = 0; k < count; k++)
			{
				near[found++] = listed[k];
			}
			continue;
		}
		{
			vu const both = vec_ld(0, (unsigned int const *)asked);

			epochs = vec_splat(both, 0);
			types = vec_splat(both, 1);
		}
		for (k = 0; k < count; k += 8)
		{
			vf x, y, z, r, c, b, d, s;
			vu known, type, passed_0, passed_1;

#define RAY_PASSES(at, passed) \
			FOUR_SPHERES(at, x, y, z, r, known, type); \
			x = vec_sub(px, x); \
			y = vec_sub(py, y); \
			z = vec_sub(pz, z); \
			c = vec_sub(vec_add(vec_add(vec_product(x, x), vec_product(y, y)), vec_product(z, z)), vec_product(r, r)); \
			b = vec_add(vec_add(vec_product(vx, x), vec_product(vy, y)), vec_product(vz, z)); \
			d = vec_sub(vec_product(b, b), vec_product(a, c)); \
			s = vec_add(a, b); \
			(passed) = vec_and(known, vec_or((vu)vec_cmpeq(vec_and(type, types), VEC_BITS(0)), \
				vec_and((vu)vec_cmpgt(c, least), vec_or(vec_or((vu)vec_cmpge(b, zero), (vu)vec_cmpge(zero, d)), \
				vec_and((vu)vec_cmpge(zero, s), (vu)vec_cmpge(vec_product(s, s), d))))));

			RAY_PASSES(k, passed_0)
			RAY_PASSES(k + 4, passed_1)
#undef RAY_PASSES
			EIGHT_LEFT(passed_0, passed_1)
		}
	} while (*object_index != NONE && found <= VEC_BOUNDS_MOST - VEC_BOUNDS_BATCH);
	return found;
}

VEC_ALONE long vec_bounds_near_ball(struct object_bounds const *table, long epoch, struct data_array *references, long *object_index, long *reference_index,
	real_point3d const *center, real radius, long near[VEC_BOUNDS_MOST], long *looked_at)
{
	long listed[VEC_BOUNDS_BATCH] __attribute__((aligned(16)));
	struct object_bounds const *spheres[VEC_BOUNDS_BATCH];
	union { real radius; unsigned long word[4]; } asked __attribute__((aligned(16)));
	vu const last_lane = { 0, 0, 0, ~0u };
	vf const from = vec_load12((float const *)center);
	vf const px = vec_splat(from, 0), py = vec_splat(from, 1), pz = vec_splat(from, 2);
	vf reach;
	vu epochs;
	long found = 0;
	/* (ball_fits: its radius here, its center below) */
	int fits = radius >= 0.0009765625f;

	asked.radius = radius;
	asked.word[1] = (unsigned long)epoch;
	asked.word[2] = asked.word[3] = 0;
	fits = fits && vec_every(vec_or(last_lane, vec_and(nought_or_from(from, TWO_TO_MINUS_10),
		vec_nor((vu)vec_cmpeq(from, (vf)VEC_BITS(0)), (vu)vec_cmpeq(from, (vf)VEC_BITS(0))))));
	do
	{
		long const count = list_batch(table, references, object_index, reference_index, listed, spheres);
		long k;

		*looked_at += count;
		if (!fits)
		{
			for (k = 0; k < count; k++)
			{
				near[found++] = listed[k];
			}
			continue;
		}
		{
			vu const both = vec_ld(0, (unsigned int const *)asked.word);

			reach = (vf)vec_splat(both, 0);
			epochs = vec_splat(both, 1);
		}
		for (k = 0; k < count; k += 8)
		{
			vf x, y, z, r;
			vu known, type, passed_0, passed_1;

#define BALL_PASSES(at, passed) \
			FOUR_SPHERES(at, x, y, z, r, known, type); \
			(void)type; \
			x = vec_sub(x, px); \
			y = vec_sub(y, py); \
			z = vec_sub(z, pz); \
			r = vec_add(r, reach); \
			(passed) = vec_and(known, (vu)vec_cmpgt(vec_add(vec_add(vec_product(x, x), vec_product(y, y)), vec_product(z, z)), vec_product(r, r)));

			BALL_PASSES(k, passed_0)
			BALL_PASSES(k + 4, passed_1)
#undef BALL_PASSES
			EIGHT_LEFT(passed_0, passed_1)
		}
	} while (*object_index != NONE && found <= VEC_BOUNDS_MOST - VEC_BOUNDS_BATCH);
	return found;
}

#endif
