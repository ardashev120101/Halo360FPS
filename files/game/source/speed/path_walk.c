/*
PATH_WALK.C

Halo 360 FPS (2026-12-23): path_walk.h. A search that leads a path round a crowd asks for each of the crowd, on either side, how
far one may go over the level's surfaces, five walks each: some ten thousand surfaces are crossed for one flood's charge, and
the search took 5 to 12 ms, the longest single piece of the step (Halo 360 FPS, 343 Guilty Spark). Each surface cost about 1,350
cycles: its edges and corners lie scattered in the level's lists, and each edge has a division and three decisions the processor
cannot foresee.

Here a surface's edges are put together once a search (at most eight, the most there is), and a walk asks four at a time. For an
edge from a to a + e (as one inside sees it, the surface on its left), a walk from p along d:
  c = e x (p - a)      how far inside of the edge the walk begins (times the edge's length)
  v = d x e            how fast it comes nearer; above nought: it may leave by this edge, below: it came in by it
  t = c / v            where it meets the edge's line; the original keeps the greatest t of those it came in by and the least of
                       those it may leave by, and asks both against the walk's end
  c - end * v > 0      says the same without a division: at the walk's end one is still inside of this edge
So: inside of all edges at the end: the walk ends here and meets nothing, the answer of most walks' last surface. Otherwise it goes
on by the edge with the least t, if somebody may go beyond. Both are answered here only when it is plain: every number that is near
its limit, two edges near one another (a corner), one it came in by not behind it, more than eight edges, and every surface where
the walk is stopped goes to the original's own function, whose numbers are the answer. Tested against it to the last bit.
*/

#include "cseries.h"
#include "math/real_math.h"
#include "physics/breakable_surfaces.h"
#include "physics/collision_bsp.h"
#include "physics/collision_bsp_definitions.h"
#include "structures/structure_bsp_definitions.h"
#include "path_walk.h"

#define EDGES 8

typedef float four __attribute__((vector_size(16)));
typedef int four_bits __attribute__((vector_size(16)));

struct path_walk_surface
{
	four x[2], y[2], across[2], up[2];   /* the edges' beginnings and ways; fewer than eight: the first ones again */
	four_bits next[2];                    /* the surface beyond each, NONE where nobody may go */
	long groups;                          /* of four edges; 0: the original's function is to be asked */
	long unused[7];
};
typedef char path_walk_surface_fits[sizeof(struct path_walk_surface) <= 256 ? 1 : -1];

#ifdef __ALTIVEC__
#include <altivec.h>
#define ALL_ABOVE(a, b) vec_all_gt((__vector float)(a), (__vector float)(b))
#define ANY(bits) vec_any_ne((__vector unsigned int)(bits), (__vector unsigned int){ 0, 0, 0, 0 })
#define ONE_OVER_ABOUT(a) ((four)vec_re((__vector float)(a)))
static __inline__ four least(four a, four b) { return (four)vec_min((__vector float)a, (__vector float)b); }
/* (straight from memory: by way of the other registers it would wait for its own store) */
static __inline__ four all_of(float const *value)
{
	__vector float const there = vec_lde(0, value);

	return (four)vec_splat(vec_perm(there, there, vec_lvsl(0, value)), 0);
}
#else
static __inline__ four all_of(float const *value) { return (four){ *value, *value, *value, *value }; }
static __inline__ int any_bits(four_bits bits) { return (bits[0] | bits[1] | bits[2] | bits[3]) != 0; }
#define ANY(bits) any_bits(bits)
#define ALL_ABOVE(a, b) (!any_bits(~((a) > (b))))
#define ONE_OVER_ABOUT(a) ((four){ 1.0f, 1.0f, 1.0f, 1.0f } / (a))
static __inline__ four least(four a, four b)
{
	four_bits const first = a < b;

	return (four)(((four_bits)a & first) | ((four_bits)b & ~first));
}
#endif
#define SIZE_OF(a) ((four)((four_bits)(a) & (four_bits){ 0x7fffffff, 0x7fffffff, 0x7fffffff, 0x7fffffff }))
#define ALL(value) ((four){ value, value, value, value })

/* ---------- a surface's edges put together */

/* (as structure_test_ray2d asks it of the surface beyond) */
static boolean may_go(
	struct path_walk const *walk,
	struct collision_bsp const *bsp,
	long surface_index)
{
	byte flags = path_structure_pathfinding_surface(walk->structure, surface_index);

	if (!flags)
		return FALSE;
	if (!walk->ignore_broken_surfaces && (flags & 0x80))
	{
		struct collision_surface const *surface = TAG_BLOCK_GET_ELEMENT(&bsp->surfaces, surface_index, struct collision_surface);

		return BIT_VECTOR_TEST_FLAG((long *)breakable_surface_flags_get(), surface->breakable_surface_index) != 0;
	}
	return TRUE;
}

static void surface_take(
	struct path_walk *walk,
	struct collision_bsp const *bsp,
	long surface_index,
	struct path_walk_surface *out)
{
	float *x = (float *)out->x, *y = (float *)out->y, *across = (float *)out->across, *up = (float *)out->up;
	int *next = (int *)out->next, count = 0, k;
	long first_edge_index, edge_index;

	out->groups = 0;
	if (!collision_bsp_valid_surface_index(bsp, surface_index))
		return;
	first_edge_index = edge_index = TAG_BLOCK_GET_ELEMENT(&bsp->surfaces, surface_index, struct collision_surface)->first_edge_index;
	do
	{
		struct collision_edge const *edge;
		struct collision_vertex const *begins, *ends;
		int reverse;

		if (count == EDGES || !collision_surface_edge_ring_continues(bsp, edge_index, (short)count))
			return;
		edge = TAG_BLOCK_GET_ELEMENT(&bsp->edges, edge_index, struct collision_edge);
		reverse = edge->surface_indices[1] == surface_index;
		begins = TAG_BLOCK_GET_ELEMENT(&bsp->vertices, edge->vertex_indices[reverse], struct collision_vertex);
		ends = TAG_BLOCK_GET_ELEMENT(&bsp->vertices, edge->vertex_indices[!reverse], struct collision_vertex);
		x[count] = begins->point.x, y[count] = begins->point.y;
		across[count] = ends->point.x - begins->point.x, up[count] = ends->point.y - begins->point.y;
		next[count] = (int)(may_go(walk, bsp, edge->surface_indices[!reverse]) ? edge->surface_indices[!reverse] : NONE);
		count++;
		edge_index = edge->edge_indices[reverse];
	}
	while (edge_index != first_edge_index);
	if (count < 3)
		return;
	out->groups = count > 4 ? 2 : 1;
	for (k = count; k < 4 * out->groups; k++)
		x[k] = x[k - count], y[k] = y[k - count], across[k] = across[k - count], up[k] = up[k - count], next[k] = next[k - count];
}

void path_walk_begin(
	struct path_walk *walk,
	struct structure_bsp const *structure,
	boolean ignore_broken_surfaces)
{
	walk->structure = structure;
	walk->ignore_broken_surfaces = ignore_broken_surfaces;
	walk->surfaces = (struct path_walk_surface *)(((unsigned long)walk->room + 127) & ~127ul);
	csmemset(walk->surface_indices, NONE, sizeof(walk->surface_indices));
}

/* ---------- the walk */

boolean path_walk_ray2d(
	struct path_walk *walk,
	real_point2d const *point,
	long surface_index,
	real_vector2d const *direction,
	real distance,
	struct structure_test_ray2d_result *result)
{
	struct collision_bsp const *bsp = TAG_BLOCK_GET_ELEMENT(&walk->structure->collision_bsp, 0, struct collision_bsp);
	four const px = all_of(&point->x), py = all_of(&point->y), di = all_of(&direction->i), dj = all_of(&direction->j), end = all_of(&distance);
	four const far_off = ALL(1.0e30f);
	/* (what the sums' rounding, the original's and these, can make of them: some units in the last place of their greatest part) */
	four const rounding = ALL(1.0e-6f), least_edge = ALL(1.0e-7f);
	long const first_surface_index = surface_index;
	long crossed = 0;

	/* (none: the original's answer) */
	while (surface_index != NONE)
	{
		unsigned long const place = (unsigned long)surface_index & (PATH_WALK_PLACES - 1);
		struct path_walk_surface *const surface = (struct path_walk_surface *)((unsigned char *)walk->surfaces + place * 256);
		int group;
		four_bits plain_inside[2], leaves[2], doubtful = { 0, 0, 0, 0 };
		four met[2], nearest = far_off;

		if (walk->surface_indices[place] != surface_index)
		{
			surface_take(walk, bsp, surface_index, surface);
			walk->surface_indices[place] = surface_index;
		}
		if (!surface->groups)
			break;
		for (group = 0; group < surface->groups; group++)
		{
			four const rx = px - surface->x[group], ry = py - surface->y[group];
			four const inside = surface->across[group] * ry - surface->up[group] * rx;
			four const nearer = di * surface->up[group] - dj * surface->across[group];
			four const at_end = inside - end * nearer;
			four const about_nearer = rounding * (SIZE_OF(di) * SIZE_OF(surface->up[group]) + SIZE_OF(dj) * SIZE_OF(surface->across[group])) + least_edge;
			four const about = rounding * (SIZE_OF(surface->across[group]) * SIZE_OF(ry) + SIZE_OF(surface->up[group]) * SIZE_OF(rx)) +
				end * about_nearer + least_edge;

			plain_inside[group] = at_end > about;
			/* (an edge it may leave by, and at the walk's end it plainly has) */
			leaves[group] = (nearer > about_nearer) & (-at_end > about);
			doubtful |= ~(plain_inside[group] | leaves[group]);
			met[group] = (four)(((four_bits)(inside * ONE_OVER_ABOUT(nearer)) & leaves[group]) | ((four_bits)far_off & ~leaves[group]));
			nearest = least(nearest, met[group]);
		}
		if (ANY(doubtful))
			break;
		if (!ANY(leaves[0] | (surface->groups > 1 ? leaves[1] : leaves[0])))
		{
			result->distance = distance;
			result->surface_index = surface_index;
			result->edge_index = NONE;
			return FALSE;
		}
		/* the least of them, and nobody near it but the same edge once more */
		{
			union { four_bits all; int one[4]; } beyond;
			four least_one = least(nearest, (four){ nearest[1], nearest[0], nearest[3], nearest[2] });
			four_bits chosen = { 0, 0, 0, 0 }, near = { 0, 0, 0, 0 };

			least_one = least(least_one, (four){ least_one[2], least_one[3], least_one[0], least_one[1] });
			least_one = least_one + SIZE_OF(least_one) * ALL(0.002f) + ALL(0.0005f);
			for (group = 0; group < surface->groups; group++)
			{
				four_bits const this_one = met[group] < least_one;

				chosen |= surface->next[group] & this_one;
				near |= ~surface->next[group] & this_one;
			}
			/* (all that are chosen lead to the same surface when each bit is set in all of them or in none) */
			chosen |= (four_bits){ chosen[1], chosen[0], chosen[3], chosen[2] }, near |= (four_bits){ near[1], near[0], near[3], near[2] };
			chosen |= (four_bits){ chosen[2], chosen[3], chosen[0], chosen[1] }, near |= (four_bits){ near[2], near[3], near[0], near[1] };
			beyond.all = chosen;
			if (ANY(chosen & near) || beyond.one[0] == NONE)
				break;
			/* (in circles round a corner: the original's from its beginning, which ends as soon) */
			if (++crossed > RAY_SURFACES_MOST)
			{
				surface_index = first_surface_index;
				break;
			}
			surface_index = beyond.one[0];
		}
	}

	/* the original's own function from here on: its numbers are the answer */
	return structure_test_ray2d(walk->structure, walk->ignore_broken_surfaces, point, surface_index, direction, distance, result);
}
