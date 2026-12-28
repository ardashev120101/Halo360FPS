/*
OPTIONS_ART.C

Halo 360 FPS: the pause menu's own pictures (options_art.h says how).
*/

#include "cseries.h"
#include "bitmaps/bitmaps.h"
#include "bitmaps/bitmap_group.h"
#include "rasterizer/rasterizer.h"
#include "rasterizer/xbox/rasterizer_xbox_hardware_bitmaps.h"
#include "options_art.h"

#include <math.h>
#include <string.h>

long hud_hires_asset_count(void);
char const *hud_hires_asset_tag(long asset);
void hud_hires_register_placeholder(long asset, unsigned long const *texture);
unsigned long system_milliseconds(void);
void platform_log(char const *format, ...);

/* ---------- constants */

enum
{
	/* the empty bitmap's size: only its texture's address is asked for */
	EMPTY_SIZE = 8,
	_bitmap_format_a8r8g8b8 = 11,
	/* the pictures stay so long after the last page: a menu opened again soon
	has them at once, and no frame with them in it is on its way any more */
	KEPT_MILLISECONDS = 10000,
	/* what stays with the map is asked for again so often: a wish is lost
	while the console's thread for it is full, and one may have failed for
	want of memory */
	AGAIN_MILLISECONDS = 1000
};

/* (the game's screen is 640 by 480 units) */
#define UNITS_X(x) ((x) * 0.5f)
#define UNITS_Y(y) ((y) * (480.0f / 720.0f))

/* ---------- globals */

struct options_picture_place
{
	char const *tag;
	short width, height;
};
#include "options_art_places.inc"

static struct
{
	struct bitmap_data *bitmap;
	/* its place among the program's pictures, once known */
	long asset;
	boolean known, tried, stays;
} pictures[NUMBER_OF_OPTIONS_PICTURES];

/* there are pictures that are to go, and when one was last drawn */
static boolean pictures_here;
static unsigned long pictures_drawn_at;
static unsigned long stays_asked_at;

/* ---------- private code */

static long picture_asset(short index)
{
	if (!pictures[index].known)
	{
		long asset = hud_hires_asset_count() - 1;

		while (asset >= 0 && strcmp(hud_hires_asset_tag(asset), options_picture_places[index].tag)) asset--;
		pictures[index].asset = asset;
		pictures[index].known = TRUE;
	}
	return pictures[index].asset;
}

static struct bitmap_data *picture(short index)
{
	pictures_drawn_at = system_milliseconds();
	pictures_here = TRUE;
	if (!pictures[index].tried)
	{
		long asset = picture_asset(index);
		struct bitmap_data *bitmap = asset >= 0 ? bitmap_2d_new(EMPTY_SIZE, EMPTY_SIZE, 0, _bitmap_format_a8r8g8b8) : NULL;

		pictures[index].tried = TRUE;
		if (bitmap && !rasterizer_bitmap_new(bitmap))
		{
			bitmap_delete(bitmap);
			bitmap = NULL;
		}
		if (bitmap)
		{
			/* (nothing to see until the picture is unpacked) */
			csmemset(bitmap->base_address, 0, EMPTY_SIZE * EMPTY_SIZE * sizeof(pixel32));
			rasterizer_bitmap_changed(bitmap);
			hud_hires_register_placeholder(asset, bitmap->hardware_format);
			pictures[index].bitmap = bitmap;
		}
		else
			platform_log("options menu: the picture %s cannot be drawn", options_picture_places[index].tag);
	}
	return pictures[index].bitmap;
}

static void picture_go(short index)
{
	if (pictures[index].bitmap)
		hud_hires_register_placeholder(picture_asset(index), NULL);
#ifdef HALO_XENON
	/* (xbox360/graphics/xenon_hudpics.c keeps what it unpacked) */
	{
		extern void xenon_hudpics_button_done(long asset);

		xenon_hudpics_button_done(picture_asset(index));
	}
#endif
	if (pictures[index].bitmap)
		bitmap_delete(pictures[index].bitmap);
	pictures[index].bitmap = NULL;
	pictures[index].tried = FALSE;
}

/* four corners, round the quad from the upper left, each with its place in
the picture and its colour */
static void quad_draw(struct bitmap_data *bitmap, real_point2d const *places, real_point2d const *texels, pixel32 above, pixel32 below)
{
	struct rasterizer_dynamic_screen_geometry_parameters parameters;
	struct dynamic_screen_vertex vertices[NUMBER_OF_POINTS_PER_RECTANGLE];
	short index;

	csmemset(&parameters, 0, sizeof(parameters));
	parameters.map[0] = bitmap;
	parameters.map_texture_scale[0].i = parameters.map_texture_scale[0].j = 1.0f;
	parameters.map_scale[0].i = parameters.map_scale[0].j = 1.0f;
	for (index = 0; index < NUMBER_OF_POINTS_PER_RECTANGLE; index++)
	{
		vertices[index].position.x = UNITS_X(places[index].x);
		vertices[index].position.y = UNITS_Y(places[index].y);
		vertices[index].texture_coordinates = texels[index];
		vertices[index].color = index < 2 ? above : below;
	}
	rasterizer_psuedo_dynamic_screen_quad_draw(&parameters, vertices);
}

static void corners(real_point2d *points, real x0, real y0, real x1, real y1)
{
	points[0].x = points[3].x = x0;
	points[1].x = points[2].x = x1;
	points[0].y = points[1].y = y0;
	points[2].y = points[3].y = y1;
}

/* where a piece's own pixels are in its picture, 0 to 1 */
static void piece_texels(struct options_piece const *piece, real_point2d *texels, real u0, real v0, real u1, real v1)
{
	struct options_picture_place const *place = &options_picture_places[piece->picture];

	corners(texels, (piece->x + u0) / place->width, (piece->y + v0) / place->height,
		(piece->x + u1) / place->width, (piece->y + v1) / place->height);
}

/* ---------- public code */

/* the console's thread is to have it ready (elsewhere the first drawing unpacks
it, and is complete) */
static void picture_wish(short index)
{
#ifdef HALO_XENON
	extern void xenon_hudpics_button_soon(long asset);

	xenon_hudpics_button_soon(picture_asset(index));
#else
	(void)index;
#endif
}

void options_art_frame(void)
{
	short index;

	if (system_milliseconds() - stays_asked_at >= AGAIN_MILLISECONDS)
	{
		stays_asked_at = system_milliseconds();
		for (index = 0; index < NUMBER_OF_OPTIONS_PICTURES; index++)
		{
			if (pictures[index].stays)
				picture_wish(index);
		}
	}
	if (!pictures_here || system_milliseconds() - pictures_drawn_at <= KEPT_MILLISECONDS)
		return;
	for (index = 0; index < NUMBER_OF_OPTIONS_PICTURES; index++)
	{
		if (!pictures[index].stays)
			picture_go(index);
	}
	pictures_here = FALSE;
}

void options_art_dispose(void)
{
	short index;

	for (index = 0; index < NUMBER_OF_OPTIONS_PICTURES; index++)
	{
		picture_go(index);
		pictures[index].stays = FALSE;
	}
	pictures_here = FALSE;
}

void options_art_soon(short index)
{
	pictures_here = TRUE;
	picture_wish(index);
}

void options_art_stays(short index)
{
	pictures[index].stays = TRUE;
	picture_wish(index);
}

void options_art_draw(short piece, real x, real y, real scale_x, real scale_y, pixel32 color)
{
	struct options_piece const *part = &options_pieces[piece];
	struct bitmap_data *bitmap = picture(part->picture);
	real_point2d places[NUMBER_OF_POINTS_PER_RECTANGLE], texels[NUMBER_OF_POINTS_PER_RECTANGLE];
	real x0 = x + part->corner_x * scale_x, x1 = x + (part->corner_x + part->width) * scale_x;
	/* (turned round in its picture: a quad whose corners go the other way
	round shows its back, which is not drawn) */
	boolean turned = scale_x < 0.0f;

	if (!bitmap)
		return;
	piece_texels(part, texels, turned ? part->width : 0.0f, 0.0f, turned ? 0.0f : part->width, part->height);
	corners(places, turned ? x1 : x0, y + part->corner_y * scale_y, turned ? x0 : x1, y + (part->corner_y + part->height) * scale_y);
	quad_draw(bitmap, places, texels, color, color);
}

void options_art_thing(short piece, real x, real y, real scale, pixel32 color)
{
	options_art_draw(piece, x, y, scale * THING_WIDE, scale < 0.0f ? -scale : scale, color);
}

void options_art_draw_along(short piece, real x, real y, real dx, real dy, real scale, pixel32 color)
{
	struct options_piece const *part = &options_pieces[piece];
	struct bitmap_data *bitmap = picture(part->picture);
	real_point2d places[NUMBER_OF_POINTS_PER_RECTANGLE], texels[NUMBER_OF_POINTS_PER_RECTANGLE];
	short index;

	if (!bitmap)
		return;
	piece_texels(part, texels, 0.0f, 0.0f, part->width, part->height);
	corners(places, part->corner_x * scale, part->corner_y * scale, (part->corner_x + part->width) * scale, (part->corner_y + part->height) * scale);
	for (index = 0; index < NUMBER_OF_POINTS_PER_RECTANGLE; index++)
	{
		real along = places[index].x, across = places[index].y;

		places[index].x = x + (along * dx - across * dy) * THING_WIDE;
		places[index].y = y + along * dy + across * dx;
	}
	quad_draw(bitmap, places, texels, color, color);
}

void options_art_part(short piece, real u0, real v0, real u1, real v1, real x0, real y0, real x1, real y1, pixel32 above, pixel32 below)
{
	struct options_piece const *part = &options_pieces[piece];
	struct bitmap_data *bitmap = picture(part->picture);
	real_point2d places[NUMBER_OF_POINTS_PER_RECTANGLE], texels[NUMBER_OF_POINTS_PER_RECTANGLE];

	if (!bitmap || x1 <= x0 || y1 <= y0)
		return;
	piece_texels(part, texels, u0, v0, u1, v1);
	corners(places, x0, y0, x1, y1);
	quad_draw(bitmap, places, texels, above, below);
}

void options_art_box(real x0, real y0, real x1, real y1, pixel32 above, pixel32 below)
{
	/* (a point in the middle of the panel's inside: white, wholly seen) */
	struct options_piece const *part = &options_pieces[_options_piece_panel_inside];
	real u = part->width * 0.5f, v = part->height * 0.5f;

	options_art_part(_options_piece_panel_inside, u, v, u, v, x0, y0, x1, y1, above, below);
}

void options_art_line(real x0, real y0, real x1, real y1, pixel32 color, real alpha)
{
	/* (as it is seen: as thick whichever way it goes) */
	real dx = (x1 - x0) / THING_WIDE, dy = y1 - y0, length = (real)sqrt(dx * dx + dy * dy);
	short pass;

	if (length <= 0.0f)
		return;
	for (pass = 0; pass < 2; pass++)
	{
		struct options_piece const *part = &options_pieces[pass ? _options_piece_line : _options_piece_line_shadow];
		struct bitmap_data *bitmap = picture(part->picture);
		real_point2d places[NUMBER_OF_POINTS_PER_RECTANGLE], texels[NUMBER_OF_POINTS_PER_RECTANGLE];
		/* (the pieces are twice as thick as they are drawn) */
		real across_x = -dy / length * part->height * 0.25f * THING_WIDE, across_y = dx / length * part->height * 0.25f;
		pixel32 drawn = pass ? color : (pixel32)(alpha * 127.0f) << 24;

		if (!bitmap)
			return;
		piece_texels(part, texels, 2.0f, 0.0f, part->width - 2.0f, part->height);
		places[0].x = x0 - across_x; places[0].y = y0 - across_y;
		places[1].x = x1 - across_x; places[1].y = y1 - across_y;
		places[2].x = x1 + across_x; places[2].y = y1 + across_y;
		places[3].x = x0 + across_x; places[3].y = y0 + across_y;
		quad_draw(bitmap, places, texels, drawn, drawn);
	}
}
