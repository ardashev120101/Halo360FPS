/*
XENON_LIGHT_BOUNDS.H

Halo 360 FPS (2026-12-21): the part of the picture a moving light or a shadow can change (light_bounds.h), from the numbers
the vertex shader works with. Arithmetic only, so that the Mac tests it.

A light's draws take their brightness from a texture of the distance to the light, looked up by the point's place in a box
around it, its sides along the world's axes: outside the box the texture's border is black and the draw adds nothing. A
shadow's draws take the shadow from a picture and a fade that reach over a box as well, its sides along the shadow's own axes.
Every point of a box is on the picture within the smallest and the largest place of its corners. A box that goes past the eye
is cut there first: no draw shows anything nearer than LIGHT_BOUNDS_NEAR, and what is left has corners where the cut goes
through the box's edges. For a light the same for the ball that holds every texel that is not black, by the two planes through
the eye that touch it. What is in both is kept, two pixels wider than it comes out.
*/
#ifndef XENON_LIGHT_BOUNDS_H
#define XENON_LIGHT_BOUNDS_H

#include <math.h>

/* the vertex shader's way from the world to the picture (nv2a_vsh.c, the last lines of every program) */
struct light_view
{
	const float *world;           /* four rows of four: x, y, z, w before the division (the game's constants 0 to 3) */
	const float *scale, *offset;  /* the game's constants 58 and 59 */
	const float *viewport_scale, *viewport_offset;
	float shift;                  /* the menus' (screen_offset) */
	int width, height;            /* the picture's */
};

/* (picture_rows_begin) rows `from` up to `to` of the game's 480 as the screen's own, `height` of them: from `first` up to `end`, a row more
on either side, for a bar's edge may lie within one */
static inline void picture_rows_on_screen(int from, int to, int height, int *first, int *end)
{
	const int above = from * height / 480 - 1, below = (to * height + 479) / 480 + 1;

	*first = above < 0 ? 0 : above;
	*end = below > height ? height : below;
}

/* (the game's cameras draw from 0.0625 on) */
#define LIGHT_BOUNDS_NEAR 0.01f

/* the smallest and the largest place, along one of the picture's axes and before the shader's viewport step (x / w), of a
box's part before the eye. corners: each by its three bits, one for each of the box's own axes. 1; 0: no part of it is before
the eye; -1: it cannot be said (a number that is none) */
static int light_box_range(const float *row, const float *w_row, const float (*corners)[3], float *least, float *most)
{
	float x[8], w[8];
	int corner, bit, places = 0;

	for (corner = 0; corner < 8; corner++)
	{
		const float *const at = corners[corner];

		x[corner] = row[0] * at[0] + row[1] * at[1] + row[2] * at[2] + row[3];
		w[corner] = w_row[0] * at[0] + w_row[1] * at[1] + w_row[2] * at[2] + w_row[3];
		if (!(fabsf(x[corner]) < 1.0e9f) || !(fabsf(w[corner]) < 1.0e9f))
			return -1;
	}
	for (corner = 0; corner < 8; corner++)
		/* (0: the corner itself; the others: where the edge to its neighbour along one axis goes past the eye) */
		for (bit = 0; bit < 8; bit = bit ? bit << 1 : 1)
		{
			const int other = corner ^ bit;
			float place;

			if (!bit && w[corner] > LIGHT_BOUNDS_NEAR)
				place = x[corner] / w[corner];
			else if (bit & ~corner && (w[corner] > LIGHT_BOUNDS_NEAR) != (w[other] > LIGHT_BOUNDS_NEAR))
				place = (x[corner] + (x[other] - x[corner]) * (LIGHT_BOUNDS_NEAR - w[corner]) / (w[other] - w[corner])) / LIGHT_BOUNDS_NEAR;
			else
				continue;
			if (!places || place < *least)
				*least = place;
			if (!places || place > *most)
				*most = place;
			places++;
		}
	return places > 0;
}

/* a plane through the eye, x = t w, touches the ball where (X - t W)^2 = r^2 |row - t w_row|^2 */
static int light_ball_range(const float *row, const float *w_row, const float *center, float reach, float *least, float *most)
{
	const float x = row[0] * center[0] + row[1] * center[1] + row[2] * center[2] + row[3];
	const float w = w_row[0] * center[0] + w_row[1] * center[1] + w_row[2] * center[2] + w_row[3];
	const float square = reach * reach;
	const float a = w * w - square * (w_row[0] * w_row[0] + w_row[1] * w_row[1] + w_row[2] * w_row[2]);
	const float b = x * w - square * (row[0] * w_row[0] + row[1] * w_row[1] + row[2] * w_row[2]);
	const float c = x * x - square * (row[0] * row[0] + row[1] * row[1] + row[2] * row[2]);
	const float under = b * b - a * c;
	float root;

	if (!(w > 0.0f) || !(a > 1.0e-4f * w * w) || !(under >= 0.0f))
		return 0;
	root = sqrtf(under);
	*least = (b - root) / a;
	*most = (b + root) / a;
	return 1;
}

/* a light's box: `reach` to each side of it along the world's axes */
static void light_bounds_light(const float *center, float reach, float corners[8][3])
{
	int corner, axis;

	for (corner = 0; corner < 8; corner++)
		for (axis = 0; axis < 3; axis++)
			corners[corner][axis] = center[axis] + (corner >> axis & 1 ? reach : -reach);
}

/* a shadow's box: its picture reaches `radius` to each side of the object along forward and left, its fade from half of that
before the object to four times that behind it, along up (away from the light); a 64th more all round, for the filter */
static void light_bounds_shadow(const float *center, const float *forward, const float *left, const float *up, float radius,
	float corners[8][3])
{
	const float reach = radius * (1.0f + 1.0f / 64.0f);
	int corner, axis;

	for (corner = 0; corner < 8; corner++)
		for (axis = 0; axis < 3; axis++)
			corners[corner][axis] = center[axis] + forward[axis] * (corner & 1 ? reach : -reach) +
				left[axis] * (corner & 2 ? reach : -reach) + up[axis] * (corner & 4 ? reach * 4.0f : reach * -0.5f);
}

/* rectangle: left, top, the first column and row past it, in pixels of the picture, of what lies in the box of these corners.
ball: how far a texel that is not black lies from the light at center, 0: not known, or no light. 0: it cannot be said, the
whole picture */
static int light_bounds_rectangle(const struct light_view *v, const float (*corners)[3], const float *center, float ball,
	int rectangle[4])
{
	const float *const w_row = v->world + 12;
	int axis;

	for (axis = 0; axis < 2; axis++)
	{
		const float *const row = v->world + axis * 4;
		const float across = v->viewport_scale[axis] != 0.0f ? v->viewport_scale[axis] : 1.0f;
		const float half = (axis ? v->height : v->width) * 0.5f, size = axis ? (float)v->height : (float)v->width;
		float least, most, ball_least, ball_most, first, last;
		const int before = light_box_range(row, w_row, corners, &least, &most);

		if (before < 0)
			return 0;
		if (!before)
		{
			/* (the first pixel alone, which is as good as none) */
			rectangle[0] = rectangle[1] = 0;
			rectangle[2] = rectangle[3] = 1;
			return 1;
		}
		if (ball > 0.0f && light_ball_range(row, w_row, center, ball, &ball_least, &ball_most))
		{
			least = ball_least > least ? ball_least : least;
			most = ball_most < most ? ball_most : most;
		}
		/* (the shader's viewport step, then the GPU's: the picture's middle, half a pixel up and left; rows go down) */
		first = (least * v->scale[axis] + v->offset[axis] + 0.5f + (axis ? 0.0f : v->shift) - v->viewport_offset[axis]) / across;
		last = (most * v->scale[axis] + v->offset[axis] + 0.5f + (axis ? 0.0f : v->shift) - v->viewport_offset[axis]) / across;
		if (axis)
			first = -first, last = -last;
		first = first * half + half - 0.5f;
		last = last * half + half - 0.5f;
		if (first > last)
		{
			const float other = first;

			first = last;
			last = other;
		}
		first -= 2.0f;
		last += 3.0f;
		/* (not a number, or nothing left: the first pixel alone, which is as good as none) */
		if (!(first > 0.0f))
			first = 0.0f;
		if (!(last < size))
			last = size;
		if (first > size - 1.0f)
			first = size - 1.0f;
		if (last < 1.0f)
			last = 1.0f;
		rectangle[axis] = (int)first;
		rectangle[axis + 2] = (int)last;
		if (rectangle[axis + 2] <= rectangle[axis])
			rectangle[axis + 2] = rectangle[axis] + 1;
	}
	return 1;
}

#endif
