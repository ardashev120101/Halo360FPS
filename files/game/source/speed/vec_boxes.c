/*
VEC_BOXES.C

Halo 360 FPS (2026-12-28): vec_boxes.h. The game's own steps for a box (source/structures/structure_visibility.c), and what is done here:

- structure_visibility_dequantize_byte_to_real: value = 255 gives the parent's end; else (end - start) * (value / 255) + start, each step rounded
  by itself. Here the same steps for three numbers at once: a box is kept as its low corner and its high corner. The quotient value / 255 is made as
  value * (1/255) with a last correction from its own remainder, which is the nearest float for each of the 256 values (the test tries all).
- bounding_rectangles_intersect: out if the two boxes lie apart on an axis; across if this one reaches over an end of the other; else in.
- planes_intersect_rectangle: for each plane, the corners behind it, ((n.i x + n.j y) + n.k z) - d < 0: out if all eight are, for some plane; across
  if any is, for any plane; else in. Here without corners, for four planes at once, as cull_fast.h does it: rounding never turns an order round, so the
  greatest of the eight sums is the sum of the greatest products, taken in the same order, and "all behind" is "the greatest below d". (sum - d < 0 is
  sum < d: the game's float unit has numbers small enough that two different floats never leave nought.)
- "in" the game keeps for what lies below: where a box is in front of every plane the planes are not asked again, and where it is in the other box as well
  nothing is. Here every box is asked everything and nothing is kept, because below such a box the answer is never "out":
  a box made in its parent's never reaches out of it. With the parent from L to H: H - L is rounded to at most (H - L) (1 + 2^-24), the quotient is at most
  254/255 (1 + 2^-24), so their product, rounded, is below H - L (1/255 is far more than three roundings) and not below nought; added to L it is between L
  and H, and rounding does not carry it past either, which are floats themselves. (L above H, which only a broken map has: the same, turned round.) So
  the child's greatest sum is not below its parent's least, which is not below d; and its low corner is not above the parent's high one, nor
  its high corner below the parent's low one, which both lie in the other box.
So a box takes one branch: is it out, or not for the vector unit.

The vector unit counts numbers below 2^-126 as nought, and it has to be sure of numbers. Looked at once: the world's box, the light's box, and the planes: every
part finite, of a size of at most 2^40, and nought or at least 2^-40. Looked at for every box: its six numbers are nought or at least 2^-40. Then:
- end - start is nought or at least 2^-63 (a unit in the last place of 2^-40), times a quotient of at least 1/255 at least 2^-71, with a unit in the
  last place of at least 2^-94; the sum with the start is nought or at least that. No number below 2^-126 comes up.
- a plane's products are nought or at least 2^-80, with a unit in the last place of at least 2^-103, and so are their sums; every compare is between numbers
  that are nought or at least that.
- nothing is infinite or not a number.
A box that is not so (or lies deeper than the list of what is to be done is long) is left to the game's own walk, with all that lies below it, at the
place in the order where it stands.
*/

#include "cseries.h"
#include "math/real_math.h"
#include "bsp3d.h"
#include "structures/structure_bsp_definitions.h"
#include "vec_math.h"
#include "vec_boxes.h"

#ifdef VEC_UNIT

enum
{
	VEC_BOXES_WAITING = 64,     /* second children that wait for their turn */
	VEC_BOXES_DEPTH = 512,      /* below this the game's own walk goes on, which ends at 1,024: a broken map's nodes could go round in a circle */
	VEC_BOXES_PLANES = 8
};

#define ALL_LANES(x) ((vf){ (x), (x), (x), (x) })
#define NOUGHT ((vf)VEC_BITS(0))

/* what is asked, as vectors. Four planes a group, one a lane; a lane without a plane has one that nothing is behind */
struct asked
{
	vf low, high;                                       /* the light's or shadow's box */
	struct { vf i, j, k, d; } planes[VEC_BOXES_PLANES / 4];
	long groups;
};

/* x, y, z; the fourth lane nought */
struct box
{
	vf low, high;
};

VEC_INLINE vu first_bytes(vu a, vb b)
{
	vu r;

	__asm__("vmrghb %0,%1,%2" : "=v"(r) : "v"(a), "v"(b));
	return r;
}

/* lanes that are neither nought nor of a size of at least 2^-40 */
VEC_INLINE vu too_small(vf a, vf b)
{
	vu const ones = VEC_BITS(0xffffffffu);

	return (vu)vec_cmpgt(VEC_BITS(2u * VEC_POWER_BITS(-40) - 1u),
		vec_min(vec_add(vec_add((vu)a, (vu)a), ones), vec_add(vec_add((vu)b, (vu)b), ones)));
}

/* lanes above 2^40, infinite or not a number */
VEC_INLINE vu too_big(vf a)
{
	return (vu)vec_cmpgt(vec_and((vu)a, VEC_BITS(0x7fffffffu)), VEC_BITS(VEC_POWER_BITS(40)));
}

/* the box at p in its parent's; *stop: lanes not nought if it is out, or not for the vector unit (then *unfit says so) */
VEC_INLINE struct box box_in(struct asked const *asked, struct box parent, byte const *p, vu *stop, vu *unfit)
{
	vf const part = ALL_LANES(1.f / 255.f), whole = ALL_LANES(255.f);
	vu const pairs = first_bytes(VEC_BITS(0), (vb)vec_perm(vec_ld(0, p), vec_ld(5, p), vec_lvsl(0, p)));
	vu const starts = vec_sr(pairs, VEC_BITS(16)), ends = vec_and(pairs, VEC_BITS(0xffffu));
	vf const start = vec_ctf(starts, 0), end = vec_ctf(ends, 0), size = vec_sub(parent.high, parent.low);
	vf start_part = vec_product(start, part), end_part = vec_product(end, part);
	vf x0, x1, y0, y1, z0, z1;
	vu out;
	struct box b;
	long group;

	start_part = vec_madd(vec_nmsub(start_part, whole, start), part, start_part);
	end_part = vec_madd(vec_nmsub(end_part, whole, end), part, end_part);
	b.low = vec_add(vec_product(size, start_part), parent.low);
	b.high = vec_add(vec_product(size, end_part), parent.low);
	b.low = vec_sel(b.low, parent.high, (vu)vec_cmpeq(starts, VEC_BITS(255)));
	b.high = vec_sel(b.high, parent.high, (vu)vec_cmpeq(ends, VEC_BITS(255)));
	*unfit = too_small(b.low, b.high);

	out = vec_or((vu)vec_cmpgt(b.low, asked->high), (vu)vec_cmpgt(asked->low, b.high));
	x0 = vec_splat(b.low, 0);
	x1 = vec_splat(b.high, 0);
	y0 = vec_splat(b.low, 1);
	y1 = vec_splat(b.high, 1);
	z0 = vec_splat(b.low, 2);
	z1 = vec_splat(b.high, 2);
	for (group = 0; group < asked->groups; group++)
	{
		vf const i = asked->planes[group].i, j = asked->planes[group].j, k = asked->planes[group].k;
		vf const greatest_x = vec_max(vec_product(i, x0), vec_product(i, x1)), greatest_y = vec_max(vec_product(j, y0), vec_product(j, y1));
		vf const greatest_z = vec_max(vec_product(k, z0), vec_product(k, z1));

		out = vec_or(out, (vu)vec_cmpgt(asked->planes[group].d, vec_add(vec_add(greatest_x, greatest_y), greatest_z)));
	}
	*stop = vec_or(*unfit, out);
	return b;
}

/* a box of the game's as low and high corners */
VEC_INLINE void corners(real_rectangle3d const *box, vf *low, vf *high)
{
	real parts[8] __attribute__((aligned(16)));

	parts[0] = box->x0, parts[1] = box->y0, parts[2] = box->z0, parts[3] = 0.0f;
	parts[4] = box->x1, parts[5] = box->y1, parts[6] = box->z1, parts[7] = 0.0f;
	*low = vec_ld(0, parts);
	*high = vec_ld(16, parts);
}

static void rectangle(struct box const *b, real_rectangle3d *box)
{
	real parts[8] __attribute__((aligned(16)));

	vec_st(b->low, 0, parts);
	vec_st(b->high, 16, parts);
	box->x0 = parts[0], box->y0 = parts[1], box->z0 = parts[2];
	box->x1 = parts[4], box->y1 = parts[5], box->z1 = parts[6];
}

/* what is asked made vectors; FALSE: not for the vector unit */
static VEC_ALONE boolean vec_boxes_ask(struct asked *asked, real_rectangle3d const *world, struct box *root, real_rectangle3d const *bounds, long cull_plane_count,
	real_plane3d const *cull_planes)
{
	real planes[VEC_BOXES_PLANES][4] __attribute__((aligned(16)));
	vu wrong;
	long plane, group;

	if (cull_plane_count < 0 || cull_plane_count > VEC_BOXES_PLANES)
	{
		return FALSE;
	}
	corners(bounds, &asked->low, &asked->high);
	corners(world, &root->low, &root->high);
	wrong = vec_or(vec_or(too_small(asked->low, asked->high), too_small(root->low, root->high)),
		vec_or(vec_or(too_big(asked->low), too_big(asked->high)), vec_or(too_big(root->low), too_big(root->high))));
	asked->groups = (cull_plane_count + 3) / 4;
	for (plane = 0; plane < asked->groups * 4; plane++)
	{
		if (plane < cull_plane_count)
		{
			planes[plane][0] = cull_planes[plane].n.i, planes[plane][1] = cull_planes[plane].n.j;
			planes[plane][2] = cull_planes[plane].n.k, planes[plane][3] = cull_planes[plane].d;
		}
		else
		{
			/* (0 < -1: nothing is behind it) */
			planes[plane][0] = planes[plane][1] = planes[plane][2] = 0.0f, planes[plane][3] = -1.0f;
		}
	}
	for (group = 0; group < asked->groups; group++)
	{
		vf const a = vec_ld(0, planes[group * 4]), b = vec_ld(0, planes[group * 4 + 1]);
		vf const c = vec_ld(0, planes[group * 4 + 2]), d = vec_ld(0, planes[group * 4 + 3]);

		wrong = vec_or(wrong, vec_or(vec_or(too_small(a, b), too_small(c, d)), vec_or(vec_or(too_big(a), too_big(b)), vec_or(too_big(c), too_big(d)))));
		VEC_TURN(a, b, c, d, asked->planes[group].i, asked->planes[group].j, asked->planes[group].k, asked->planes[group].d);
	}
	return !vec_some(wrong, VEC_BITS(0xffffffffu));
}

/* a child's own numbers asked for from memory: a node's lie in two places */
VEC_INLINE void touch_child(struct vec_boxes_walk const *walk, long child)
{
	if (child >= 0)
	{
		vec_touch(walk->node_boxes + child * 6);
		vec_touch(&walk->nodes[child]);
	}
	else
	{
		vec_touch(&walk->leaves[child & LONG_MAX]);
	}
}

/* a second child that waits */
struct waiting
{
	struct box parent;
	long child, depth;
};

/* a child, with all that lies below it, by the game's own walk. (That may ask again what it would have known to be "in": the same comes out, as said above,
whatever the size of its numbers: a difference of two floats below 2^-125 is exact, and times less than 1 is not above it) */
static long by_game(struct vec_boxes_walk *walk, long child, struct box const *parent, long depth, long found)
{
	real_rectangle3d parent_bounds;

	rectangle(parent, &parent_bounds);
	walk->left++;
	return walk->game(walk, child, &parent_bounds, depth, found);
}

VEC_ALONE long vec_boxes_surfaces(struct vec_boxes_walk *walk, real_rectangle3d const *world)
{
	struct waiting waiting[VEC_BOXES_WAITING] __attribute__((aligned(16)));
	struct asked asked;
	struct box parent;
	real const center_x = walk->center->x, center_y = walk->center->y, center_z = walk->center->z;
	real const radius = walk->radius, minus_radius = -walk->radius;
	long child = 0, depth = 0, count = 0, found = 0, boxes = 0;

	if (!vec_boxes_ask(&asked, world, &parent, walk->bounds, walk->cull_plane_count, walk->cull_planes))
	{
		return -1;
	}
	for (;;)
	{
		boolean const leaf = child < 0;
		long const index = child & LONG_MAX;
		long designator = NONE;
		byte const *bytes;
		struct box b;
		vu stop, unfit;

		/* (the game passes over a child that is none, or a leaf whose surfaces are not all there) */
		if (leaf)
		{
			struct structure_leaf const *l = &walk->leaves[index];

			if (child == NONE || index >= walk->leaf_count || l->first_surface_reference_index < 0 || l->surface_reference_count < 0 ||
				l->first_surface_reference_index > walk->reference_count - l->surface_reference_count)
			{
				goto next;
			}
			bytes = (byte const *)&l->bounds;
			vec_touch(walk->references + l->first_surface_reference_index * 2);
		}
		else
		{
			if (index >= walk->node_count)
			{
				goto next;
			}
			if (depth >= VEC_BOXES_DEPTH)
			{
				found += by_game(walk, child, &parent, depth, found);
				goto next;
			}
			bytes = walk->node_boxes + index * 6;
			/* (its plane comes from memory while the box is worked out) */
			designator = walk->nodes[index].plane_designator;
			if (designator >= 0 && designator < walk->plane_count)
			{
				vec_touch(&walk->planes[designator]);
			}
		}
		b = box_in(&asked, parent, bytes, &stop, &unfit);
		boxes++;
		if (vec_some(stop, VEC_BITS(0xffffffffu)))
		{
			if (vec_some(unfit, VEC_BITS(0xffffffffu)))
			{
				found += by_game(walk, child, &parent, depth, found);
			}
			goto next;
		}
		if (leaf)
		{
			struct structure_leaf const *l = &walk->leaves[index];
			long const *reference = walk->references + l->first_surface_reference_index * 2;
			long left;

			for (left = l->surface_reference_count; left > 0; left--, reference += 2)
			{
				unsigned long const surface = (unsigned long)*reference, bit = 1ul << (surface & 31);

				if (surface < (unsigned long)walk->surface_count && (walk->drawn[surface >> 5] & bit) && !(walk->flags[surface >> 5] & bit))
				{
					if (found >= walk->maximum_count)
					{
						/* (nothing more is taken, here or below. The game's walk goes on all the same and finds nothing; all that is lost is its line in the
						log about a tree deeper than any, if one lies ahead) */
						goto done;
					}
					walk->flags[surface >> 5] |= bit;
					walk->indices[found++] = (long)surface;
				}
			}
		}
		else
		{
			struct bsp3d_node const *node = &walk->nodes[index];

			if (designator >= 0 && designator < walk->plane_count)
			{
				real_plane3d const *plane = &walk->planes[designator];
				real const distance = center_x * plane->n.i + center_y * plane->n.j + center_z * plane->n.k - plane->d;
				long const first = node->children[0], second = node->children[1];
				boolean const to_first = distance < radius, to_second = distance > minus_radius;

				if (to_first | to_second)
				{
					parent = b;
					depth++;
					if (to_first & to_second)
					{
						if (count == VEC_BOXES_WAITING)
						{
							/* (deeper than any level's tree: the first child by the game's own walk, then on with the second) */
							found += by_game(walk, first, &parent, depth, found);
							child = second;
							continue;
						}
						waiting[count].parent = b;
						waiting[count].child = second;
						waiting[count].depth = depth;
						count++;
						touch_child(walk, second);
					}
					child = to_first ? first : second;
					touch_child(walk, child);
					continue;
				}
			}
		}
next:
		if (!count)
		{
			break;
		}
		count--;
		parent = waiting[count].parent;
		child = waiting[count].child;
		depth = waiting[count].depth;
	}
done:
	walk->boxes += boxes;
	return found;
}

#endif
