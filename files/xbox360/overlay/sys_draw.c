/* sys_draw: see sys_draw.h. */
#include <math.h>
#include "sys_draw.h"
#include "sys_font.h"

#define GLOW_STEPS 28

struct sys_rgba sys_rgb(unsigned int rgb, float alpha)
{
	struct sys_rgba colour = { (float)(rgb >> 16 & 255) / 255.0f, (float)(rgb >> 8 & 255) / 255.0f,
		(float)(rgb & 255) / 255.0f, alpha };

	return colour;
}

struct sys_rgba sys_mix(struct sys_rgba a, struct sys_rgba b, float t)
{
	struct sys_rgba colour = { a.r + (b.r - a.r) * t, a.g + (b.g - a.g) * t, a.b + (b.b - a.b) * t, a.a + (b.a - a.a) * t };

	return colour;
}

void sys_draw_begin(struct sys_list *list, struct sys_vertex *room, int most, int screen_width, int screen_height)
{
	list->vertices = room;
	list->most = most;
	list->count = 0;
	list->full = 0;
	list->pixels_per_unit = (float)screen_height / SYS_UNITS_HIGH;
	list->width = (float)screen_width / list->pixels_per_unit;
}

static void vertex(struct sys_list *list, float x, float y, struct sys_rgba colour, float u, float v, float sharp)
{
	struct sys_vertex *at = &list->vertices[list->count++];

	at->x = x / list->width * 2.0f - 1.0f;
	at->y = 1.0f - y / SYS_UNITS_HIGH * 2.0f;
	at->z = 0.5f;
	at->colour = colour;
	at->u = u;
	at->v = v;
	at->sharp = sharp;
}

static int room(struct sys_list *list, int count)
{
	if (list->count + count > list->most)
	{
		list->full = 1;
		return 0;
	}
	return 1;
}

void sys_triangle(struct sys_list *list, const float *x, const float *y, const struct sys_rgba *colour)
{
	const struct sys_font *font = sys_font();
	float u = (float)font->disc_x / (float)font->sheet_width, v = (float)font->disc_y / (float)font->sheet_height;
	int corner;

	if (!room(list, 3))
		return;
	for (corner = 0; corner < 3; corner++)
		vertex(list, x[corner], y[corner], colour[corner], u, v, 2.0f * (float)font->spread);
}

void sys_quad(struct sys_list *list, const float *x, const float *y, const struct sys_rgba *colour)
{
	float tx[3] = { x[0], x[2], x[3] }, ty[3] = { y[0], y[2], y[3] };
	struct sys_rgba tc[3] = { colour[0], colour[2], colour[3] };

	sys_triangle(list, x, y, colour);
	sys_triangle(list, tx, ty, tc);
}

void sys_rect(struct sys_list *list, float left, float top, float width, float height, struct sys_rgba upper,
	struct sys_rgba lower)
{
	float x[4] = { left, left + width, left + width, left }, y[4] = { top, top, top + height, top + height };
	struct sys_rgba colour[4] = { upper, upper, lower, lower };

	sys_quad(list, x, y, colour);
}

void sys_sheet_piece(struct sys_list *list, const float *x, const float *y, float sheet_left, float sheet_top,
	float sheet_right, float sheet_bottom, float scale, struct sys_rgba upper, struct sys_rgba lower)
{
	const struct sys_font *font = sys_font();
	float w = (float)font->sheet_width, h = (float)font->sheet_height;
	float u[4] = { sheet_left / w, sheet_right / w, sheet_right / w, sheet_left / w };
	float v[4] = { sheet_top / h, sheet_top / h, sheet_bottom / h, sheet_bottom / h };
	struct sys_rgba colour[4] = { upper, upper, lower, lower };
	static const int order[6] = { 0, 1, 2, 0, 2, 3 };
	float sharp = 2.0f * (float)font->spread * scale * list->pixels_per_unit;
	int index;

	if (!room(list, 6))
		return;
	for (index = 0; index < 6; index++)
		vertex(list, x[order[index]], y[order[index]], colour[order[index]], u[order[index]], v[order[index]], sharp);
}

/* Nine pieces of the disc: a quarter in each corner, its middle lines stretched along the sides. Each piece goes
   past the edge as far as the distances do, for a smooth edge. The colour follows the height. */
void sys_rounded(struct sys_list *list, float left, float top, float width, float height, float radius,
	struct sys_rgba upper, struct sys_rgba lower)
{
	const struct sys_font *font = sys_font();
	float scale, reach, far = (float)(font->disc_radius + font->spread);
	float xs[4], ys[4], us[4], vs[4];
	int column, row;

	if (radius < 0.5f)
		radius = 0.5f;
	scale = radius / (float)font->disc_radius;
	reach = (float)font->spread * scale;
	xs[0] = left - reach; xs[1] = left + radius; xs[2] = left + width - radius; xs[3] = left + width + reach;
	ys[0] = top - reach; ys[1] = top + radius; ys[2] = top + height - radius; ys[3] = top + height + reach;
	us[0] = (float)font->disc_x - far; us[1] = us[2] = (float)font->disc_x; us[3] = (float)font->disc_x + far;
	vs[0] = (float)font->disc_y - far; vs[1] = vs[2] = (float)font->disc_y; vs[3] = (float)font->disc_y + far;
	for (row = 0; row < 3; row++)
		for (column = 0; column < 3; column++)
		{
			float x[4] = { xs[column], xs[column + 1], xs[column + 1], xs[column] };
			float y[4] = { ys[row], ys[row], ys[row + 1], ys[row + 1] };
			float t0 = (ys[row] - top) / height, t1 = (ys[row + 1] - top) / height;

			if (xs[column + 1] <= xs[column] || ys[row + 1] <= ys[row])
				continue;
			t0 = t0 < 0.0f ? 0.0f : t0 > 1.0f ? 1.0f : t0;
			t1 = t1 < 0.0f ? 0.0f : t1 > 1.0f ? 1.0f : t1;
			sys_sheet_piece(list, x, y, us[column], vs[row], us[column + 1], vs[row + 1], scale,
				sys_mix(upper, lower, t0), sys_mix(upper, lower, t1));
		}
}

/* the side-way at point i of a line: the mean of its two pieces' (a corner's is not lengthened: lines here bend
   gently) */
static void side_at(const float *x, const float *y, int count, int closed, int i, float *sx, float *sy)
{
	int before = i > 0 ? i - 1 : closed ? count - 1 : 0, after = i < count - 1 ? i + 1 : closed ? 0 : count - 1;
	float dx = x[after] - x[before], dy = y[after] - y[before], length = sqrtf(dx * dx + dy * dy);

	if (length <= 0.0f)
	{
		*sx = 0.0f;
		*sy = 0.0f;
		return;
	}
	/* (to the right of the way, with y down) */
	*sx = -dy / length;
	*sy = dx / length;
}

void sys_stroke(struct sys_list *list, const float *x, const float *y, int count, int closed, float width, float offset,
	float soft, struct sys_rgba colour)
{
	struct sys_rgba clear = colour;
	float across[4], minimum = 0.75f / list->pixels_per_unit;
	struct sys_rgba shade[4];
	int i, strip;

	clear.a = 0.0f;
	if (soft < minimum)
		soft = minimum;
	/* (thinner than a pixel: as wide as one, fainter) */
	if (width < 1.0f / list->pixels_per_unit)
	{
		colour.a *= width * list->pixels_per_unit;
		width = 1.0f / list->pixels_per_unit;
	}
	across[0] = offset - width * 0.5f - soft * 0.5f;
	across[1] = offset - width * 0.5f + soft * 0.5f;
	across[2] = offset + width * 0.5f - soft * 0.5f;
	across[3] = offset + width * 0.5f + soft * 0.5f;
	if (across[1] > across[2])
		across[1] = across[2] = offset;
	shade[0] = clear; shade[1] = colour; shade[2] = colour; shade[3] = clear;
	for (i = 0; i < (closed ? count : count - 1); i++)
	{
		int next = (i + 1) % count;
		float ax, ay, bx, by;

		side_at(x, y, count, closed, i, &ax, &ay);
		side_at(x, y, count, closed, next, &bx, &by);
		for (strip = 0; strip < 3; strip++)
		{
			float qx[4] = { x[i] + ax * across[strip], x[next] + bx * across[strip], x[next] + bx * across[strip + 1],
				x[i] + ax * across[strip + 1] };
			float qy[4] = { y[i] + ay * across[strip], y[next] + by * across[strip], y[next] + by * across[strip + 1],
				y[i] + ay * across[strip + 1] };
			struct sys_rgba qc[4] = { shade[strip], shade[strip], shade[strip + 1], shade[strip + 1] };

			if (across[strip + 1] > across[strip])
				sys_quad(list, qx, qy, qc);
		}
	}
}

void sys_glow(struct sys_list *list, float centre_x, float centre_y, float radius_x, float radius_y,
	struct sys_rgba inner, struct sys_rgba middle, float at)
{
	struct sys_rgba clear = middle;
	int step;

	clear.a = 0.0f;
	for (step = 0; step < GLOW_STEPS; step++)
	{
		float a0 = 6.2831853f * (float)step / GLOW_STEPS, a1 = 6.2831853f * (float)(step + 1) / GLOW_STEPS;
		float c0 = cosf(a0), s0 = sinf(a0), c1 = cosf(a1), s1 = sinf(a1);
		float x[3] = { centre_x, centre_x + c0 * radius_x * at, centre_x + c1 * radius_x * at };
		float y[3] = { centre_y, centre_y + s0 * radius_y * at, centre_y + s1 * radius_y * at };
		struct sys_rgba colour[3] = { inner, middle, middle };
		float qx[4] = { x[1], x[2], centre_x + c1 * radius_x, centre_x + c0 * radius_x };
		float qy[4] = { y[1], y[2], centre_y + s1 * radius_y, centre_y + s0 * radius_y };
		struct sys_rgba qc[4] = { middle, middle, clear, clear };

		sys_triangle(list, x, y, colour);
		sys_quad(list, qx, qy, qc);
	}
}
