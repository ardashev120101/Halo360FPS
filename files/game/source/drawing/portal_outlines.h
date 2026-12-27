/*
PORTAL_OUTLINES.H

Halo 360 FPS (2026-12-21): the outline of each opening between a level's clusters, as the camera sees it, worked out once a walk
(structures/structure_visibility.c).

The walk that finds the clusters in view goes through the openings by every way there is, and the original worked out an
opening's outline anew at each look at it: where many openings meet, 3,118 of them in one walk where at most 392 are different
(The Silent Cartographer, tick 3260), 4.2 ms of every picture. An outline depends on the camera alone, so within one walk the
first one made is every later one.

Nearly half of that time went into cutting each outline by the part of the picture the walk has come through, and nearly every
cut left nothing: the opening lies elsewhere on the screen. The box round an outline says so at once.
*/

#ifndef __PORTAL_OUTLINES_H
#define __PORTAL_OUTLINES_H
#pragma once

#define PORTAL_OUTLINES_MOST 512           /* openings (the maps have at most 200); one past them is worked out each time */
#define PORTAL_OUTLINE_POINTS 4096         /* their corners, some ten each */
#define PORTAL_OUTLINES_APART 0.01f        /* (the picture is about 2 across) far more than the cut's own rounding */

struct portal_outline
{
	unsigned long walk;                    /* the walk it was made in; 0: good for this one look only */
	short result;                          /* portal_hull_from_portal's */
	short vertex_count;
	real_point2d const *vertices;
	real_rectangle2d bounds;               /* round the corners */
	short near_enough;                     /* whether a corner lies within the far plane; NONE: not asked yet */
};

struct portal_outlines
{
	unsigned long walk;                    /* the walk under way, from 1 */
	long points_used;
	struct portal_outline outlines[PORTAL_OUTLINES_MOST][2], other;
	real_point2d points[PORTAL_OUTLINE_POINTS];
};

/* a walk begins: nothing is known */
static __inline void portal_outlines_begin(struct portal_outlines *kept)
{
	if (!++kept->walk)
		kept->walk = 1;
	kept->points_used = 0;
}

/* the opening's outline from this side, if this walk has made it already; *place: where to put it otherwise */
static __inline struct portal_outline *portal_outline_find(struct portal_outlines *kept, long portal_index, long side,
	struct portal_outline **place)
{
	struct portal_outline *outline = portal_index < PORTAL_OUTLINES_MOST ? &kept->outlines[portal_index][side != 0] : &kept->other;

	*place = outline;
	return outline != &kept->other && outline->walk == kept->walk ? outline : NULL;
}

static __inline void portal_outline_bounds(real_rectangle2d *bounds, short vertex_count, real_point2d const *vertices)
{
	short index;

	bounds->x0 = bounds->y0 = REAL_MAX;
	bounds->x1 = bounds->y1 = REAL_MIN;
	for (index = 0; index < vertex_count; index++)
	{
		bounds->x0 = MIN(bounds->x0, vertices[index].x);
		bounds->x1 = MAX(bounds->x1, vertices[index].x);
		bounds->y0 = MIN(bounds->y0, vertices[index].y);
		bounds->y1 = MAX(bounds->y1, vertices[index].y);
	}
}

/* whether nothing of the outline can lie in the part of the picture these are the bounds of */
static __inline boolean portal_outline_apart(struct portal_outline const *outline, real_rectangle2d const *region)
{
	return outline->bounds.x0 > region->x1 + PORTAL_OUTLINES_APART || outline->bounds.x1 < region->x0 - PORTAL_OUTLINES_APART ||
		outline->bounds.y0 > region->y1 + PORTAL_OUTLINES_APART || outline->bounds.y1 < region->y0 - PORTAL_OUTLINES_APART;
}

/* a new one, its corners in the caller's memory: they are kept if there is room (the caller's are used up by its next one) */
static __inline struct portal_outline *portal_outline_keep(struct portal_outlines *kept, struct portal_outline *place, short result,
	short vertex_count, real_point2d const *vertices)
{
	place->result = result;
	place->vertex_count = vertex_count;
	place->vertices = vertices;
	place->near_enough = NONE;
	place->walk = 0;
	portal_outline_bounds(&place->bounds, vertex_count, vertices);
	if (place != &kept->other && vertex_count >= 0 && kept->points_used + vertex_count <= PORTAL_OUTLINE_POINTS)
	{
		csmemcpy(&kept->points[kept->points_used], vertices, vertex_count * sizeof(real_point2d));
		place->vertices = &kept->points[kept->points_used];
		place->walk = kept->walk;
		kept->points_used += vertex_count;
	}
	return place;
}

#endif /* __PORTAL_OUTLINES_H */
