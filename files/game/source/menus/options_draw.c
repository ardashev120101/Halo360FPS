/*
OPTIONS_DRAW.C

Halo 360 FPS: the pause menu's pages drawn (options_draw.h). The places are
the approved pictures': rows, texts and panels in the game's units (640 by
480), what belongs to the controller's picture in pixels of a page of 1280 by
720 (options_art.h).
*/

#include "cseries.h"
#include "rasterizer/rasterizer.h"
#include "tag_files/tag_groups.h"
#include "text/draw_string.h"
#include "options_art.h"
#include "options_draw.h"
#include "options_pages.h"
#include "button_layouts.h"

/* ---------- constants */

/* the menus' colours */
#define COLOR_BLUE 0x2896ffUL
#define COLOR_CHOSEN 0xcdcdcdUL
#define COLOR_OBJECTIVE 0x0080ffUL
#define COLOR_OBJECTIVE_DONE 0x5f8fbeUL
#define COLOR_POINTER 0x58aaffUL
#define COLOR_POINTER_CHOSEN 0xe6eef8UL
#define COLOR_WHITE 0xffffffUL

enum { _font_large, _font_small };
enum { _side_left, _side_right, _side_middle };

/* a font's lines: from a line's top to its letters' feet, and to the next
line's top (the tags') */
static short const font_ascent[] = { 17, 14 };
static short const font_line[] = { 21, 17 };
/* the space the game leaves before a text's first letter */
static short const font_inset[] = { 4, 3 };

#define X(units) ((units) * 2.0f)
#define Y(units) ((units) * 1.5f)

enum
{
	ROW_X = 54,
	ROW_WIDTH = 512,
	ROW_HEIGHT = 28,
	/* the first row 16 under the title's line, 5 between two (the original
	has 3 and 2: too close to look at) */
	ROWS_TOP = 86,
	ROWS_PITCH = 33,
	/* with six rows */
	ROWS_PITCH_CLOSE = 31,
	/* a row that belongs to the one over it stands in from it: on a page, in
	half a screen's box, in a quarter's */
	ROW_IN = 24,
	ROW_IN_BOX = 16,
	ROW_IN_QUARTER = 8,
	/* the middle of a row's value */
	VALUE_MIDDLE = 444,
	HELP_X = 67,
	HELP_WIDTH = 330
};

/* ---------- globals */

/* how much of everything is seen while the screen comes or goes */
static real page_alpha;

/* ---------- colours, texts */

static pixel32 seen(unsigned long rgb, real alpha)
{
	return ((pixel32)(alpha * page_alpha * 255.0f + 0.5f) << 24) | rgb;
}

static void wide_draw(short font, wchar_t const *text, real x, real top, real width, short side, unsigned long rgb)
{
	static char const *const tags[] = { "ui\\large_ui", "ui\\small_ui" };
	long font_tag = tag_loaded('font', tags[font]);
	rectangle2d bounds;
	real_argb_color color;
	real left = side == _side_right ? x - width : side == _side_middle ? x - width * 0.5f : x;

	if (font_tag == NONE || !text[0])
		return;
	color.alpha = page_alpha;
	color.red = ((rgb >> 16) & 0xff) / 255.0f;
	color.green = ((rgb >> 8) & 0xff) / 255.0f;
	color.blue = (rgb & 0xff) / 255.0f;
	draw_string_set_draw_mode(font_tag, NONE, side == _side_left ? 0 : side == _side_right ? 1 : 2, 0, &color);
	/* (whole units in the box, the rest beside it; a line's own height) */
	bounds.x0 = (short)left;
	bounds.y0 = (short)top;
	bounds.x1 = (short)(bounds.x0 + (short)width);
	bounds.y1 = (short)(bounds.y0 + 2 * font_line[font]);
	rasterizer_draw_unicode_string_offset(&bounds, text, left - bounds.x0, top - bounds.y0);
}

static wchar_t const *widened(char const *text, short length)
{
	static wchar_t wide[128];
	short index;

	for (index = 0; text[index] && (length < 0 || index < length) && index < (short)NUMBEROF(wide) - 1; index++)
		wide[index] = (wchar_t)(unsigned char)text[index];
	wide[index] = 0;
	return wide;
}

/* a text whose first letter is at x (left), whose last ends there (right),
or whose middle is there */
static void text_draw(short font, char const *text, real x, real top, short side, unsigned long rgb)
{
	wide_draw(font, widened(text, -1), side == _side_left ? x - font_inset[font] : x, top, 400.0f, side, rgb);
}

static real text_width(short font, char const *text, short length)
{
	static char const *const tags[] = { "ui\\large_ui", "ui\\small_ui" };
	rectangle2d bounds, ink, cursor;
	real_argb_color color = { 1.0f, 1.0f, 1.0f, 1.0f };
	long font_tag = tag_loaded('font', tags[font]);

	if (font_tag == NONE)
		return 0.0f;
	draw_string_set_draw_mode(font_tag, NONE, 0, 0, &color);
	bounds.x0 = bounds.y0 = 0;
	bounds.x1 = bounds.y1 = 2048;
	draw_unicode_string_compute_bounds(&bounds, widened(text, length), &ink, &cursor);
	return (real)cursor.x0;
}

/* a text in lines no wider than width, their middle at middle; "\n" ends a
line where it stands */
static void help_draw(char const *text, real x, real middle, real width, unsigned long rgb)
{
	short starts[6], lengths[6], count = 0, at = 0;
	real top;

	while (text[at] && count < (short)NUMBEROF(starts))
	{
		short end = at, fits = at;

		/* (word by word while the line still holds it) */
		for (;;)
		{
			while (text[end] == ' ') end++;
			while (text[end] && text[end] != ' ' && text[end] != '\n') end++;
			if (fits > at && text_width(_font_large, text + at, (short)(end - at)) > width)
				break;
			fits = end;
			if (!text[end] || text[end] == '\n')
				break;
		}
		starts[count] = at;
		lengths[count++] = (short)(fits - at);
		at = fits;
		while (text[at] == ' ' || text[at] == '\n') at++;
	}
	top = middle - count * font_line[_font_large] * 0.5f;
	for (at = 0; at < count; at++)
	{
		wide_draw(_font_large, widened(text + starts[at], lengths[at]), x, top + at * font_line[_font_large], 500.0f, _side_left, rgb);
	}
}

/* ---------- bars, panels, keys (units) */

/* a piece with two ends and a middle to stretch */
static void bar_draw(short piece, real x, real y, real width, real alpha)
{
	enum { END = 24 };
	struct options_piece const *part = &options_pieces[piece];
	pixel32 color = seen(COLOR_WHITE, alpha);
	real x0 = X(x), x1 = X(x + width), y0 = Y(y), y1 = Y(y) + part->height, w = part->width, h = part->height;

	options_art_part(piece, 0.0f, 0.0f, END, h, x0, y0, x0 + END, y1, color, color);
	options_art_part(piece, END, 0.0f, w - END, h, x0 + END, y0, x1 - END, y1, color, color);
	options_art_part(piece, w - END, 0.0f, w, h, x1 - END, y0, x1, y1, color, color);
}

static pixel32 between(pixel32 a, pixel32 b, real part)
{
	pixel32 result = 0;
	short shift;

	for (shift = 0; shift < 32; shift += 8)
	{
		real from = (real)((a >> shift) & 0xff), to = (real)((b >> shift) & 0xff);

		result |= (pixel32)(from + (to - from) * part + 0.5f) << shift;
	}
	return result;
}

/* the part of a round-cornered box that is from top to bottom under its upper
edge, one colour at its top and another at its bottom */
static void inside_draw(short piece, real x, real y, real width, real height, real top, real bottom, pixel32 above, pixel32 below)
{
	enum { END_X = 24, END_Y = 18 };
	struct options_piece const *part = &options_pieces[piece];
	real w = part->width, h = part->height, high = Y(height), from = Y(top), to = Y(bottom);
	real x0 = X(x), x1 = X(x + width), y0 = Y(y);
	short zone;

	for (zone = 0; zone < 3; zone++)
	{
		/* the box's upper corners, its sides, its lower corners */
		real zone_from = zone == 0 ? 0.0f : zone == 1 ? (real)END_Y : high - END_Y;
		real zone_to = zone == 0 ? (real)END_Y : zone == 1 ? high - END_Y : high;
		real a = MAX(from, zone_from), b = MIN(to, zone_to), v0, v1;
		pixel32 upper, lower;

		if (b <= a)
			continue;
		v0 = zone == 1 ? h * 0.5f : zone == 0 ? a : h - (high - a);
		v1 = zone == 1 ? h * 0.5f : zone == 0 ? b : h - (high - b);
		upper = between(above, below, (a - from) / (to - from));
		lower = between(above, below, (b - from) / (to - from));
		options_art_part(piece, 0.0f, v0, END_X, v1, x0, y0 + a, x0 + END_X, y0 + b, upper, lower);
		options_art_part(piece, w * 0.5f, v0, w * 0.5f, v1, x0 + END_X, y0 + a, x1 - END_X, y0 + b, upper, lower);
		options_art_part(piece, w - END_X, v0, w, v1, x1 - END_X, y0 + a, x1, y0 + b, upper, lower);
	}
}

static void line_across(real x, real y, real width, unsigned long rgb, real alpha)
{
	options_art_box(X(x), Y(y), X(x + width), Y(y + 1.0f), seen(rgb, alpha), seen(rgb, alpha));
}

/* the pause menu's box, with the black bands for a title and for the keys */
static void panel_draw(real x, real y, real width, real height, boolean header, boolean footer)
{
	enum { BAND = 28 };
	pixel32 rim = seen(COLOR_WHITE, 1.0f);

	inside_draw(_options_piece_panel_inside, x, y, width, height, header ? BAND + 1.0f : 0.0f, height - (footer ? BAND + 1.0f : 0.0f),
		seen(0x0a2649UL, 0.753f), seen(0x050d1cUL, 0.753f));
	if (header)
	{
		inside_draw(_options_piece_panel_inside, x, y, width, height, 0.0f, BAND, seen(0, 0.97f), seen(0, 0.97f));
		line_across(x + 1.0f, y + BAND, width - 2.0f, COLOR_BLUE, 0.75f);
	}
	if (footer)
	{
		line_across(x + 1.0f, y + height - BAND - 1.0f, width - 2.0f, COLOR_BLUE, 0.75f);
		inside_draw(_options_piece_panel_inside, x, y, width, height, height - BAND, height, seen(0, 0.75f), seen(0, 0.75f));
	}
	inside_draw(_options_piece_panel_rim, x, y, width, height, 0.0f, height, rim, rim);
}

/* what a button does: its picture and a word (units; small: the boxes') */
static void key_draw(short button, char const *word, real x, real y, boolean is_small)
{
	static short const pieces[] = { _options_piece_button_a, _options_piece_button_b, _options_piece_button_x, _options_piece_button_y };
	real scale_x = is_small ? 0.77f : 1.0f, scale_y = is_small ? 0.8f : 1.0f;

	options_art_draw(pieces[button], X(x), Y(y), scale_x, scale_y, seen(COLOR_WHITE, 1.0f));
	wide_draw(is_small ? _font_small : _font_large, widened(word, -1), x + (is_small ? 16.0f : 21.5f), y, 200.0f, _side_left, COLOR_BLUE);
}

/* the boxes' two keys, their middle at middle */
static void small_keys_draw(real middle, real y, char const *cancel, char const *accept, boolean accept_counts)
{
	real cancel_width = text_width(_font_small, cancel, -1), accept_width = text_width(_font_small, accept, -1);
	real x = middle - (16 + 3 + cancel_width + 9 + 17 + 3 + accept_width) * 0.5f;

	key_draw(_options_press_b, cancel, x, y, TRUE);
	/* (one that does nothing yet is not shown: its place stays) */
	if (accept_counts)
		key_draw(_options_press_a, accept, x + 19 + cancel_width + 9, y, TRUE);
}

/* the keys of a page in a box, side by side, the last word's end at right */
static void box_keys_draw(real right, real y, boolean defaults)
{
	static struct { short button; char const *word; } const keys[] =
		{ { _options_press_a, "=ACCEPT" }, { _options_press_b, "=CANCEL" }, { _options_press_y, "=DEFAULTS" } };
	short index;

	for (index = 0; index < (defaults ? 3 : 2); index++)
	{
		real x = right - text_width(_font_small, keys[index].word, -1) - 16.0f;

		key_draw(keys[index].button, keys[index].word, x, y, TRUE);
		right = x - 7.0f;
	}
}

/* ---------- a whole screen's page */

/* field: the page's own; in the main menu its screen has the original's */
static void page_draw(short title, boolean own_field)
{
	/* (gradient.svg's stops: how far down, colour, how much of it) */
	static struct { real y; unsigned long rgb; real alpha; } const field[] =
	{
		{ 71.0f, 0x072852UL, 0.634f }, { 80.5f, 0x072751UL, 0.693f }, { 140.5f, 0x062247UL, 0.69f },
		{ 309.5f, 0x030e1bUL, 0.69f }, { 409.0f, 0x02060cUL, 0.689f }
	};
	/* (a screen wider than the game's: its whole width) */
	real extra = (real)halo_screen_ui_offset_current(), left = X(-extra), right = X(640.0f + extra);
	short index;

	if (!own_field)
	{
		options_art_draw(title, 0.0f, 0.0f, 1.0f, 1.0f, seen(COLOR_WHITE, 1.0f));
		return;
	}
	options_art_box(left, 0.0f, right, Y(31.5f), seen(0, 0.4f), seen(0, 0.88f));
	options_art_box(left, Y(31.5f), right, Y(70.0f), seen(0, 0.88f), seen(0, 0.88f));
	for (index = 0; index < (short)NUMBEROF(field) - 1; index++)
	{
		options_art_box(left, Y(field[index].y), right, Y(field[index + 1].y),
			seen(field[index].rgb, field[index].alpha), seen(field[index + 1].rgb, field[index + 1].alpha));
	}
	line_across(-extra, 70.0f, 640.0f + 2 * extra, 0x36afffUL, 1.0f);
	line_across(-extra, 409.0f, 640.0f + 2 * extra, COLOR_BLUE, 1.0f);
	options_art_box(left, Y(410.0f), right, Y(444.0f), seen(0, 0.696f), seen(0, 0.696f));
	options_art_draw(title, 0.0f, 0.0f, 1.0f, 1.0f, seen(COLOR_WHITE, 1.0f));
}

static void layout_name_draw(short font, unsigned char layout, real middle, real top)
{
	wchar_t name[24];

	button_layout_name(layout, name, NUMBEROF(name));
	wide_draw(font, name, middle, top, 400.0f, _side_middle, COLOR_CHOSEN);
}

static void value_arrows_draw(real y, real spread)
{
	options_art_draw(_options_piece_arrow_left, X(VALUE_MIDDLE - spread - 6.0f), Y(y + 8.5f), 1.0f, 1.0f, seen(COLOR_WHITE, 1.0f));
	options_art_draw(_options_piece_arrow_right, X(VALUE_MIDDLE + spread), Y(y + 8.5f), 1.0f, 1.0f, seen(COLOR_WHITE, 1.0f));
}

/* the arrows stand where the row's widest value leaves them */
static real value_spread(struct options_state const *state, short row)
{
	switch (state->page)
	{
	case _options_page_controller: return 104.0f;
	case _options_page_video: return 46.0f;
	case _options_page_advanced: return row == _options_row_crouch ? 46.0f : 24.0f;
	default: return 24.0f;
	}
}

static void rows_draw(struct options_state const *state, real pitch)
{
	short row, count = options_row_count(state);

	for (row = 0; row < count; row++)
	{
		real y = ROWS_TOP + row * pitch, in = options_row_is_under(state, row) ? (real)ROW_IN : 0.0f;
		char const *value = options_row_value(state, row);

		bar_draw(row == state->row ? _options_piece_bar_chosen : _options_piece_bar, ROW_X + in, y, ROW_WIDTH - in, 1.0f);
		wide_draw(_font_large, widened(options_row_name(state, row), -1), ROW_X + in + 13.0f, y + 4.0f, 300.0f, _side_left, COLOR_BLUE);
		if (value[0])
			wide_draw(_font_large, widened(value, -1), VALUE_MIDDLE, y + 4.0f, 400.0f, _side_middle, COLOR_CHOSEN);
		else
			layout_name_draw(_font_large, state->values.buttons, VALUE_MIDDLE, y + 4.0f);
		if (options_row_has_others(state, row))
			value_arrows_draw(y, value_spread(state, row));
	}
}

/* (from the box's top to its first row, and from one row to the next: 33
pixels, a bar is 32 high) */
enum { BOX_ROWS_TOP = 35, BOX_ROWS_PITCH = 22 };

/* the rows of a page in a box, in the small letters; in a quarter of the
screen with their short names */
static void box_rows_draw(struct options_state const *state, real x, real y, real width, boolean quarter)
{
	short row, count = options_row_count(state);
	/* (a layout's name is the widest value: the values' middle, and the
	arrows' way from it) */
	boolean layouts = state->page == _options_page_controller;
	real middle = quarter ? x + width - (layouts ? 75.0f : 68.0f) : x + 394.0f, arrows = !layouts ? 30.0f : quarter ? 66.0f : 84.0f;

	for (row = 0; row < count; row++)
	{
		real at = y + row * BOX_ROWS_PITCH, in = !options_row_is_under(state, row) ? 0.0f : quarter ? (real)ROW_IN_QUARTER : (real)ROW_IN_BOX;
		char const *value = options_row_value(state, row), *name = quarter ? options_row_short_name(state, row) : options_row_name(state, row);

		bar_draw(row == state->row ? _options_piece_bar_small_chosen : _options_piece_bar_small, x + in, at, width - in, 1.0f);
		wide_draw(_font_small, widened(name, -1), x + in + 13.0f, at + 0.8f, 300.0f, _side_left, COLOR_BLUE);
		if (value[0])
			text_draw(_font_small, value, middle, at + 0.8f, _side_middle, COLOR_CHOSEN);
		else
			layout_name_draw(_font_small, state->values.buttons, middle, at + 0.8f);
		if (!options_row_has_others(state, row))
			continue;
		options_art_draw(_options_piece_arrow_left, X(middle - arrows - 6.0f), Y(at + 5.8f), 0.9f, 0.9f, seen(COLOR_WHITE, 1.0f));
		options_art_draw(_options_piece_arrow_right, X(middle + arrows), Y(at + 5.8f), 0.9f, 0.9f, seen(COLOR_WHITE, 1.0f));
	}
}

/* ---------- the controller (pixels) */

/* its controls' places in its own drawing, whose middle is 870, 660; the
large picture is 0.27 of it, the small one 0.145 (of the shoulder buttons: where a way ends) */
struct control_place { short button; real x, y; };
static struct control_place const control_places[] =
{
	{ _layout_button_left_trigger, 365, 112 }, { _layout_button_left_bumper, 304, 184 }, { _layout_button_left_stick, 407, 406 },
	{ _layout_button_dpad_left, 622, 680 }, { _layout_button_back, 702, 414 }, { _layout_button_start, 1038, 414 },
	{ _layout_button_right_stick, 1083, 680 }, { _layout_button_x, 1202, 401 }, { _layout_button_y, 1326, 281 },
	{ _layout_button_b, 1450, 401 }, { _layout_button_a, 1326, 523 }, { _layout_button_right_bumper, 1436, 184 },
	{ _layout_button_right_trigger, 1375, 112 }
};
#define LARGE_SCALE 0.27f
#define SMALL_SCALE 0.145f
#define BOX_SCALE 0.115f
/* CONTROLLER SETUP's picture with its names is drawn so much smaller than the
approved one, to be no wider than the rows over it by more than a little */
#define DIAGRAM_SIZE 0.9f

struct controller
{
	/* its middle, pixels down to a unit of its drawing, and the picture it is */
	real x, y, scale;
	boolean is_small;
};

static real_point2d control_point(struct controller const *controller, short button)
{
	real_point2d point = { 0.0f, 0.0f };
	short index;

	for (index = 0; index < (short)NUMBEROF(control_places); index++)
	{
		if (control_places[index].button == button)
		{
			point.x = controller->x + (control_places[index].x - 870.0f) * controller->scale * THING_WIDE;
			point.y = controller->y + (control_places[index].y - 660.0f) * controller->scale;
		}
	}
	return point;
}

static real controller_size(struct controller const *controller)
{
	return controller->scale / (controller->is_small ? SMALL_SCALE : LARGE_SCALE);
}

/* faint: its buttons, while the sticks are what is shown */
static void controller_draw(struct controller const *controller, boolean faint)
{
	real size = controller_size(controller);
	pixel32 color = seen(COLOR_WHITE, 1.0f);

	options_art_thing(controller->is_small ? _options_piece_pad_small_whole : _options_piece_pad_whole, controller->x, controller->y, size, color);
	if (faint)
	{
		options_art_thing(controller->is_small ? _options_piece_pad_small_faint_face : _options_piece_pad_faint_face, controller->x, controller->y, size, color);
		options_art_thing(controller->is_small ? _options_piece_pad_small_faint_middle : _options_piece_pad_faint_middle, controller->x, controller->y, size, color);
	}
}

/* a ring of light round a control (the right side's turned round) */
static void light_draw(struct controller const *controller, short button)
{
	static short const pieces[][2] =
	{
		{ _options_piece_ring_face, _options_piece_ring_face_small }, { _options_piece_ring_stick, _options_piece_ring_stick_small },
		{ _options_piece_ring_bumper, _options_piece_ring_bumper_small }, { _options_piece_ring_trigger, _options_piece_ring_trigger_small }
	};
	real_point2d at = control_point(controller, button);
	real size = controller_size(controller);
	short kind = button <= _layout_button_y ? 0 : button >= _layout_button_left_stick ? 1 :
		button == _layout_button_left_bumper || button == _layout_button_right_bumper ? 2 : 3;
	boolean right = button == _layout_button_right_bumper || button == _layout_button_right_trigger;

	if (button == _layout_button_dpad_left || button == _layout_button_start || button == _layout_button_back)
		return;
	options_art_thing(pieces[kind][controller->is_small], at.x, at.y, right ? -size : size, seen(COLOR_WHITE, 1.0f));
}

/* a name beside the controller: its middle at y, its left or right end or its
middle at x */
static void label_draw(char const *name, real x, real y, short side, unsigned long rgb)
{
	/* (a line set to the right ends so far before the end of its box) */
	text_draw(_font_small, name, x * 0.5f + (side == _side_right ? 3.0f : 0.0f), y / 1.5f + 5.0f - font_ascent[_font_small], side, rgb);
}

/* the same, each word on a line of its own, the first line's middle at y */
static void label_words_draw(char const *name, real x, real y, short side, unsigned long rgb)
{
	enum { LINE = 23 };
	char word[24];
	short length;

	for (; *name; y += LINE)
	{
		for (length = 0; *name && *name != ' '; name++)
			if (length < (short)NUMBEROF(word) - 1)
				word[length++] = *name;
		word[length] = 0;
		label_draw(word, x, y, side, rgb);
		while (*name == ' ') name++;
	}
}

/* the way from a name to its control: along the points, a tip whose point is
the last (size: the tip's, 1 on a whole screen) */
static void pointer_draw(real_point2d const *points, short count, unsigned long rgb, real size)
{
	/* (the tip's length; the line ends inside it. Its picture begins at its
	broad end and is twice as large) */
	enum { TIP = 11, TIP_COVERED = 4 };
	real_point2d end = points[count - 1];
	real dx = (end.x - points[count - 2].x) / THING_WIDE, dy = end.y - points[count - 2].y, length = (real)sqrt(dx * dx + dy * dy);
	short index;

	dx /= length;
	dy /= length;
	for (index = 0; index < count - 1; index++)
	{
		real x1 = points[index + 1].x, y1 = points[index + 1].y;

		if (index == count - 2)
		{
			x1 -= (TIP - TIP_COVERED) * size * dx * THING_WIDE;
			y1 -= (TIP - TIP_COVERED) * size * dy;
		}
		options_art_line(points[index].x, points[index].y, x1, y1, seen(rgb, 1.0f), page_alpha);
	}
	options_art_draw_along(_options_piece_tip, end.x - TIP * size * dx * THING_WIDE, end.y - TIP * size * dy, dx, dy, 0.5f * size, seen(rgb, 1.0f));
}

/* the original's button picture: each control's name, with a way to it. What
is not where the standard layout has it is lit, its name in the light grey */
struct control_way
{
	/* from the controller's middle: a name's end, the bend of its way (none:
	0); and how far from the control's middle the way ends */
	short button, side;
	real x, y, bend, end_x, end_y;
};

/* size: of the whole picture, 1 as it was approved */
static void control_ways_draw(struct controller const *controller, unsigned char layout, struct control_way const *ways, short way_count, real size, real tip)
{
	real_point2d way[3], at;
	real across = size * THING_WIDE;
	short index;

	controller_draw(controller, FALSE);
	for (index = 0; index < way_count; index++)
		if (button_layout_action_differs(layout, ways[index].button) && button_layout_action_name(layout, ways[index].button)[0])
			light_draw(controller, ways[index].button);
	for (index = 0; index < way_count; index++)
	{
		char const *name = button_layout_action_name(layout, ways[index].button);
		boolean differs = button_layout_action_differs(layout, ways[index].button) != 0;
		real x = controller->x + ways[index].x * across, y = controller->y + ways[index].y * size;
		short count = 0;

		if (!name[0])
			continue;
		at = control_point(controller, ways[index].button);
		way[count].x = x + (ways[index].side == _side_right ? 8.0f : -8.0f);
		way[count++].y = ways[index].bend ? y : at.y;
		if (ways[index].bend)
		{
			way[count].x = controller->x + ways[index].bend * across;
			way[count++].y = y;
		}
		way[count].x = at.x + ways[index].end_x * across;
		way[count++].y = at.y + ways[index].end_y * size;
		pointer_draw(way, count, differs ? COLOR_POINTER_CHOSEN : COLOR_POINTER, tip);
		label_draw(name, x, way[0].y, ways[index].side, differs ? COLOR_CHOSEN : COLOR_BLUE);
	}
}

static void buttons_diagram_draw(unsigned char layout)
{
	static struct control_way const ways[] =
	{
		{ _layout_button_left_trigger, _side_right, -288, 0, 0, -3, 0 }, { _layout_button_left_bumper, _side_right, -288, -116, -179, -4, 2 },
		{ _layout_button_left_stick, _side_right, -288, 0, 0, -32, 0 }, { _layout_button_dpad_left, _side_right, -288, 0, 0, -37, 0 },
		{ _layout_button_right_trigger, _side_left, 288, 0, 0, 3, 0 }, { _layout_button_right_bumper, _side_left, 288, -116, 179, 4, 2 },
		{ _layout_button_y, _side_left, 288, -84, 183, 17, 4 }, { _layout_button_b, _side_left, 288, -51, 196, 17, 7 },
		{ _layout_button_a, _side_left, 288, -18, 162, 16, 9 }, { _layout_button_x, _side_left, 288, 15, 118, 5, 17 },
		{ _layout_button_right_stick, _side_left, 288, 48, 100, 22, 22 }
	};
	struct controller controller = { 640.0f, 413.0f, LARGE_SCALE * DIAGRAM_SIZE, FALSE };
	real across = DIAGRAM_SIZE * THING_WIDE;
	real_point2d way[3], at;
	short index;

	control_ways_draw(&controller, layout, ways, NUMBEROF(ways), DIAGRAM_SIZE, 1.0f);
	/* (up between the pad and the right stick; their names between the grips) */
	for (index = 0; index < 2; index++)
	{
		short button = index ? _layout_button_start : _layout_button_back;

		at = control_point(&controller, button);
		way[0].x = way[1].x = controller.x + (index ? 7.0f : -8.0f) * across;
		way[0].y = controller.y + 103.0f * DIAGRAM_SIZE;
		way[1].y = controller.y - 27.0f * DIAGRAM_SIZE;
		way[2].x = at.x + (index ? -8.0f : 8.0f) * across;
		way[2].y = at.y + 10.0f * DIAGRAM_SIZE;
		pointer_draw(way, 3, COLOR_POINTER, 1.0f);
		label_words_draw(button_layout_action_name(layout, button), controller.x + (index ? 12.0f : -13.0f) * across, controller.y + 118.0f * DIAGRAM_SIZE, index ? _side_left : _side_right, COLOR_BLUE);
	}
}

/* what a stick does in a layout: up and down looks or walks, to the sides
turns or strafes; the names, those that are not the standard's in light grey */
struct stick_use
{
	boolean looks, turns;
	char const *up, *sideways, *down;
	unsigned long rgb_up, rgb_sideways;
};

static struct stick_use stick_use_get(unsigned char sticks, short stick)
{
	enum { _looks = 1, _turns = 2 };
	static byte const does[OPTIONS_STICKS][2] =
	{
		{ 0, _looks | _turns }, { _looks | _turns, 0 }, { _turns, _looks }, { _looks, _turns }
	};
	byte what = does[sticks][stick], other = what ^ does[0][stick];
	struct stick_use use;

	use.looks = (what & _looks) != 0;
	use.turns = (what & _turns) != 0;
	use.up = use.looks ? "Look Up" : "Move Forward";
	use.down = use.looks ? "Look Down" : "Move Backward";
	use.sideways = use.turns ? "Rotate" : "Strafe";
	use.rgb_up = other & _looks ? COLOR_CHOSEN : COLOR_BLUE;
	use.rgb_sideways = other & _turns ? COLOR_CHOSEN : COLOR_BLUE;
	return use;
}

/* the original's broad arrows round a stick; those that turn point outwards, a
little lower than its middle: clear of what is above */
static void stick_arrows_draw(struct stick_use const *use, real_point2d at, real scale)
{
	enum { TURN_LOWER = 21 };
	pixel32 color = seen(COLOR_WHITE, 1.0f);

	if (use->looks)
		options_art_thing(_options_piece_arrow_look, at.x, at.y, scale, color);
	else
	{
		options_art_draw_along(_options_piece_arrow_move, at.x, at.y, 1.0f, 0.0f, scale, color);
		options_art_draw_along(_options_piece_arrow_move, at.x, at.y, -1.0f, 0.0f, scale, color);
	}
	if (use->turns)
	{
		options_art_thing(_options_piece_arrow_turn, at.x, at.y + TURN_LOWER * scale, scale, color);
		options_art_thing(_options_piece_arrow_turn, at.x, at.y + TURN_LOWER * scale, -scale, color);
	}
	else
	{
		options_art_draw_along(_options_piece_arrow_move, at.x, at.y, 0.0f, 1.0f, scale, color);
		options_art_draw_along(_options_piece_arrow_move, at.x, at.y, 0.0f, -1.0f, scale, color);
	}
}

/* the original's stick picture: broad arrows, each with its name beside it */
static void sticks_diagram_draw(unsigned char sticks)
{
	struct controller controller = { 640.0f, 413.0f, LARGE_SCALE * DIAGRAM_SIZE, FALSE };
	real across = DIAGRAM_SIZE * THING_WIDE;
	short stick;

	controller_draw(&controller, TRUE);
	for (stick = 0; stick < 2; stick++)
	{
		real_point2d at = control_point(&controller, stick ? _layout_button_right_stick : _layout_button_left_stick);
		struct stick_use use = stick_use_get(sticks, stick);

		stick_arrows_draw(&use, at, DIAGRAM_SIZE);
		if (stick == 0)
		{
			label_draw(use.up, controller.x - 203.0f * across, at.y - 58.0f * DIAGRAM_SIZE, _side_right, use.rgb_up);
			label_draw(use.sideways, controller.x - 228.0f * across, at.y - 11.0f, _side_right, use.rgb_sideways);
			label_draw("Left/Right", controller.x - 228.0f * across, at.y + 12.0f, _side_right, use.rgb_sideways);
			label_draw(use.down, controller.x - 228.0f * across, at.y + 59.0f * DIAGRAM_SIZE, _side_right, use.rgb_up);
		}
		else
		{
			if (use.looks)
			{
				label_draw(use.up, at.x - 7.0f * across, at.y - 96.0f * DIAGRAM_SIZE - 15.0f, _side_middle, use.rgb_up);
				label_words_draw(use.down, at.x, at.y + 96.0f * DIAGRAM_SIZE + 11.0f, _side_middle, use.rgb_up);
			}
			else
			{
				/* (these are too long to stand between the buttons) */
				label_draw(use.up, controller.x + 232.0f * across, at.y - 58.0f * DIAGRAM_SIZE, _side_left, use.rgb_up);
				label_draw(use.down, controller.x + 232.0f * across, at.y + 59.0f * DIAGRAM_SIZE, _side_left, use.rgb_up);
			}
			label_draw(use.sideways, controller.x + 232.0f * across, at.y - 11.0f, _side_left, use.rgb_sideways);
			label_draw("Left/Right", controller.x + 232.0f * across, at.y + 12.0f, _side_left, use.rgb_sideways);
		}
	}
}

/* beside ADVANCED CONTROLS' rows: the small controller, what the row is about
lit */
static void advanced_picture_draw(struct options_state const *state)
{
	/* (its right side under the rows' end) */
	struct controller controller = { 975.0f, 508.0f, SMALL_SCALE * 0.9f, TRUE };
	real size = controller_size(&controller);
	unsigned char buttons[NUMBER_OF_LAYOUT_ACTIONS];
	boolean look_is_right = state->values.sticks == 0 || state->values.sticks == 2;
	short look = look_is_right ? _layout_button_right_stick : _layout_button_left_stick, turn;
	real_point2d at;
	pixel32 color = seen(COLOR_WHITE, 1.0f);

	button_layout_buttons(state->values.buttons, buttons);
	controller_draw(&controller, state->row != _options_row_vibration && state->row != _options_row_crouch);
	switch (state->row)
	{
	case _options_row_vibration:
		break;
	case _options_row_crouch:
		light_draw(&controller, buttons[_layout_action_crouch]);
		break;
	case _options_row_sensitivity:
		light_draw(&controller, look);
		/* (in the legacy layouts one turns with the other stick) */
		turn = state->values.sticks < 2 ? look : look_is_right ? _layout_button_left_stick : _layout_button_right_stick;
		at = control_point(&controller, turn);
		options_art_thing(_options_piece_arrow_turn_small, at.x, at.y + 11.0f * size, size, color);
		options_art_thing(_options_piece_arrow_turn_small, at.x, at.y + 11.0f * size, -size, color);
		break;
	default:
		light_draw(&controller, look);
		at = control_point(&controller, look);
		options_art_thing(_options_piece_arrow_look, at.x, at.y, 0.5f * size, color);
		break;
	}
}

/* ---------- the pages */

/* the television with the game on it, its middle at x, y, so many times as
large as VIDEO SETUP has it: with the counter as it is shown while one plays;
and while that page's row for films and menus is the chosen one a cutscene,
with the counter as it is shown there; while its row for the edges is, a roof
of Blood Gulch enlarged, jagged or smoothed */
static void television_draw(struct options_state const *state, real x, real y, real scale)
{
	short row = state->page == _options_page_video ? options_row_at(state, state->row) : _options_row_counter;
	boolean film = row == _options_row_counter_everywhere;
	pixel32 white = seen(COLOR_WHITE, 1.0f);

	options_art_thing(_options_piece_tv_whole, x, y, scale, white);
	if (row == _options_row_smoothing)
	{
		options_art_thing(state->values.edges_smoothed ? _options_piece_tv_edge_smooth : _options_piece_tv_edge_jagged, x, y, scale, white);
		return;
	}
	if (film)
		options_art_thing(_options_piece_tv_film, x, y, scale, white);
	if (film && state->values.counter_everywhere)
		options_art_thing(_options_piece_tv_film_counter, x, y, scale, white);
	if (!film && state->values.counter_shown)
		options_art_thing(_options_piece_tv_counter, x, y, scale, white);
}

void options_draw_television(real alpha, boolean counter)
{
	page_alpha = alpha;
	options_art_thing(_options_piece_tv_whole, 865.0f, 276.0f, 281.0f / 376.0f, seen(COLOR_WHITE, 1.0f));
	if (counter)
		options_art_thing(_options_piece_tv_counter, 865.0f, 276.0f, 281.0f / 376.0f, seen(COLOR_WHITE, 1.0f));
}

short options_draw_letters_in(char const *text, real width)
{
	short length = (short)strlen(text);

	while (length > 0 && text_width(_font_large, text, length) > width)
		length--;
	return length;
}

void options_draw_internet_title(real alpha)
{
	page_alpha = alpha;
	options_art_draw(_options_piece_title_internet_games, 0.0f, 0.0f, 1.0f, 1.0f, seen(COLOR_WHITE, 1.0f));
}

void options_draw_bots_title(real alpha)
{
	page_alpha = alpha;
	options_art_draw(_options_piece_title_select_bots, 0.0f, 0.0f, 1.0f, 1.0f, seen(COLOR_WHITE, 1.0f));
}

/* (at the place that the map gives a row's picture; the words under the two
figures: their middle and their feet) */
void options_draw_fight_bots(real alpha)
{
	/* (its middle at the row's, as wide as the panel has room) */
	struct options_piece const *part = &options_pieces[_options_piece_fight_bots_whole];
	real const middle_x = 865.0f, middle_y = 288.0f, size = 0.76f;

	page_alpha = alpha;
	options_art_thing(_options_piece_fight_bots_whole, middle_x - (part->corner_x + part->width * 0.5f) * size * THING_WIDE,
		middle_y - (part->corner_y + part->height * 0.5f) * size, size, seen(COLOR_WHITE, 1.0f));
	text_draw(_font_small, "up to 15 bots", (middle_x + 196.0f * size * THING_WIDE) / 2.0f, (middle_y + 103.0f * size) / 1.5f, _side_middle, COLOR_BLUE);
}

void options_draw_bots_begin(void)
{
	options_art_stays(_options_picture_fight_bots);
	options_art_stays(_options_picture_title_select_bots);
}

static void options_page_draw(struct options_state const *state, struct options_scene const *scene)
{
	enum { PANEL_X = 275, PANEL_Y = 86, PANEL_WIDTH = 315, PANEL_HEIGHT = 308, PITCH = 37, TAB_X = 51, PICTURE_X = 865 };
	real tab = 100.0f + PITCH * state->row, x0 = X(TAB_X), x1 = X(277.5f);
	pixel32 white = seen(COLOR_WHITE, 1.0f), inside = seen(0x000d20UL, 1.0f), lightning = seen(0x4c78adUL, 0.17f);
	short row;

	page_draw(_options_piece_title_options, TRUE);
	inside_draw(_options_piece_panel_inside, PANEL_X, PANEL_Y, PANEL_WIDTH, PANEL_HEIGHT, 0.0f, PANEL_HEIGHT, inside, inside);
	inside_draw(_options_piece_panel_rim, PANEL_X, PANEL_Y, PANEL_WIDTH, PANEL_HEIGHT, 0.0f, PANEL_HEIGHT, white, white);
	options_art_part(_options_piece_veins, 1.0f, 1.0f, 306.0f, 224.0f, X(PANEL_X + 4), Y(PANEL_Y + 4), X(PANEL_X + PANEL_WIDTH - 4), Y(PANEL_Y + PANEL_HEIGHT - 4), lightning, lightning);
	/* the chosen name's tab, open into the panel */
	options_art_part(_options_piece_tab, 0.0f, 0.0f, 24.0f, 48.0f, x0, Y(tab), x0 + 24.0f, Y(tab) + 48.0f, white, white);
	options_art_part(_options_piece_tab, 30.0f, 0.0f, 70.0f, 48.0f, x0 + 24.0f, Y(tab), x1, Y(tab) + 48.0f, white, white);
	for (row = 0; row < options_row_count(state); row++)
		wide_draw(_font_large, widened(options_row_name(state, row), -1), 64.0f, 105.0f + PITCH * row, 300.0f, _side_left, row == state->row ? COLOR_CHOSEN : COLOR_BLUE);
	help_draw(options_help(state), 295.0f, 313.0f, 280.0f, COLOR_BLUE);
	switch (state->row)
	{
	case 0:
		options_art_thing(_options_piece_pad_panel_whole, PICTURE_X, 286.0f, 0.9f, white);
		break;
	case 1:
		/* (as wide as the panel has room) */
		options_art_thing(_options_piece_pad_edge_whole, PICTURE_X, 292.0f, 0.83f, white);
		break;
	case 2:
		options_art_thing(_options_piece_speaker_whole, PICTURE_X, 288.0f, 281.0f / 312.0f, white);
		break;
	default:
		television_draw(state, PICTURE_X, 288.0f, 281.0f / 376.0f);
		break;
	}
	if (state->row < 2 && scene->profile_name && scene->profile_name[0])
	{
		wide_draw(_font_large, widened("Current Profile:", -1), 295.0f, 351.0f, 200.0f, _side_left, COLOR_BLUE);
		wide_draw(_font_large, scene->profile_name, 432.0f, 351.0f, 200.0f, _side_left, COLOR_CHOSEN);
	}
	key_draw(_options_press_b, "=BACK", 371.0f, 414.0f, FALSE);
	key_draw(_options_press_a, "=SELECT", 471.0f, 414.0f, FALSE);
}

static void settings_keys_draw(boolean defaults)
{
	if (defaults)
		key_draw(_options_press_y, "=DEFAULTS", 200.0f, 414.0f, FALSE);
	key_draw(_options_press_b, "=CANCEL", 346.0f, 414.0f, FALSE);
	key_draw(_options_press_a, "=ACCEPT", 471.0f, 414.0f, FALSE);
}

/* a button's picture for the layout's page, its middle at x, y (pixels) */
static void button_icon_draw(short button, real x, real y)
{
	static struct { short button, piece; } const icons[] =
	{
		{ _layout_button_left_bumper, _options_piece_icon_lb }, { _layout_button_right_bumper, _options_piece_icon_rb },
		{ _layout_button_left_trigger, _options_piece_icon_lt }, { _layout_button_right_trigger, _options_piece_icon_rt },
		{ _layout_button_left_stick, _options_piece_icon_ls }, { _layout_button_right_stick, _options_piece_icon_rs }
	};
	static short const faces[] = { _options_piece_button_a, _options_piece_button_b, _options_piece_button_x, _options_piece_button_y };
	pixel32 white = seen(COLOR_WHITE, 1.0f);
	short index;

	/* (the footer's button, three quarters as wide and high: 1.5 and 1.13
	pixels of its own 32 by 32) */
	if (button <= _layout_button_y)
		options_art_draw(faces[button], x - 15.45f, y - 14.58f, 0.75f, 1.13f / 1.5f, white);
	for (index = 0; index < (short)NUMBEROF(icons); index++)
		if (icons[index].button == button)
			options_art_thing(icons[index].piece, x, y, 0.9f, white);
}

/* a layout of one's own: what each action is on, the chosen one's button lit
on the controller */
static void layout_page_draw(struct options_state const *state)
{
	enum { LEFT = 54, RIGHT = 314, WIDTH = 252, PITCH = 31, UNDER = 254 };
	struct controller controller = { 985.0f, 519.0f, 0.122f, TRUE };
	wchar_t name[OWN_BUTTON_LAYOUT_NAME_LENGTH];
	short row, letter;

	page_draw(_options_piece_title_edit_button_layout, FALSE);
	for (row = 0; row < OPTIONS_LAYOUT_ROWS; row++)
	{
		boolean under = row >= _options_row_rename;
		short column = under ? row - _options_row_rename : row / OPTIONS_LAYOUT_COLUMN;
		real x = column ? RIGHT : LEFT, y = under ? UNDER : ROWS_TOP + PITCH * (row % OPTIONS_LAYOUT_COLUMN);

		bar_draw(row == state->row ? _options_piece_bar_chosen : _options_piece_bar, x, y, WIDTH, 1.0f);
		wide_draw(_font_large, widened(options_row_name(state, row), -1), x + 13.0f, y + 4.0f, 240.0f, _side_left, COLOR_BLUE);
		if (under)
			continue;
		if (state->waiting && row == state->row)
			text_draw(_font_large, "?", x + 224.0f, y + 4.0f, _side_middle, COLOR_CHOSEN);
		else
			button_icon_draw(button_layout_own_button(&state->layout, options_layout_action(row)), X(x + 224.0f), Y(y + 14.0f));
	}
	options_art_box(X(66), Y(245.5f), X(554), Y(246.9f), seen(COLOR_BLUE, 0.8f), seen(COLOR_BLUE, 0.8f));
	help_draw(options_help(state), HELP_X, 328.0f, HELP_WIDTH, COLOR_CHOSEN);
	for (letter = 0; letter < (short)NUMBEROF(name); letter++)
		name[letter] = state->layout.name[letter];
	name[NUMBEROF(name) - 1] = 0;
	wide_draw(_font_large, widened("This layout:", -1), HELP_X, 360.0f, 200.0f, _side_left, COLOR_BLUE);
	wide_draw(_font_large, name, 176.0f, 360.0f, 200.0f, _side_left, COLOR_CHOSEN);
	controller_draw(&controller, FALSE);
	if (state->row < _options_row_rename)
		light_draw(&controller, button_layout_own_button(&state->layout, options_layout_action(state->row)));
	if (state->waiting)
	{
		options_art_draw(_options_piece_button_back, X(482.0f), Y(425.0f), 1.0f, 1.0f, seen(COLOR_WHITE, 1.0f));
		wide_draw(_font_large, widened("=CANCEL", -1), 494.0f, 414.0f, 200.0f, _side_left, COLOR_BLUE);
		return;
	}
	key_draw(_options_press_x, "=DELETE", 78.0f, 414.0f, FALSE);
	key_draw(_options_press_b, "=CANCEL", 346.0f, 414.0f, FALSE);
	key_draw(_options_press_a, "=SELECT", 471.0f, 414.0f, FALSE);
}

static void settings_page_draw(struct options_state const *state)
{
	pixel32 white = seen(COLOR_WHITE, 1.0f);
	boolean own_field = state->host <= _options_host_multiplayer;

	switch (state->page)
	{
	case _options_page_controller:
		page_draw(_options_piece_title_controller_setup, own_field);
		rows_draw(state, ROWS_PITCH);
		if (state->row == _options_row_sticks)
			sticks_diagram_draw(state->values.sticks);
		else
			buttons_diagram_draw(state->values.buttons);
		/* (the main menu's: a layout of one's own made, or the chosen one changed) */
		if (state->host == _options_host_profile_controller)
		{
			if (button_layouts_room())
				key_draw(_options_press_y, "=CREATE NEW", 78.0f, 414.0f, FALSE);
			if (button_layout_own(state->values.buttons))
				key_draw(_options_press_x, "=EDIT", 250.0f, 414.0f, FALSE);
		}
		break;
	case _options_page_layout:
		layout_page_draw(state);
		return;
	case _options_page_advanced:
		page_draw(_options_piece_title_advanced_controls, own_field);
		rows_draw(state, ROWS_PITCH_CLOSE);
		advanced_picture_draw(state);
		help_draw(options_help(state), HELP_X, 339.0f, HELP_WIDTH, COLOR_CHOSEN);
		break;
	case _options_page_sound:
		page_draw(_options_piece_title_sound_setup, own_field);
		rows_draw(state, ROWS_PITCH);
		options_art_thing(_options_piece_speaker_whole, 962.0f, 441.0f, 1.0f, white);
		help_draw(options_help(state), HELP_X, 294.0f, HELP_WIDTH, COLOR_CHOSEN);
		break;
	default:
		page_draw(_options_piece_title_video_setup, own_field);
		rows_draw(state, ROWS_PITCH);
		/* (as large as the words beside it leave it, its right side under the rows' end) */
		television_draw(state, 956.0f, 444.75f, 270.0f / 376.0f);
		help_draw(options_help(state), HELP_X, 296.8f, HELP_WIDTH, COLOR_CHOSEN);
		break;
	}
	settings_keys_draw(state->page != _options_page_controller);
}

/* whom to thank, and whose work it stands on: the words and their places were picked from drawings (2026-12-26).
One list for both of the console's programs: xsdk and Xenia are in the one that Aurora starts, libfat in the one that our launcher starts, and
XeLL Reloaded is the loader before that launcher */
static void credits_page_draw(void)
{
	enum { LEFT = 67, RIGHT = 567 };
	static struct { char const *text; short font, y; unsigned long rgb; } const lines[] =
	{
		{ "HALO 360 FPS", _font_large, 86, COLOR_CHOSEN },
		{ "Thank you, Microsoft and Bungie, for Halo.", _font_large, 108, COLOR_BLUE },
		{ "Built on the shoulders of Giants:", _font_large, 141, COLOR_BLUE },
		{ "OpenCE, libxenon, Free60 and xsdk", _font_large, 162, COLOR_CHOSEN },
		{ "With XeLL Reloaded, Xenia, orbita, libfat, lwIP, newlib, musl, zlib,", _font_small, 185, COLOR_BLUE },
		{ "Expat, stb, KCP, Monocypher, SMAA, bcdec and tomlc17", _font_small, 201, COLOR_BLUE },
		{ "Halo: Combat Evolved is by Bungie,", _font_small, 231, COLOR_BLUE },
		{ "(c) Microsoft Corporation. A free,", _font_small, 247, COLOR_BLUE },
		{ "fan-made version, not endorsed by", _font_small, 263, COLOR_BLUE },
		{ "or affiliated with Microsoft.", _font_small, 279, COLOR_BLUE }
	};
	static short const rules[] = { 134, 224 };
	short index;

	page_draw(_options_piece_title_credits, TRUE);
	for (index = 0; index < (short)NUMBEROF(lines); index++)
		wide_draw(lines[index].font, widened(lines[index].text, -1), LEFT - font_inset[lines[index].font], lines[index].y, 500.0f, _side_left, lines[index].rgb);
	for (index = 0; index < (short)NUMBEROF(rules); index++)
		line_across((real)LEFT, (real)rules[index], (real)(RIGHT - LEFT), COLOR_BLUE, 0.4f);
	key_draw(_options_press_b, "=BACK", 494.0f, 414.0f, FALSE);
}

/* the names one under another, the chosen one in its bar */
static void list_draw(struct options_state const *state, real x, real y, real width, real pitch)
{
	short row;

	bar_draw(_options_piece_list_chosen, x, y + pitch * state->row, width, 1.0f);
	for (row = 0; row < options_row_count(state); row++)
		text_draw(_font_large, options_row_name(state, row), x + width * 0.5f, y + pitch * row + 3.0f, _side_middle, row == state->row ? COLOR_CHOSEN : COLOR_BLUE);
}

/* a line of an objective's text: where it begins without the mark and the
spaces before it; where it ends ("|n" or the end) */
static wchar_t const *objective_line(wchar_t const *text, wchar_t const **end)
{
	wchar_t const *at;

	/* (the maps' own marks: ">> ", or a single one like it) */
	while (*text == '>' || *text == 0xbb || *text == ' ') text++;
	for (at = text; *at && !(at[0] == '|' && at[1] == 'n'); at++) {}
	*end = at;
	return text;
}

/* the objectives, those done with a tick, the last the one to do now; as many
of the latest as there is room for */
static void objectives_draw(struct options_scene const *scene, real x, real y)
{
	/* (the mark's width, a line's height in a text and between two) */
	enum { INDENT = 16, LINE = 15, NEXT = 21, ROOM = 104 };
	short first = scene->objective_count, index;
	real room = ROOM;

	while (first > 0)
	{
		wchar_t const *text = scene->objectives[first - 1], *end;
		real high = NEXT;

		for (objective_line(text, &end); *end; objective_line(end + 2, &end)) high += LINE;
		if (high > room && first < scene->objective_count)
			break;
		room -= high;
		first--;
	}
	for (index = first; index < scene->objective_count; index++)
	{
		boolean done = index < scene->objective_count - 1;
		unsigned long rgb = done ? COLOR_OBJECTIVE_DONE : COLOR_OBJECTIVE;
		wchar_t const *text = scene->objectives[index];

		if (done)
			options_art_draw(_options_piece_tick, X(x + 3.0f), Y(y + 9.0f), 1.0f, 1.0f, seen(COLOR_WHITE, 1.0f));
		else
			wide_draw(_font_small, widened(">>", -1), x, y, 40.0f, _side_left, rgb);
		for (;;)
		{
			wchar_t line[96];
			wchar_t const *end;
			short length = 0;

			for (text = objective_line(text, &end); text < end && length < (short)NUMBEROF(line) - 1; text++)
				line[length++] = *text;
			line[length] = 0;
			wide_draw(_font_small, line, x + INDENT, y, 256.0f, _side_left, rgb);
			if (!*end)
				break;
			text = end + 2;
			y += LINE;
		}
		y += NEXT;
	}
}

static void campaign_pause_draw(struct options_state const *state, struct options_scene const *scene, real middle)
{
	enum { PITCH = 29, HEIGHT = 13 + 5 * PITCH - 2 + 13 + 29, LEFT = 64, RIGHT = 287 };
	real y = middle - HEIGHT * 0.5f;

	panel_draw(LEFT, y, 218.0f, HEIGHT, FALSE, TRUE);
	panel_draw(RIGHT, y, 285.0f, HEIGHT, TRUE, FALSE);
	list_draw(state, LEFT + 8.0f, y + 13.0f, 202.0f, PITCH);
	wide_draw(_font_large, widened("MISSION OBJECTIVES:", -1), RIGHT + 15.0f, y + 4.0f, 260.0f, _side_left, COLOR_BLUE);
	objectives_draw(scene, RIGHT + 15.0f, y + 39.0f);
	if (scene->level_line && scene->level_line[0])
	{
		line_across(RIGHT + 17.0f, y + HEIGHT - 53.0f, 251.0f, COLOR_BLUE, 0.45f);
		wide_draw(_font_small, scene->level_line, RIGHT + 15.0f, y + HEIGHT - 47.0f, 270.0f, _side_left, COLOR_CHOSEN);
		if (scene->checkpoint_line)
			wide_draw(_font_small, scene->checkpoint_line, RIGHT + 15.0f, y + HEIGHT - 47.0f + font_line[_font_small], 270.0f, _side_left, COLOR_CHOSEN);
	}
	small_keys_draw(LEFT + 109.0f, y + HEIGHT - 25.0f, "=CANCEL", "=SELECT", TRUE);
}

/* a warning, its middle at middle_x, middle_y: so many lines of words, and one
small one under them */
static void warning_draw(struct options_state const *state, short lines, wchar_t const *small_line, boolean ok_counts, real middle_x, real middle_y)
{
	enum { WIDTH = 256, LINE = 21 };
	real words = (real)(lines * LINE), height = words + 109.0f, x = middle_x - WIDTH * 0.5f, y = middle_y - height * 0.5f;

	panel_draw(x, y, WIDTH, height, TRUE, TRUE);
	text_draw(_font_large, options_row_name(state, 0), middle_x, y + 4.0f, _side_middle, COLOR_BLUE);
	help_draw(options_help(state), x + 15.0f, y + 37.0f + words * 0.5f, 240.0f, COLOR_BLUE);
	if (small_line)
		wide_draw(_font_small, small_line, x + 16.0f, y + 49.0f + words, 240.0f, _side_left, COLOR_CHOSEN);
	small_keys_draw(middle_x, y + height - 25.0f, "=CANCEL", "=OK", ok_counts);
}

/* the warning before a revert, with what it would cost */
static void revert_draw(struct options_state const *state, struct options_scene const *scene, real middle)
{
	warning_draw(state, 3, scene->checkpoint_line, TRUE, 320.0f, middle);
}

/* the multiplayer pause menu's one box, its middle at middle_x, middle_y */
static void multiplayer_pause_draw(struct options_state const *state, real middle_x, real middle_y)
{
	enum { WIDTH = 226, HEIGHT = 194, PITCH = 35 };
	real x = middle_x - WIDTH * 0.5f, y = middle_y - HEIGHT * 0.5f;

	panel_draw(x, y, WIDTH, HEIGHT, FALSE, TRUE);
	list_draw(state, x + 12.0f, y + 32.0f, 202.0f, PITCH);
	small_keys_draw(middle_x, y + HEIGHT - 25.0f, "=CANCEL", "=SELECT", TRUE);
}

/* ---------- in a player's part of a split screen: the pages in boxes */

static void box_draw(char const *title, short player, real x, real y, real width, real height)
{
	static char const *const players[] = { "PLAYER 1", "PLAYER 2", "PLAYER 3", "PLAYER 4" };

	panel_draw(x, y, width, height, TRUE, TRUE);
	wide_draw(_font_large, widened(title, -1), x + 11.0f, y + 4.0f, 300.0f, _side_left, COLOR_BLUE);
	text_draw(_font_small, players[PIN(player, 0, 3)], x + width - 14.0f, y + 7.0f, _side_right, COLOR_CHOSEN);
}

/* the controller in half a screen: Back and Start, which never change, go
without a name */
static void box_buttons_draw(unsigned char layout, real x, real y)
{
	static struct control_way const ways[] =
	{
		{ _layout_button_left_trigger, _side_right, -170, -60, -84, -2, 1 }, { _layout_button_left_bumper, _side_right, -170, -40, -91, -3, 1 },
		{ _layout_button_left_stick, _side_right, -170, -20, -84, -14, 3 }, { _layout_button_dpad_left, _side_right, -170, 0, 0, -17, 0 },
		{ _layout_button_right_trigger, _side_left, 170, -60, 84, 2, 1 }, { _layout_button_right_bumper, _side_left, 170, -40, 93, 3, 1 },
		{ _layout_button_y, _side_left, 170, -20, 110, 8, -2 }, { _layout_button_b, _side_left, 170, 0, 95, 7, 6 },
		{ _layout_button_a, _side_left, 170, 20, 79, 6, 8 }, { _layout_button_x, _side_left, 170, 40, 65, 0, 9 },
		{ _layout_button_right_stick, _side_left, 170, 60, 52, 8, 11 }
	};
	struct controller controller = { x, y, BOX_SCALE, TRUE };

	control_ways_draw(&controller, layout, ways, NUMBEROF(ways), 1.0f, 0.62f);
}

/* the sticks in half a screen: the names beside the controller, on their
stick's side */
static void box_sticks_draw(unsigned char sticks, real x, real y)
{
	struct controller controller = { x, y, BOX_SCALE, TRUE };
	short stick;

	controller_draw(&controller, TRUE);
	for (stick = 0; stick < 2; stick++)
	{
		enum { AWAY = 124, APART = 28 };
		real_point2d at = control_point(&controller, stick ? _layout_button_right_stick : _layout_button_left_stick);
		struct stick_use use = stick_use_get(sticks, stick);
		short side = stick ? _side_left : _side_right;
		real beside = x + (stick ? AWAY : -AWAY) * THING_WIDE;

		stick_arrows_draw(&use, at, 0.38f);
		label_draw(use.up, beside, at.y - APART, side, use.rgb_up);
		label_draw(use.turns ? "Rotate Left/Right" : "Strafe Left/Right", beside, at.y, side, use.rgb_sideways);
		label_draw(use.down, beside, at.y + APART, side, use.rgb_up);
	}
}

static void boxed_page_draw(struct options_state const *state, struct options_scene const *scene)
{
	static char const *const titles[] = { "", "OPTIONS", "CONTROLLER SETUP", "ADVANCED CONTROLS", "SOUND SETUP", "VIDEO SETUP", "", "", "" };
	/* (as OPTIONS names it: the page's own title leaves no room for the
	player's number in a quarter) */
	char const *title = scene->view == _options_view_quarter && state->page == _options_page_advanced ? "ADVANCED SETUP" : titles[state->page];
	boolean quarter = scene->view == _options_view_quarter;
	real view_width = quarter ? 320.0f : 640.0f, middle = view_width * 0.5f;

	if (state->page == _options_page_options)
	{
		enum { WIDTH = 250, HEIGHT = 192, TOP = 17, PITCH = 28 };
		real x = middle - WIDTH * 0.5f;

		box_draw(title, scene->player, x, TOP, WIDTH, HEIGHT);
		list_draw(state, x + 14.0f, TOP + 41.0f, WIDTH - 28.0f, PITCH);
		small_keys_draw(middle, TOP + HEIGHT - 25.0f, "=BACK", "=SELECT", TRUE);
	}
	else
	{
		/* (a quarter has room for the rows alone, their names by themselves) */
		real width = quarter ? 300.0f : 544.0f, x = middle - width * 0.5f, y = 5.0f, height = 211.0f;

		box_draw(title, scene->player, x, y, width, height);
		box_rows_draw(state, x + 10.0f, y + BOX_ROWS_TOP, width - 20.0f, quarter);
		if (!quarter && state->page == _options_page_controller)
		{
			if (state->row == _options_row_buttons)
				box_buttons_draw(state->values.buttons, X(middle), Y(y) + 193.5f);
			else
				box_sticks_draw(state->values.sticks, X(middle), Y(y) + 193.5f);
		}
		if (!quarter && state->page != _options_page_controller)
		{
			real rows_bottom = y + BOX_ROWS_TOP + options_row_count(state) * (real)BOX_ROWS_PITCH, room = y + height - 29.0f - rows_bottom;

			/* (where a line or two still fit) */
			if (room > 44.0f)
				help_draw(options_help(state), x + 18.0f, rows_bottom + room * 0.5f, width - 40.0f, COLOR_CHOSEN);
		}
		box_keys_draw(x + width - 14.0f, y + height - 25.0f, state->page != _options_page_controller);
	}
}

/* ---------- the pictures made ready ahead */

/* a page's pictures besides the boxes' */
static unsigned long page_pictures(short page, boolean boxed)
{
	static unsigned long const whole[NUMBER_OF_OPTIONS_PAGES] =
	{
		0,
		FLAG(_options_picture_options) | FLAG(_options_picture_pad_panel) | FLAG(_options_picture_pad_edge) | FLAG(_options_picture_speaker) |
			FLAG(_options_picture_tv) | FLAG(_options_picture_controls),
		FLAG(_options_picture_title_controller_setup) | FLAG(_options_picture_pad) | FLAG(_options_picture_controls),
		FLAG(_options_picture_title_advanced_controls) | FLAG(_options_picture_pad_small) | FLAG(_options_picture_controls),
		FLAG(_options_picture_title_sound_setup) | FLAG(_options_picture_speaker) | FLAG(_options_picture_controls),
		FLAG(_options_picture_title_video_setup) | FLAG(_options_picture_tv) | FLAG(_options_picture_tv_film) | FLAG(_options_picture_tv_edge) |
			FLAG(_options_picture_controls),
		FLAG(_options_picture_title_edit_button_layout) | FLAG(_options_picture_pad_small) | FLAG(_options_picture_controls),
		0,
		FLAG(_options_picture_title_credits),
		0
	};

	if (boxed)
		return page == _options_page_controller ? FLAG(_options_picture_pad_small) | FLAG(_options_picture_controls) : 0;
	return whole[page];
}

/* those of the page that is shown and of the one that is a press away */
static void pictures_ask(struct options_state const *state, boolean boxed)
{
	unsigned long wanted = page_pictures(state->page, boxed) | page_pictures(options_page_ahead(state), boxed);
	short index;

	for (index = 0; index < NUMBER_OF_OPTIONS_PICTURES; index++)
	{
		if (TEST_FLAG(wanted, index))
			options_art_soon(index);
	}
}

/* ---------- public code */

void options_draw_begin(short host)
{
	unsigned long wanted = FLAG(_options_picture_box) | page_pictures(options_first_page(host), FALSE);
	short index;

	for (index = 0; index < NUMBER_OF_OPTIONS_PICTURES; index++)
	{
		if (TEST_FLAG(wanted, index))
			options_art_stays(index);
	}
}

void options_draw(struct options_state const *state, struct options_scene const *scene)
{
	page_alpha = scene->alpha;
	pictures_ask(state, scene->view != _options_view_whole);
	if (state->page == _options_page_revert)
	{
		revert_draw(state, scene, scene->view == _options_view_whole ? 246.0f : 120.0f);
		return;
	}
	if (scene->view != _options_view_whole && state->page != _options_page_pause)
	{
		boxed_page_draw(state, scene);
		return;
	}
	switch (state->page)
	{
	case _options_page_pause:
		/* (the middle of its view, the campaign's two boxes beside each other) */
		if (state->host == _options_host_multiplayer)
			multiplayer_pause_draw(state, scene->view == _options_view_quarter ? 160.0f : 319.0f, scene->view == _options_view_whole ? 242.5f : 113.0f);
		else
			campaign_pause_draw(state, scene, scene->view == _options_view_whole ? 241.5f : 120.0f);
		break;
	case _options_page_options:
		options_page_draw(state, scene);
		break;
	case _options_page_credits:
		credits_page_draw();
		break;
	default:
		settings_page_draw(state);
		break;
	}
}
