/*
VEC_POSE.C

Halo 360 FPS (2026-12-28): vec_pose.h. The game's arithmetic for a node, written out (source/models/model_animations.c, source/math/real_math.c):

  quaternion_decompress_8byte: each part a 16-bit whole number times s, the float next to 1 / 32767
  quaternions_interpolate(a, b, t): v = 1 - t; if ((a.i b.i + a.j b.j) + a.k b.k) + a.w b.w < 0, t = -t; each part a v + b t
  quaternion_normalize: m = ((i i + j j) + k k) + w w; if m > 0, each part times 1 / sqrt(m), the root and the quotient each rounded to a float
    (sqrt in double precision and then rounded is the float's own root)
  quaternions_multiply(p, q): i = ((p.j q.k + p.i q.w) + p.w q.i) - p.k q.j;  j = ((p.w q.j + p.j q.w) + p.k q.i) - p.i q.k;
    k = ((p.k q.w + p.i q.j) + p.w q.k) - p.j q.i;  w = ((p.w q.w - p.i q.i) - p.j q.j) - p.k q.k

Here the same operations in the same order, each rounded by itself, one node a lane. The two that the vector unit has not:

- the whole numbers become floats in its registers (vupkhsh, vcfsx), exactly, as they do in the game's code;
- 1 / sqrt(m), rounded twice, by one_over_root: from the unit's estimate by Newton's steps, each of the two rounded by a last correction from its
  own remainder. It hangs on m alone, and is only used for m from 1/4 to 4: the test tries every such m on the console's own unit.

The vector unit counts numbers below 2^-126 as nought. None comes up:
- the yaw's and the pitch's fraction t are looked at once: each is 0, or from 2^-30 to 1. So 1 - t is 0 or from 2^-24 to 1.
- a frame's parts are nought or from 2^-15 to about 1. A blend a (1 - t) + b t: each product is nought or at least 2^-45. Where the two are of like size
  and cancel, one of the two factors t and 1 - t is at least 1/2, so its product, and with it the other, is at least 2^-17, with a unit in the last
  place of at least 2^-41: what is left is nought or a multiple of that. Else what comes out is at least half of the larger one. So a blend is
  nought or at least 2^-46, and its square nought or at least 2^-92. The products under the sign's sum are at least 2^-30.
- with m from 1/4 to 4 the root's quotient is from 1/2 to 2, so the two blended rotations' parts are nought or at least 2^-47; the products under
  the second sign's sum nought or at least 2^-94, with a unit in the last place of at least 2^-117, and so are their sums.
- the second blend's products are nought or at least 2^-77, with a unit in the last place of at least 2^-100, and so are their sums.
- the second blend's parts are looked at (b): nought or at least 2^-60, so their squares are nought or at least 2^-120; normalized, at least 2^-61.
- the node's own rotation is looked at (o): each part nought or from 2^-40 to 2^40. The last products are nought or at least 2^-101, with a unit in
  the last place of at least 2^-124, and so are their sums.
A node with numbers outside of this, or not a number, is done by the game's own functions, with the other three of its group.
*/

#include "cseries.h"
#include "math/real_math.h"
#include "models/model_animation_definitions.h"
#include "vec_math.h"
#include "vec_pose.h"
#include "vec_switch.h"

#ifdef VEC_UNIT

enum { VEC_POSE_NODES = 64 };

/* (the unit's estimate; the test puts a worse one in its place, of an error just within the 1/4096 that the unit promises) */
#ifdef VEC_POSE_TEST_ESTIMATE
__vector float vec_pose_test_estimate(__vector float x);
#define ROOT_ESTIMATE(x) vec_pose_test_estimate(x)
#else
#define ROOT_ESTIMATE(x) vec_rsqrte(x)
#endif

#define ALL_LANES(x) ((vf){ (x), (x), (x), (x) })

/* 1 / sqrt(m) as the game has it: the root rounded to the nearest float, and then the quotient. For m from 1/4 to 4 */
VEC_INLINE vf one_over_root(vf m)
{
	vf const half = ALL_LANES(0.5f), one = ALL_LANES(1.0f);
	vf const y = ROOT_ESTIMATE(m);
	vf g, h, e, root, z;

	/* (g goes to sqrt(m), h to half of 1 / sqrt(m): two of Newton's steps. With one, an estimate at the edge of the 1/4096 that the unit promises left a few
	roots in 33 million a unit off after the correction) */
	g = vec_product(m, y);
	h = vec_product(half, y);
	e = vec_nmsub(g, h, half);
	g = vec_madd(g, e, g);
	h = vec_madd(h, e, h);
	e = vec_nmsub(g, h, half);
	g = vec_madd(g, e, g);
	h = vec_madd(h, e, h);
	/* (the root's remainder, exact, makes g the nearest float) */
	e = vec_nmsub(g, g, m);
	root = vec_madd(e, h, g);
	/* (and 1 / root the same way) */
	z = vec_add(h, h);
	e = vec_nmsub(root, z, one);
	z = vec_madd(e, z, z);
#ifndef VEC_POSE_TEST_ONE_STEP
	e = vec_nmsub(root, z, one);
	z = vec_madd(e, z, z);
#endif
	/* (Markstein's correction rounds the wrong way for one significand, all ones: there the nearest is 0x7f000000 less the root's bits) */
	return vec_sel(z, (vf)vec_sub(VEC_BITS(0x7f000000u), (vu)root),
		(vu)vec_cmpeq(vec_and((vu)root, VEC_BITS(0x007fffffu)), VEC_BITS(0x007fffffu)));
}

/* four quaternions, one a lane */
struct four
{
	vf i, j, k, w;
};

/* the 8 bytes at p in the first half (the second half is any bytes); only lines that hold some of those 8 bytes are read */
VEC_INLINE vs load8(byte const *p)
{
	return (vs)vec_perm(vec_ld(0, p), vec_ld(7, p), vec_lvsl(0, p));
}

/* the rotations of four nodes from one frame: 8 bytes each, at these places of it; side_by_side: the four are 32 bytes in a row */
VEC_INLINE struct four frame_rotations(byte const *frame, unsigned at0, unsigned at1, unsigned at2, unsigned at3, int side_by_side)
{
	vf const scale = ALL_LANES(1.f / 32767);
	vs even, odd, ij, kw;
	struct four q;

	if (side_by_side)
	{
		byte const *const p = frame + at0;
		vb const turn = vec_lvsl(0, p), first = vec_ld(0, p), middle = vec_ld(16, p), last = vec_ld(31, p);
		vs const n01 = (vs)vec_perm(first, middle, turn), n23 = (vs)vec_perm(middle, last, turn);

		even = vec_first_halves(n01, n23);
		odd = vec_last_halves(n01, n23);
	}
	else
	{
		even = vec_first_halves(load8(frame + at0), load8(frame + at2));
		odd = vec_first_halves(load8(frame + at1), load8(frame + at3));
	}
	ij = vec_first_halves(even, odd);
	kw = vec_last_halves(even, odd);
	q.i = vec_product(vec_ctf(vec_unpackh(ij), 0), scale);
	q.j = vec_product(vec_ctf(vec_unpackl(ij), 0), scale);
	q.k = vec_product(vec_ctf(vec_unpackh(kw), 0), scale);
	q.w = vec_product(vec_ctf(vec_unpackl(kw), 0), scale);
	return q;
}

/* quaternions_interpolate */
VEC_INLINE struct four blended(struct four a, struct four b, vf t, vf v)
{
	vf const sum = vec_add(vec_add(vec_add(vec_product(a.i, b.i), vec_product(a.j, b.j)), vec_product(a.k, b.k)), vec_product(a.w, b.w));
	struct four q;

	t = (vf)vec_xor((vu)t, vec_and((vu)vec_cmpgt((vf)VEC_BITS(0), sum), VEC_BITS(0x80000000u)));
	q.i = vec_add(vec_product(a.i, v), vec_product(b.i, t));
	q.j = vec_add(vec_product(a.j, v), vec_product(b.j, t));
	q.k = vec_add(vec_product(a.k, v), vec_product(b.k, t));
	q.w = vec_add(vec_product(a.w, v), vec_product(b.w, t));
	return q;
}

/* quaternion_normalize; *wrong gets the lanes whose m is not from 1/4 to 4 (or not a number) */
VEC_INLINE struct four normalized(struct four q, vu *wrong)
{
	vf const m = vec_add(vec_add(vec_add(vec_product(q.i, q.i), vec_product(q.j, q.j)), vec_product(q.k, q.k)), vec_product(q.w, q.w));
	vf const r = one_over_root(m);

	*wrong = vec_or(*wrong, (vu)vec_cmpgt(vec_sub((vu)m, VEC_BITS(VEC_POWER_BITS(-2))),
		VEC_BITS(VEC_POWER_BITS(2) - VEC_POWER_BITS(-2) - 1)));
	q.i = vec_product(r, q.i);
	q.j = vec_product(r, q.j);
	q.k = vec_product(r, q.k);
	q.w = vec_product(r, q.w);
	return q;
}

/* twice the bits less one: nought comes out as the largest, the sign goes; the least of four such for a look at all four at once */
VEC_INLINE vu least_size(struct four q)
{
	vu const ones = VEC_BITS(0xffffffffu);

	return vec_min(vec_min(vec_add(vec_add((vu)q.i, (vu)q.i), ones), vec_add(vec_add((vu)q.j, (vu)q.j), ones)),
		vec_min(vec_add(vec_add((vu)q.k, (vu)q.k), ones), vec_add(vec_add((vu)q.w, (vu)q.w), ones)));
}

VEC_INLINE vu greatest_size(struct four q)
{
	return vec_max(vec_max(vec_add((vu)q.i, (vu)q.i), vec_add((vu)q.j, (vu)q.j)), vec_max(vec_add((vu)q.k, (vu)q.k), vec_add((vu)q.w, (vu)q.w)));
}

/* lanes with a part that is neither nought nor of a size of at least 2^n: least_size below twice 2^n's bits less one */
#define SMALLER_THAN(q, n) ((vu)vec_cmpgt(VEC_BITS(2u * VEC_POWER_BITS(n) - 1u), least_size(q)))

/* 16 bytes to an address that is a multiple of 4, word by word, and nothing beside them */
VEC_INLINE void store16(vf value, float *p)
{
	vf const turned = vec_perm(value, value, vec_lvsr(0, p));

	vec_ste(turned, 0, p);
	vec_ste(turned, 4, p);
	vec_ste(turned, 8, p);
	vec_ste(turned, 12, p);
}

VEC_INLINE vf load16(float const *p)
{
	return vec_perm(vec_ld(0, p), vec_ld(15, p), vec_lvsl(0, p));
}

/* a node's rotation by the game's own functions */
static VEC_ALONE void vec_pose_aim_node(byte const *const frames[4], unsigned at, real yaw_fraction, real pitch_fraction, struct real_orientation *orientation)
{
	real_quaternion rotation00, rotation10, rotation01, rotation11, yaw_rotation0, yaw_rotation1, rotation;

	quaternion_decompress_8byte((struct compressed_quaternion_8byte const *)(frames[0] + at), &rotation00);
	quaternion_decompress_8byte((struct compressed_quaternion_8byte const *)(frames[1] + at), &rotation10);
	quaternion_decompress_8byte((struct compressed_quaternion_8byte const *)(frames[2] + at), &rotation01);
	quaternion_decompress_8byte((struct compressed_quaternion_8byte const *)(frames[3] + at), &rotation11);
	quaternions_interpolate_and_normalize(&rotation00, &rotation10, yaw_fraction, &yaw_rotation0);
	quaternions_interpolate_and_normalize(&rotation01, &rotation11, yaw_fraction, &yaw_rotation1);
	quaternions_interpolate_and_normalize(&yaw_rotation0, &yaw_rotation1, pitch_fraction, &rotation);
	quaternions_multiply(&rotation, &orientation->rotation, &orientation->rotation);
}

/* four nodes' rotations by the vector unit; FALSE: one of them is not covered by the proof above, and nothing was written */
VEC_INLINE boolean aim_four(byte const *const frames[4], unsigned at0, unsigned at1, unsigned at2, unsigned at3, int side_by_side,
	vf yaw, vf yaw_rest, vf pitch, vf pitch_rest,
	struct real_orientation *o0, struct real_orientation *o1, struct real_orientation *o2, struct real_orientation *o3)
{
	vu wrong = VEC_BITS(0);
	struct four a, b, first, second, p, q, r;
	vf row0, row1, row2, row3;

	a = frame_rotations(frames[0], at0, at1, at2, at3, side_by_side);
	b = frame_rotations(frames[1], at0, at1, at2, at3, side_by_side);
	first = normalized(blended(a, b, yaw, yaw_rest), &wrong);
	a = frame_rotations(frames[2], at0, at1, at2, at3, side_by_side);
	b = frame_rotations(frames[3], at0, at1, at2, at3, side_by_side);
	second = normalized(blended(a, b, yaw, yaw_rest), &wrong);
	p = blended(first, second, pitch, pitch_rest);
	wrong = vec_or(wrong, SMALLER_THAN(p, -60));
	p = normalized(p, &wrong);
	VEC_TURN(load16((float const *)o0), load16((float const *)o1), load16((float const *)o2), load16((float const *)o3), q.i, q.j, q.k, q.w);
	wrong = vec_or(wrong, vec_or(SMALLER_THAN(q, -40), (vu)vec_cmpgt(greatest_size(q), VEC_BITS(2u * VEC_POWER_BITS(40)))));
	r.i = vec_sub(vec_add(vec_add(vec_product(p.j, q.k), vec_product(p.i, q.w)), vec_product(p.w, q.i)), vec_product(p.k, q.j));
	r.j = vec_sub(vec_add(vec_add(vec_product(p.w, q.j), vec_product(p.j, q.w)), vec_product(p.k, q.i)), vec_product(p.i, q.k));
	r.k = vec_sub(vec_add(vec_add(vec_product(p.k, q.w), vec_product(p.i, q.j)), vec_product(p.w, q.k)), vec_product(p.j, q.i));
	r.w = vec_sub(vec_sub(vec_sub(vec_product(p.w, q.w), vec_product(p.i, q.i)), vec_product(p.j, q.j)), vec_product(p.k, q.k));
	if (vec_some(wrong, VEC_BITS(0xffffffffu)))
	{
		return FALSE;
	}
	VEC_TURN(r.i, r.j, r.k, r.w, row0, row1, row2, row3);
	/* (the places of the last group that hold the last node again write it again, the same) */
	store16(row0, (float *)o0);
	store16(row1, (float *)o1);
	store16(row2, (float *)o2);
	store16(row3, (float *)o3);
	return TRUE;
}

/* a fraction that the proof above covers: 0, or from 2^-30 to 1 */
static __inline__ boolean fraction_fits(real t)
{
	return t == 0.0f || (t >= 9.313225746154785e-10f && t <= 1.0f);
}

VEC_ALONE long vec_pose_aim(struct animation const *animation, byte const *const frames[4], real yaw_fraction, real pitch_fraction,
	struct real_orientation *node_orientations)
{
	real fractions[4] __attribute__((aligned(16)));
	unsigned nodes[VEC_POSE_NODES + 4], places[VEC_POSE_NODES + 4];   /* the nodes with a rotation, and where a frame has it */
	real const inverse_yaw_fraction = 1.0f - yaw_fraction, inverse_pitch_fraction = 1.0f - pitch_fraction;
	boolean const fits = fraction_fits(yaw_fraction) && fraction_fits(pitch_fraction);
	long const node_count = *(unsigned short const *)&animation->node_count;
	unsigned long rotation_flags = 0, translation_flags = 0;
	unsigned at = 0;
	long count = 0, k, left = 0;
	vf yaw, yaw_rest, pitch, pitch_rest;

	if (node_count > VEC_POSE_NODES)
	{
		return -1;
	}
	fractions[0] = yaw_fraction;
	fractions[1] = inverse_yaw_fraction;
	fractions[2] = pitch_fraction;
	fractions[3] = inverse_pitch_fraction;
	for (k = 0; k < 4; k++)
	{
		vec_touch(frames[k]);
		vec_touch(frames[k] + 128);
	}
	/* the walk over the frames, as the game's: a rotation takes 8 bytes, a translation 12 (and a scale none: aiming_frames.h). The translations, which
	few nodes have, are done here */
	for (k = 0; k < node_count; k++)
	{
		if (!(k & 31))
		{
			rotation_flags = animation->nodes_with_rotation_flags[k >> 5];
			translation_flags = animation->nodes_with_translation_flags[k >> 5];
		}
		if (rotation_flags & 1)
		{
			nodes[count] = (unsigned)k;
			places[count++] = at;
			at += 8;
		}
		rotation_flags >>= 1;
		if (translation_flags & 1)
		{
			/* (read by the vector unit, from any address, and put down where a float may lie: the float unit's own reads trap at an address that is no
			multiple of 4, which a broken map's animation may have. The game's loop copies them as whole numbers) */
			real room[4][4] __attribute__((aligned(16)));
			real_point3d *translation = &node_orientations[k].translation;
			real_point3d const *translation00 = (real_point3d const *)room[0], *translation10 = (real_point3d const *)room[1];
			real_point3d const *translation01 = (real_point3d const *)room[2], *translation11 = (real_point3d const *)room[3];
			long frame;

			for (frame = 0; frame < 4; frame++)
			{
				vec_st(vec_load12((float const *)(frames[frame] + at)), 0, room[frame]);
			}
			at += 12;
			translation->x +=
				(translation01->x*inverse_yaw_fraction+translation11->x*yaw_fraction)*pitch_fraction+
				(translation00->x*inverse_yaw_fraction+translation10->x*yaw_fraction)*inverse_pitch_fraction;
			translation->y +=
				(translation01->y*inverse_yaw_fraction+translation11->y*yaw_fraction)*pitch_fraction+
				(translation00->y*inverse_yaw_fraction+translation10->y*yaw_fraction)*inverse_pitch_fraction;
			translation->z +=
				(translation00->z*inverse_yaw_fraction+translation10->z*yaw_fraction)*inverse_pitch_fraction+
				(translation01->z*inverse_yaw_fraction+translation11->z*yaw_fraction)*pitch_fraction;
		}
		translation_flags >>= 1;
	}
	if (!count)
	{
		return 0;
	}
	if (!fits)
	{
		for (k = 0; k < count; k++)
		{
			vec_pose_aim_node(frames, places[k], yaw_fraction, pitch_fraction, &node_orientations[nodes[k]]);
		}
		return count;
	}
	/* (the last group filled up with the last node) */
	for (k = count; k & 3; k++)
	{
		nodes[k] = nodes[count - 1];
		places[k] = places[count - 1];
	}
	{
		vf const both = vec_ld(0, fractions);

		yaw = vec_splat(both, 0);
		yaw_rest = vec_splat(both, 1);
		pitch = vec_splat(both, 2);
		pitch_rest = vec_splat(both, 3);
	}
	for (k = 0; k < count; k += 4)
	{
		unsigned const at0 = places[k], at1 = places[k + 1], at2 = places[k + 2], at3 = places[k + 3];
		struct real_orientation *const o0 = &node_orientations[nodes[k]], *const o1 = &node_orientations[nodes[k + 1]];
		struct real_orientation *const o2 = &node_orientations[nodes[k + 2]], *const o3 = &node_orientations[nodes[k + 3]];
		boolean const done = at3 - at0 == 24 ? aim_four(frames, at0, at1, at2, at3, TRUE, yaw, yaw_rest, pitch, pitch_rest, o0, o1, o2, o3) :
			aim_four(frames, at0, at1, at2, at3, FALSE, yaw, yaw_rest, pitch, pitch_rest, o0, o1, o2, o3);

		if (!done)
		{
			long lane;

			for (lane = k; lane < k + 4 && lane < count; lane++)
			{
				vec_pose_aim_node(frames, places[lane], yaw_fraction, pitch_fraction, &node_orientations[nodes[lane]]);
				left++;
			}
		}
	}
	return left;
}

VEC_ALONE long vec_pose_frame(struct animation const *animation, byte const *data, byte const *default_data, struct real_orientation *node_orientations)
{
	vf const scale = ALL_LANES(1.f / 32767);
	long const node_count = *(unsigned short const *)&animation->node_count;
	unsigned long rotation_flags = 0, translation_flags = 0, scale_flags = 0;
	unsigned *to = (unsigned *)node_orientations;
	long k;

	if (node_count > VEC_POSE_NODES)
	{
		return -1;
	}
	vec_touch(data);
	vec_touch(data + 128);
	vec_touch(default_data);
	vec_touch(default_data + 128);
	for (k = 0; k < node_count; k++, to += 8)
	{
		byte const *from;

		if (!(k & 31))
		{
			rotation_flags = animation->nodes_with_rotation_flags[k >> 5];
			translation_flags = animation->nodes_with_translation_flags[k >> 5];
			scale_flags = animation->nodes_with_scale_flags[k >> 5];
		}
		if (rotation_flags & 1)
		{
			from = data;
			data += 8;
		}
		else
		{
			from = default_data;
			default_data += 8;
		}
		rotation_flags >>= 1;
		store16(vec_product(vec_ctf(vec_unpackh(load8(from)), 0), scale), (float *)to);
		if (translation_flags & 1)
		{
			from = data;
			data += 12;
		}
		else
		{
			from = default_data;
			default_data += 12;
		}
		translation_flags >>= 1;
		to[4] = ((unsigned const *)from)[0];
		to[5] = ((unsigned const *)from)[1];
		to[6] = ((unsigned const *)from)[2];
		if (scale_flags & 1)
		{
			from = data;
			data += 4;
		}
		else
		{
			from = default_data;
			default_data += 4;
		}
		scale_flags >>= 1;
		to[7] = *(unsigned const *)from;
	}
	return 0;
}

#endif
