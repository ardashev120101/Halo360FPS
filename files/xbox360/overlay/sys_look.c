/* sys_look: see sys_look.h. Every place and colour below is the mockup's (guide.html, power.html), in its units;
   the names in brackets are the mockup's own (its CSS classes and SVG ids). */
#include <math.h>
#include <string.h>
#include "sys_font.h"
#include "sys_look.h"

#define PATH_MOST 160
#define CURVE_STEPS 10
#define BASELINE 0.817f   /* a CSS line of height 1 in Avenir Next stands its letters this far down (ascent 1000,
                             descent 366: (1 - 1.366) / 2 + 1) */
#define TEXT_DARK 0x1a1a1a

/* ---------- paths: points along lines and curves */

struct path { float x[PATH_MOST], y[PATH_MOST]; int count; };

static void path_to(struct path *path, float x, float y)
{
	if (path->count < PATH_MOST)
	{
		path->x[path->count] = x;
		path->y[path->count] = y;
		path->count++;
	}
}

static void path_start(struct path *path, float x, float y)
{
	path->count = 0;
	path_to(path, x, y);
}

static void path_quad(struct path *path, float cx, float cy, float x, float y)
{
	float x0 = path->x[path->count - 1], y0 = path->y[path->count - 1];
	int step;

	for (step = 1; step <= CURVE_STEPS; step++)
	{
		float t = (float)step / CURVE_STEPS, s = 1.0f - t;

		path_to(path, s * s * x0 + 2 * s * t * cx + t * t * x, s * s * y0 + 2 * s * t * cy + t * t * y);
	}
}

static void path_cubic(struct path *path, float c1x, float c1y, float c2x, float c2y, float x, float y)
{
	float x0 = path->x[path->count - 1], y0 = path->y[path->count - 1];
	int step;

	for (step = 1; step <= CURVE_STEPS; step++)
	{
		float t = (float)step / CURVE_STEPS, s = 1.0f - t;

		path_to(path, s * s * s * x0 + 3 * s * s * t * c1x + 3 * s * t * t * c2x + t * t * t * x,
			s * s * s * y0 + 3 * s * s * t * c1y + 3 * s * t * t * c2y + t * t * t * y);
	}
}

/* a path's x where it crosses this height (the first piece that spans it); paths here go down the screen */
static float path_x_at(const struct path *path, float y)
{
	int i;

	for (i = 0; i + 1 < path->count; i++)
	{
		float y0 = path->y[i], y1 = path->y[i + 1];

		if ((y >= y0 && y <= y1) || (y >= y1 && y <= y0))
			return y1 == y0 ? path->x[i] : path->x[i] + (path->x[i + 1] - path->x[i]) * (y - y0) / (y1 - y0);
	}
	return path->x[y < path->y[0] ? 0 : path->count - 1];
}

/* the points of a path between two heights, as a new path */
static void path_between(const struct path *from, float top, float bottom, struct path *to)
{
	int i;

	to->count = 0;
	for (i = 0; i < from->count; i++)
		if (from->y[i] >= top && from->y[i] <= bottom)
			path_to(to, from->x[i], from->y[i]);
}

static void path_shift(struct path *path, float dx)
{
	int i;

	for (i = 0; i < path->count; i++)
		path->x[i] += dx;
}

/* ---------- gradients: stops down a height */

struct stop { float at; unsigned int rgb; float alpha; };

static struct sys_rgba gradient(const struct stop *stops, int count, float t)
{
	int i;

	if (t <= stops[0].at)
		return sys_rgb(stops[0].rgb, stops[0].alpha);
	for (i = 1; i < count; i++)
		if (t <= stops[i].at)
			return sys_mix(sys_rgb(stops[i - 1].rgb, stops[i - 1].alpha), sys_rgb(stops[i].rgb, stops[i].alpha),
				(t - stops[i - 1].at) / (stops[i].at - stops[i - 1].at));
	return sys_rgb(stops[count - 1].rgb, stops[count - 1].alpha);
}

/* ---------- the body's edge: (bodyPath) M396 0 Q354 270 396 540, whose height goes evenly with t */

static float body_edge(float y)
{
	float t = y / 540.0f;

	return 396.0f - 84.0f * t * (1.0f - t);
}

static void body_edge_path(struct path *path, float dx)
{
	int step;

	path->count = 0;
	for (step = 0; step <= 2 * CURVE_STEPS; step++)
	{
		float y = 540.0f * (float)step / (2 * CURVE_STEPS);

		path_to(path, body_edge(y) + dx, y);
	}
}

/* the band's outer edge (bandClip), from the top to the bottom */
static void band_outer_path(struct path *path)
{
	path_start(path, 417.0f, 0.0f);
	path_quad(path, 412.6f, 28.0f, 409.2f, 56.0f);
	path_quad(path, 408.3f, 63.0f, 413.3f, 63.0f);
	path_to(path, 420.3f, 63.0f);
	path_quad(path, 425.3f, 63.0f, 424.8f, 68.0f);
	path_quad(path, 408.1f, 211.0f, 415.0f, 354.0f);
	path_cubic(path, 415.9f, 372.0f, 399.9f, 383.0f, 400.9f, 400.0f);
	path_quad(path, 406.1f, 470.0f, 417.0f, 540.0f);
}

/* Rows from top to bottom, each from left(y) to right(y), coloured by height with stops over [from, to]
   (right(y) <= left(y): nothing there). Horizontal gradients go by the stops of across over [0, across_width]. */
struct rows
{
	float (*left)(float y);
	float (*right)(float y);
	const struct stop *down;
	int down_count;
	float down_from, down_to;
	const struct stop *across;
	int across_count;
	float across_width;
};

static float zero(float y)
{
	(void)y;
	return 0.0f;
}

static void fill_rows(struct sys_list *list, const struct rows *rows, float top, float bottom, int count)
{
	int row, column;

	for (row = 0; row < count; row++)
	{
		float y0 = top + (bottom - top) * (float)row / (float)count, y1 = top + (bottom - top) * (float)(row + 1) / (float)count;
		float l0 = rows->left(y0), l1 = rows->left(y1), r0 = rows->right(y0), r1 = rows->right(y1);
		struct sys_rgba c0 = rows->down ? gradient(rows->down, rows->down_count, (y0 - rows->down_from) / (rows->down_to - rows->down_from)) : sys_rgb(0, 0);
		struct sys_rgba c1 = rows->down ? gradient(rows->down, rows->down_count, (y1 - rows->down_from) / (rows->down_to - rows->down_from)) : sys_rgb(0, 0);

		if (r0 <= l0 && r1 <= l1)
			continue;
		if (!rows->across)
		{
			float x[4] = { l0, r0, r1, l1 }, y[4] = { y0, y0, y1, y1 };
			struct sys_rgba colour[4] = { c0, c0, c1, c1 };

			sys_quad(list, x, y, colour);
			continue;
		}
		/* across: a piece between each two stops, cut at the row's ends */
		for (column = 0; column + 1 < rows->across_count; column++)
		{
			float a = rows->across[column].at * rows->across_width, b = rows->across[column + 1].at * rows->across_width;
			float xa0 = a < l0 ? l0 : a > r0 ? r0 : a, xb0 = b < l0 ? l0 : b > r0 ? r0 : b;
			float xa1 = a < l1 ? l1 : a > r1 ? r1 : a, xb1 = b < l1 ? l1 : b > r1 ? r1 : b;
			float x[4] = { xa0, xb0, xb1, xa1 }, y[4] = { y0, y0, y1, y1 };
			struct sys_rgba colour[4];

			if (xb0 <= xa0 && xb1 <= xa1)
				continue;
			colour[0] = gradient(rows->across, rows->across_count, xa0 / rows->across_width);
			colour[1] = gradient(rows->across, rows->across_count, xb0 / rows->across_width);
			colour[2] = gradient(rows->across, rows->across_count, xb1 / rows->across_width);
			colour[3] = gradient(rows->across, rows->across_count, xa1 / rows->across_width);
			sys_quad(list, x, y, colour);
		}
	}
}

/* ---------- text as the mockup sets it: its box's top left, CSS size */

static void label(struct sys_list *list, const char *text, float left, float top, float size, unsigned int rgb)
{
	if (!text || !*text)
		return;
	/* (text-shadow: 0 1px 0 rgba(255,255,255,.3) on the dark letters) */
	sys_text(list, text, left, top + size * BASELINE + 1.0f, size, 0.0f, sys_rgb(0xffffff, 0.3f));
	sys_text(list, text, left, top + size * BASELINE, size, 0.0f, sys_rgb(rgb, 1.0f));
}

/* a line that must not be wider than `most`: smaller when it would be, in the middle of the room it has at full size */
static void label_within(struct sys_list *list, const char *text, float left, float top, float size, float most, unsigned int rgb)
{
	float width = text ? sys_text_width(text, size, 0.0f) : 0.0f, fits = width > most ? size * most / width : size;

	label(list, text, left, top + (size - fits) * 0.5f, fits, rgb);
}

/* (hint: light letters, text-shadow 0 1px 1px rgba(0,0,0,.6)) */
static void light_label(struct sys_list *list, const char *text, float left, float top, float size, unsigned int rgb)
{
	if (!text || !*text)
		return;
	sys_text(list, text, left, top + size * BASELINE + 1.0f, size, 0.0f, sys_rgb(0x000000, 0.5f));
	sys_text(list, text, left, top + size * BASELINE, size, 0.0f, sys_rgb(rgb, 1.0f));
}

/* ---------- the mockup's boxes */

/* (panel) radius 7, a light line inside its top left, a dark one inside its bottom right, a grey outline and a faint
   white one outside it */
static void panel(struct sys_list *list, float left, float top, float width, float height, const struct stop *stops,
	int count)
{
	sys_rounded(list, left - 2.0f, top - 2.0f, width + 4.0f, height + 4.0f, 9.0f, sys_rgb(0xffffff, 0.45f), sys_rgb(0xffffff, 0.45f));
	sys_rounded(list, left - 1.0f, top - 1.0f, width + 2.0f, height + 2.0f, 8.0f, sys_rgb(0x868686, 1.0f), sys_rgb(0x868686, 1.0f));
	sys_rounded(list, left, top, width, height, 7.0f, sys_rgb(0xeeeeee, 1.0f), sys_rgb(0x9a9a9a, 1.0f));
	sys_rounded(list, left + 1.0f, top + 1.0f, width - 2.0f, height - 2.0f, 6.0f, gradient(stops, count, 0.0f),
		gradient(stops, count, 1.0f));
	/* (the stops between the ends, as bands over the middle) */
	if (count > 2)
	{
		int i;

		for (i = 0; i + 1 < count; i++)
			sys_rect(list, left + 6.0f, top + 1.0f + (height - 2.0f) * stops[i].at, width - 12.0f,
				(height - 2.0f) * (stops[i + 1].at - stops[i].at), sys_rgb(stops[i].rgb, 1.0f), sys_rgb(stops[i + 1].rgb, 1.0f));
	}
}

static const struct stop panel_stops[] = { { 0.0f, 0xbdbdbd, 1 }, { 0.45f, 0xb3b3b3, 1 }, { 1.0f, 0xaaaaaa, 1 } };

/* (btn) radius 5; (btn sel) lighter. The selected one also gets a green outline and the mockup's green glow above
   and below (glow): a clearer highlight than the mockup's. */
static void button(struct sys_list *list, float left, float top, float width, float height, const char *text,
	float text_left, float text_top, float size, int selected)
{
	if (selected)
	{
		sys_rounded(list, left - 2.0f, top - 2.0f, width + 4.0f, height + 4.0f, 7.0f, sys_rgb(0x56d12a, 1.0f), sys_rgb(0x3fae1c, 1.0f));
		sys_rounded(list, left, top, width, height, 5.0f, sys_rgb(0xffffff, 1.0f), sys_rgb(0xd2d2d2, 1.0f));
		sys_rounded(list, left + 1.0f, top + 1.0f, width - 2.0f, height - 2.0f, 4.0f, sys_rgb(0xf2f2f2, 1.0f),
			sys_rgb(0xdadada, 1.0f));
		sys_glow(list, left + width * 0.5f, top - 2.0f, width * 0.46f, 3.5f, sys_rgb(0x96eb50, 0.95f), sys_rgb(0x78d23c, 0.6f), 0.35f);
		sys_glow(list, left + width * 0.5f, top + height + 2.0f, width * 0.46f, 3.5f, sys_rgb(0x96eb50, 0.95f),
			sys_rgb(0x78d23c, 0.6f), 0.35f);
	}
	else
	{
		sys_rounded(list, left - 1.0f, top - 1.0f, width + 2.0f, height + 2.0f, 6.0f, sys_rgb(0x8a8a8a, 1.0f), sys_rgb(0x8a8a8a, 1.0f));
		sys_rounded(list, left, top, width, height, 5.0f, sys_rgb(0xf0f0f0, 1.0f), sys_rgb(0x9c9c9c, 1.0f));
		sys_rounded(list, left, top + 1.0f, width, height - 2.0f, 5.0f, sys_rgb(0xc9c9c9, 1.0f), sys_rgb(0xb0b0b0, 1.0f));
	}
	label(list, text, text_left, text_top, size, TEXT_DARK);
}

/* (sep) a line two high: dark above, light below */
static void separator(struct sys_list *list, float left, float top, float width)
{
	sys_rect(list, left, top, width, 1.0f, sys_rgb(0x000000, 0.18f), sys_rgb(0x000000, 0.18f));
	sys_rect(list, left, top + 1.0f, width, 1.0f, sys_rgb(0xffffff, 0.6f), sys_rgb(0xffffff, 0.6f));
}

/* (xb xa, xb xbb) a controller button's disc with its letter */
static void pad_button(struct sys_list *list, float left, float top, char letter, int green)
{
	char text[2] = { letter, 0 };
	float width = sys_text_width(text, 11.0f, 0.0f);

	sys_rounded(list, left, top + 1.0f, 17.0f, 17.0f, 8.5f, sys_rgb(0x000000, 0.5f), sys_rgb(0x000000, 0.5f));
	if (green)
		sys_rounded(list, left, top, 17.0f, 17.0f, 8.5f, sys_rgb(0x2f9a1e, 1.0f), sys_rgb(0x5fc43a, 1.0f));
	else
		sys_rounded(list, left, top, 17.0f, 17.0f, 8.5f, sys_rgb(0xb0170f, 1.0f), sys_rgb(0xe8453a, 1.0f));
	sys_rounded(list, left + 3.0f, top + 1.0f, 11.0f, 7.0f, 3.5f, sys_rgb(0xffffff, 0.75f), sys_rgb(0xffffff, 0.0f));
	sys_text(list, text, left + 8.5f - width * 0.5f, top + 12.5f, 11.0f, 0.0f, sys_rgb(0xffffff, 1.0f));
}

/* (Back B, Select A) the two hints in the footer, the discs' left edge at x */
static void hints(struct sys_list *list, float x, float top, float gap)
{
	light_label(list, "Back", x - 6.0f - sys_text_width("Back", 16.0f, 0.0f), top + 1.0f, 16.0f, 0xf2f2f2);
	pad_button(list, x, top, 'B', 0);
	light_label(list, "Select", x - 6.0f - sys_text_width("Select", 16.0f, 0.0f), top + gap + 1.0f, 16.0f, 0xf2f2f2);
	pad_button(list, x, top + gap, 'A', 1);
}

/* ---------- the picture under it: (vig) and the 55% dimming */

static void dim(struct sys_list *list)
{
	int step;
	float cx = list->width * 0.55f, cy = 270.0f, rx = list->width * 0.75f, ry = 540.0f * 0.75f;

	sys_rect(list, 0.0f, 0.0f, list->width, 540.0f, sys_rgb(0x05080a, 0.55f), sys_rgb(0x05080a, 0.55f));
	/* the vignette: clear inside half its size, 55% black at its edge and beyond */
	for (step = 0; step < 32; step++)
	{
		float a0 = 6.2831853f * (float)step / 32.0f, a1 = 6.2831853f * (float)(step + 1) / 32.0f;
		float x[4] = { cx + cosf(a0) * rx * 0.5f, cx + cosf(a1) * rx * 0.5f, cx + cosf(a1) * rx, cx + cosf(a0) * rx };
		float y[4] = { cy + sinf(a0) * ry * 0.5f, cy + sinf(a1) * ry * 0.5f, cy + sinf(a1) * ry, cy + sinf(a0) * ry };
		float fx[4] = { x[3], x[2], cx + cosf(a1) * rx * 3.0f, cx + cosf(a0) * rx * 3.0f };
		float fy[4] = { y[3], y[2], cy + sinf(a1) * ry * 3.0f, cy + sinf(a0) * ry * 3.0f };
		struct sys_rgba clear = sys_rgb(0, 0.0f), dark = sys_rgb(0, 0.55f);
		struct sys_rgba colour[4] = { clear, clear, dark, dark }, far[4] = { dark, dark, dark, dark };

		sys_quad(list, x, y, colour);
		sys_quad(list, fx, fy, far);
	}
}

/* ---------- the blade (guide.html) */

static struct path outer;   /* the band's outer edge, made once per picture */


/* (hdr) the header's right end: the body's edge, then the corner Q386.2 68 368 68 from (387.6, 44) */
static struct path header_corner;
static float header_right(float y)
{
	float edge = body_edge(y);

	if (y > 44.0f)
	{
		float corner = path_x_at(&header_corner, y);

		return corner < edge ? corner : edge;
	}
	return edge;
}

/* (ftr) the footer's left end: from (373, 428) the corner Q381 428 381.6 419 */
static struct path footer_corner;
static float footer_left(float y)
{
	return y < 428.0f ? path_x_at(&footer_corner, y) : 0.0f;
}

static void band(struct sys_list *list)
{
	struct path edge, piece;
	int i;

	/* the shadow the blade casts on the game: the band's edge moved 6 right, black 45%, blurred */
	edge = outer;
	path_shift(&edge, 3.0f);
	sys_stroke(list, edge.x, edge.y, edge.count, 0, 6.0f, 0.0f, 8.0f, sys_rgb(0x000000, 0.45f));

	/* the band (rim and tab) between the body's edge and the outer edge */
	for (i = 0; i + 1 < outer.count; i++)
	{
		float y0 = outer.y[i], y1 = outer.y[i + 1];
		float x[4] = { body_edge(y0), outer.x[i], outer.x[i + 1], body_edge(y1) }, y[4] = { y0, y0, y1, y1 };
		struct sys_rgba colour[4] = { sys_rgb(0xadadad, 1.0f), sys_rgb(0xadadad, 1.0f), sys_rgb(0xadadad, 1.0f),
			sys_rgb(0xadadad, 1.0f) };

		sys_quad(list, x, y, colour);
	}
	/* its shading, inside the band (the mockup's strokes clipped to it: each is the inner half of a stroke on the
	   edge, so here a stroke of half the width, moved in by half of that) */
	body_edge_path(&edge, 4.0f);
	sys_stroke(list, edge.x, edge.y, edge.count, 0, 4.0f, 0.0f, 2.8f, sys_rgb(0xd4d4d4, 0.35f));
	/* (sys_stroke's offset is to the right of the way the path goes: going down the screen, that is to the screen's
	   left, into the band) */
	sys_stroke(list, outer.x, outer.y, outer.count, 0, 6.0f, 3.0f, 2.8f, sys_rgb(0x6e6e6e, 0.35f));
	for (i = 0; i < 2; i++)
	{
		float top = i ? 398.0f : 0.0f, bottom = i ? 540.0f : 60.0f;

		body_edge_path(&edge, 11.0f);
		path_between(&edge, top, bottom, &piece);
		sys_stroke(list, piece.x, piece.y, piece.count, 0, 1.8f, 0.0f, 1.4f, sys_rgb(0x5a5a5a, 0.85f));
		body_edge_path(&edge, 14.0f);
		path_between(&edge, top, bottom, &piece);
		sys_stroke(list, piece.x, piece.y, piece.count, 0, 2.0f, 0.0f, 1.4f, sys_rgb(0xd0d0d0, 0.45f));
	}
	sys_stroke(list, outer.x, outer.y, outer.count, 0, 3.5f, 1.75f, 1.0f, sys_rgb(0x5e5e5e, 0.75f));
	sys_stroke(list, outer.x, outer.y, outer.count, 0, 2.1f, 1.05f, 1.0f, sys_rgb(0xbdbdbd, 1.0f));
	sys_stroke(list, outer.x, outer.y, outer.count, 0, 1.0f, 0.0f, 1.0f, sys_rgb(0x4e4e4e, 1.0f));
	/* the light line under the tab's top step */
	path_start(&piece, 413.3f, 64.6f);
	path_to(&piece, 420.3f, 64.6f);
	path_quad(&piece, 423.8f, 64.6f, 423.3f, 68.5f);
	sys_stroke(list, piece.x, piece.y, piece.count, 0, 1.0f, 0.0f, 1.0f, sys_rgb(0xececec, 0.8f));
}

static void body(struct sys_list *list)
{
	static const struct stop across[] = { { 0.0f, 0xb6b6b6, 1 }, { 0.15f, 0xb0b0b0, 1 }, { 0.55f, 0xaeaeae, 1 },
		{ 1.0f, 0xababab, 1 } };
	static const struct stop sheen[] = { { 0.0f, 0xffffff, 0.12f }, { 0.5f, 0xffffff, 0.0f }, { 1.0f, 0x000000, 0.04f } };
	static const struct stop header[] = { { 0.0f, 0x4d5446, 1 }, { 0.25f, 0x6f7568, 1 }, { 0.5f, 0x83867e, 1 },
		{ 0.85f, 0x7c7c7a, 1 }, { 1.0f, 0x6c6c6c, 1 } };
	static const struct stop footer[] = { { 0.0f, 0x454545, 1 }, { 0.08f, 0x535553, 1 }, { 0.4f, 0x727470, 1 },
		{ 0.7f, 0x90928d, 1 }, { 1.0f, 0x868982, 1 } };
	struct rows rows;
	struct path line, edge;

	memset(&rows, 0, sizeof(rows));
	rows.left = zero;
	rows.right = body_edge;
	rows.across = across;
	rows.across_count = 4;
	rows.across_width = 400.0f;
	fill_rows(list, &rows, 0.0f, 540.0f, 2 * CURVE_STEPS);
	rows.across = NULL;
	rows.down = sheen;
	rows.down_count = 3;
	rows.down_from = 0.0f;
	rows.down_to = 540.0f;
	fill_rows(list, &rows, 0.0f, 540.0f, 2 * CURVE_STEPS);

	/* the header band, its bottom right corner turning up into the edge */
	path_start(&header_corner, 387.6f, 44.0f);
	path_quad(&header_corner, 386.2f, 68.0f, 368.0f, 68.0f);
	rows.right = header_right;
	rows.down = header;
	rows.down_count = 5;
	rows.down_from = 0.0f;
	rows.down_to = 68.0f;
	fill_rows(list, &rows, 0.0f, 68.0f, 34);
	path_start(&line, 0.0f, 68.0f);
	path_to(&line, 368.0f, 68.0f);
	path_quad(&line, 386.2f, 68.0f, 387.6f, 44.0f);
	sys_stroke(list, line.x, line.y, line.count, 0, 1.5f, 0.0f, 1.0f, sys_rgb(0x4a4a4a, 1.0f));
	path_start(&line, 0.0f, 70.0f);
	path_to(&line, 368.0f, 70.0f);
	path_quad(&line, 388.2f, 70.0f, 389.6f, 44.0f);
	sys_stroke(list, line.x, line.y, line.count, 0, 1.3f, 0.0f, 1.0f, sys_rgb(0xe2e2e2, 0.85f));

	/* the footer band, its top right corner turning down into the edge */
	path_start(&footer_corner, 381.6f, 419.0f);
	path_quad(&footer_corner, 381.0f, 428.0f, 373.0f, 428.0f);
	rows.left = footer_left;
	rows.right = body_edge;
	rows.down = footer;
	rows.down_from = 419.0f;
	rows.down_to = 540.0f;
	fill_rows(list, &rows, 419.0f, 540.0f, 40);
	path_start(&line, 0.0f, 428.0f);
	path_to(&line, 373.0f, 428.0f);
	path_quad(&line, 381.0f, 428.0f, 381.6f, 419.0f);
	sys_stroke(list, line.x, line.y, line.count, 0, 1.5f, 0.0f, 1.0f, sys_rgb(0x3a3a3a, 1.0f));
	path_start(&line, 0.0f, 426.4f);
	path_to(&line, 373.0f, 426.4f);
	path_quad(&line, 379.4f, 426.4f, 380.0f, 419.0f);
	sys_stroke(list, line.x, line.y, line.count, 0, 1.2f, 0.0f, 1.0f, sys_rgb(0xe4e4e4, 0.8f));

	/* the soft shadow beside the groove, and the groove */
	body_edge_path(&edge, -4.0f);
	sys_stroke(list, edge.x, edge.y, edge.count, 0, 7.0f, 0.0f, 5.0f, sys_rgb(0x000000, 0.26f));
	body_edge_path(&edge, 0.0f);
	sys_stroke(list, edge.x, edge.y, edge.count, 0, 2.4f, 0.0f, 1.6f, sys_rgb(0x2c2c2c, 1.0f));
}

/* the player's ring on the tab: four grey quarters, the player's own lit green (as the console's ring of light:
   player 1 top left, 2 top right, 3 bottom left, 4 bottom right) */
static void ring(struct sys_list *list, float cx, float cy, int port)
{
	/* (the quarters in the screen's angles, y down: 180-270 is the top left) */
	static const float lit_from[4] = { 180.0f, 270.0f, 90.0f, 0.0f };
	struct path arc;
	int quarter, step;

	for (quarter = 0; quarter < 4; quarter++)
	{
		/* (stroke-dasharray 11 2.35 on a ring of 53.4: four dashes, the gaps at 0, 90, 180 and 270 degrees) */
		float from = (float)quarter * 90.0f + 7.9f, to = (float)(quarter + 1) * 90.0f;
		int lit = (port >= 0 && port < 4) && fabsf((float)quarter * 90.0f - lit_from[port]) < 1.0f;

		if (lit)
			from = (float)quarter * 90.0f;
		arc.count = 0;
		for (step = 0; step <= 8; step++)
		{
			float angle = (from + (to - from) * (float)step / 8.0f) * 3.14159265f / 180.0f;

			path_to(&arc, cx + cosf(angle) * 8.5f, cy + sinf(angle) * 8.5f);
		}
		sys_stroke(list, arc.x, arc.y, arc.count, 0, 4.0f, 0.0f, 1.0f, sys_rgb(lit ? 0x56d12a : 0x727272, 1.0f));
	}
	arc.count = 0;
	for (step = 0; step < 32; step++)
		path_to(&arc, cx + cosf(6.2831853f * (float)step / 32.0f) * 10.5f, cy + sinf(6.2831853f * (float)step / 32.0f) * 10.5f);
	sys_stroke(list, arc.x, arc.y, arc.count, 1, 0.8f, 0.0f, 1.0f, sys_rgb(0xe6e6e6, 0.6f));
}

/* what an item says, by what it is and never by its place: which rows a menu has depends on the controller and the program */
static const char *item_words(enum sys_item item, const struct sys_texts *texts)
{
	switch (item)
	{
	case SYS_ITEM_RESTART: return "Restart console";
	case SYS_ITEM_OFF: return "Turn off console";
	case SYS_ITEM_RESUME: return texts && texts->resume && *texts->resume ? texts->resume : "Resume";
	case SYS_ITEM_LAUNCHER: return "Back to launcher";
	case SYS_ITEM_CONTROLLER: return "Turn off controller";
	case SYS_ITEM_CANCEL: return "Cancel";
	}
	return "";
}

static void blade(struct sys_list *list, const struct sys_menu *menu, const struct sys_texts *texts)
{
	static const struct stop header_box[] = { { 0.0f, 0xc4c4c4, 1 }, { 0.5f, 0xd4d4d4, 1 }, { 1.0f, 0xbdbdbd, 1 } };
	static const struct stop wordmark_box[] = { { 0.0f, 0xf3f3f3, 1 }, { 0.5f, 0xe9e9e9, 1 }, { 1.0f, 0xdedede, 1 } };
	enum sys_item items[SYS_MENU_MOST];
	int count = sys_menu_items(menu, SYS_BLADE, items), index;
	enum sys_item selected = menu->screen == SYS_BLADE ? sys_menu_selected_item(menu) : (enum sys_item)-1;
	char player[16] = "Player 1";
	float row_top = 255.0f;

	band_outer_path(&outer);
	band(list);
	body(list);
	ring(list, 400.0f, 109.0f, menu->owner);
	player[7] = (char)('1' + (menu->owner >= 0 && menu->owner < 4 ? menu->owner : 0));
	sys_text_turned(list, player, 394.0f, 252.0f, 16.0f, sys_rgb(0x111111, 1.0f));
	if (texts && texts->clock)
		light_label(list, texts->clock, 359.0f - sys_text_width(texts->clock, 16.0f, 0.0f), 49.0f, 16.0f, 0xf4f4f4);

	/* the program's box: a picture's frame and two lines */
	panel(list, 75.0f, 81.0f, 283.0f, 61.0f, header_box, 3);
	sys_rounded(list, 83.0f, 88.0f, 46.0f, 46.0f, 4.0f, sys_rgb(0x7a7a7a, 1.0f), sys_rgb(0x7a7a7a, 1.0f));
	sys_rounded(list, 84.0f, 89.0f, 44.0f, 44.0f, 3.5f, sys_rgb(0xf0f0f0, 1.0f), sys_rgb(0xf0f0f0, 1.0f));
	sys_rounded(list, 85.0f, 90.0f, 42.0f, 42.0f, 3.0f, sys_rgb(0xbdbdbd, 1.0f), sys_rgb(0xbdbdbd, 1.0f));
	sys_rounded(list, 87.0f, 92.0f, 38.0f, 38.0f, 2.5f, sys_rgb(0x8e8e8e, 1.0f), sys_rgb(0x8e8e8e, 1.0f));
	sys_rounded(list, 88.0f, 93.0f, 36.0f, 36.0f, 2.0f, sys_rgb(0xc8c8c8, 1.0f), sys_rgb(0xa8a8a8, 1.0f));
	if (texts)
	{
		/* (to 8 units before the box's right edge, 358: a test build's name or a long level's ran over it and over the ring) */
		label_within(list, texts->title, 135.0f, 91.0f, 16.0f, 215.0f, TEXT_DARK);
		label_within(list, texts->subtitle, 135.0f, 115.0f, 16.0f, 215.0f, TEXT_DARK);
	}

	/* Power: Restart console and Turn off console as buttons */
	panel(list, 75.0f, 150.0f, 283.0f, 96.0f, panel_stops, 3);
	label(list, "Power", 88.0f, 154.0f, 16.0f, TEXT_DARK);
	button(list, 84.0f, 177.0f, 265.0f, 27.0f, item_words(SYS_ITEM_RESTART, texts), 94.0f, 183.0f, 16.0f, selected == SYS_ITEM_RESTART);
	button(list, 84.0f, 212.0f, 265.0f, 27.0f, item_words(SYS_ITEM_OFF, texts), 94.0f, 218.0f, 16.0f, selected == SYS_ITEM_OFF);

	/* the plain rows, each with a line under it; the selected one gets the button's look */
	for (index = 0; index < count; index++)
	{
		const char *text = item_words(items[index], texts);

		if (items[index] != SYS_ITEM_RESUME && items[index] != SYS_ITEM_LAUNCHER)
			continue;
		if (items[index] == selected)
			button(list, 79.0f, row_top - 1.0f, 275.0f, 27.0f, text, 87.0f, row_top + 5.0f, 16.0f, 1);
		else
			label(list, text, 87.0f, row_top + 5.0f, 16.0f, TEXT_DARK);
		separator(list, 79.0f, row_top + 30.0f, 275.0f);
		row_top += 36.0f;
	}

	/* the program's wordmark */
	panel(list, 75.0f, 335.0f, 283.0f, 80.0f, wordmark_box, 3);
	if (texts && texts->wordmark && *texts->wordmark)
	{
		float width = sys_text_width(texts->wordmark, 50.0f, 7.0f), left = 219.0f - width * 0.5f, base = 351.0f + 50.0f * BASELINE;
		float top = base - (float)sys_font()->capital * 50.0f / (float)sys_font()->em;

		sys_text_shaded(list, texts->wordmark, left, base, 50.0f, 7.0f, top, sys_rgb(0x9aa598, 1.0f), base,
			sys_rgb(0x4c5a49, 1.0f));
	}
	hints(list, 328.0f, 439.0f, 20.0f);
}

/* ---------- the power menu (power.html) */

static void power(struct sys_list *list, const struct sys_menu *menu)
{
	static const struct stop header[] = { { 0.0f, 0x4d5446, 1 }, { 0.25f, 0x6f7568, 1 }, { 0.5f, 0x83867e, 1 },
		{ 0.85f, 0x7c7c7a, 1 }, { 1.0f, 0x6c6c6c, 1 } };
	static const struct stop footer[] = { { 0.0f, 0x454545, 1 }, { 0.08f, 0x535553, 1 }, { 0.4f, 0x727470, 1 },
		{ 0.7f, 0x90928d, 1 }, { 1.0f, 0x868982, 1 } };
	enum sys_item items[SYS_MENU_MOST];
	int count = sys_menu_items(menu, SYS_POWER, items), index, i;
	float dx = (list->width - 960.0f) * 0.5f, left = 290.0f + dx, top = 118.0f, width = 380.0f, height = 326.0f;
	struct path rim;

	/* the shadow under it: blurred, so in layers, each larger and fainter */
	for (i = 0; i < 6; i++)
		sys_rounded(list, left + 4.0f - (float)i * 3.0f, top + 10.0f - (float)i * 3.0f, width + (float)i * 6.0f,
			height + (float)i * 6.0f, 12.0f + (float)i * 3.0f, sys_rgb(0x000000, 0.14f), sys_rgb(0x000000, 0.14f));
	/* the body, then the header and the footer (their outer corners rounded as the dialog's) */
	sys_rounded(list, left, top, width, height, 10.0f, sys_rgb(0xb3b3b3, 1.0f), sys_rgb(0xacacac, 1.0f));
	sys_rect(list, left + 10.0f, top, width - 20.0f, height, sys_rgb(0xffffff, 0.12f), sys_rgb(0xffffff, 0.0f));
	sys_rounded(list, left, top, width, 30.0f, 10.0f, gradient(header, 5, 0.0f), gradient(header, 5, 30.0f / 56.0f));
	for (i = 0; i < 4; i++)
		sys_rect(list, left, top + 10.0f + 46.0f * (float)i / 4.0f, width, 46.0f / 4.0f,
			gradient(header, 5, (10.0f + 46.0f * (float)i / 4.0f) / 56.0f), gradient(header, 5, (10.0f + 46.0f * (float)(i + 1) / 4.0f) / 56.0f));
	sys_rounded(list, left, top + 268.0f + 28.0f, width, 30.0f, 10.0f, gradient(footer, 5, 28.0f / 58.0f), gradient(footer, 5, 1.0f));
	for (i = 0; i < 4; i++)
		sys_rect(list, left, top + 268.0f + 48.0f * (float)i / 4.0f, width, 48.0f / 4.0f,
			gradient(footer, 5, 48.0f * (float)i / 4.0f / 58.0f), gradient(footer, 5, 48.0f * (float)(i + 1) / 4.0f / 58.0f));
	sys_rect(list, left, top + 55.25f, width, 1.5f, sys_rgb(0x4a4a4a, 1.0f), sys_rgb(0x4a4a4a, 1.0f));
	sys_rect(list, left, top + 57.35f, width, 1.3f, sys_rgb(0xe2e2e2, 0.85f), sys_rgb(0xe2e2e2, 0.85f));
	sys_rect(list, left, top + 267.25f, width, 1.5f, sys_rgb(0x3a3a3a, 1.0f), sys_rgb(0x3a3a3a, 1.0f));
	sys_rect(list, left, top + 265.8f, width, 1.2f, sys_rgb(0xe4e4e4, 0.8f), sys_rgb(0xe4e4e4, 0.8f));
	/* the rim: a dark outline and a light bevel just inside */
	rim.count = 0;
	for (i = 0; i < 4; i++)
	{
		float cx = i == 0 || i == 3 ? left + 10.0f : left + width - 10.0f, cy = i < 2 ? top + 10.0f : top + height - 10.0f;
		int step;

		for (step = 0; step <= 6; step++)
		{
			float angle = (180.0f + 90.0f * (float)i + 15.0f * (float)step) * 3.14159265f / 180.0f;

			path_to(&rim, cx + cosf(angle) * 10.0f, cy + sinf(angle) * 10.0f);
		}
	}
	sys_stroke(list, rim.x, rim.y, rim.count, 1, 1.5f, 0.0f, 1.0f, sys_rgb(0x3c3c3c, 1.0f));
	sys_stroke(list, rim.x, rim.y, rim.count, 1, 1.0f, 2.0f, 1.0f, sys_rgb(0xe0e0e0, 0.55f));

	light_label(list, "Power", 312.0f + dx, 137.0f, 20.0f, 0xf4f4f4);
	label(list, "What do you want to do?", 312.0f + dx, 190.0f, 16.0f, TEXT_DARK);
	panel(list, 302.0f + dx, 210.0f, 356.0f, 166.0f, panel_stops, 3);
	for (index = 0; index < count && index < 4; index++)
		button(list, 310.0f + dx, 218.0f + 40.0f * (float)index, 340.0f, 30.0f, item_words(items[index], NULL), 322.0f + dx,
			225.0f + 40.0f * (float)index, 16.0f, index == menu->selected);
	hints(list, 621.0f + dx, 395.0f, 22.0f);
}

int sys_look_draw(struct sys_list *list, const struct sys_menu *menu, const struct sys_texts *texts)
{
	int dimming;

	if (menu->screen == SYS_NONE)
		return 0;
	dim(list);
	dimming = list->count;
	if (menu->screen == SYS_BLADE)
		blade(list, menu, texts);
	else
		power(list, menu);
	return dimming;
}
