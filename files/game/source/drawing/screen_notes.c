/*
SCREEN_NOTES.C

Halo 360 FPS (2026-12-22): see screen_notes.h.

All of it is written and taken by the thread that draws the picture (the game's, or the one that draws for it while it waits:
xenon_split_draw.c): the films' bars, the menus and the flash are drawn by that thread itself. The HUD is a part of the picture
(draw_parts.h) and any thread's: the game's writes its notes before it hands the HUD out or after it has waited for it, and takes
them as the picture is shown.
*/

#include "cseries.h"
#include "interface/ui_widget.h"
#include "rasterizer/rasterizer.h"
#include "render/render.h"
#include "screen_notes.h"

#include <stdlib.h>
#include <string.h>

enum
{
	/* the lines of the game's screen (d3d8_gl.c's SCREEN_HEIGHT) */
	SCREEN_NOTES_LINES = 480,
	/* a title whose time comes within so many steps is noted already: a fifth of a second, what the overlay takes to make room */
	SCREEN_NOTES_TITLE_AHEAD = 6,
	/* render_screen_flash's type that lays its colour over the picture (player_effects.c's _render_screen_flash_type_lighten) */
	SCREEN_NOTES_FLASH_OVER = 1,
	/* the menus' columns, in the middle of the screen's, and where what is on them begins */
	SCREEN_NOTES_MENUS_WIDE = 640,
	SCREEN_NOTES_MENUS_LEFT = 64,
};

/* the menus' dimming picture is black at ten fifteenths: its texels' alpha, 0xA of 0xF (DXT3, all alike), in every map */
#define SCREEN_NOTES_GREY (10.0f / 15.0f)

static struct screen_notes notes = { .light = 1.0f };

/* whether the view being drawn is the one at the screen's lower left (what a mirror shows is drawn as a view of its own, the
menus and the flash in it too: not that one) */
static boolean notes_view(void)
{
	return !render.camera.mirrored && render.camera.viewport_bounds.x0 < halo_screen_width() / 2 &&
		render.camera.viewport_bounds.y1 > SCREEN_NOTES_LINES / 2;
}

void screen_note_sensor(
	short x,
	short y,
	short half)
{
	const float wide = (float)halo_screen_width();

	if (!notes_view() || half <= 0)
		return;
	notes.sensor_x = (float)(render.camera.viewport_bounds.x0 + x) / wide;
	notes.sensor_y = (float)(render.camera.viewport_bounds.y0 + y) / (float)SCREEN_NOTES_LINES;
	notes.sensor_wide = (float)half / wide;
	notes.sensor_high = (float)half / (float)SCREEN_NOTES_LINES;

	return;
}

void screen_note_dead(
	void)
{
	if (notes_view())
		notes.dead = 1.0f;

	return;
}

void screen_note_bars(
	float amount)
{
	notes.bars = PIN(amount, 0.0f, 1.0f);

	return;
}

void screen_note_title(
	short time)
{
	if (time >= -SCREEN_NOTES_TITLE_AHEAD)
		notes.title = 1.0f;

	return;
}

void screen_note_flash(
	struct render_screen_flash const *flash)
{
	/* (what is left of the picture's light is covered by the colour: black by a black one, not at all by a white one) */
	if (flash->type == SCREEN_NOTES_FLASH_OVER && notes_view())
	{
		const real brightest = MAX(flash->color.red, MAX(flash->color.green, flash->color.blue));

		notes.black = MAX(notes.black, PIN(flash->intensity * flash->color.alpha * (1.0f - brightest), 0.0f, 1.0f));
	}

	return;
}

void screen_note_fade(
	float share)
{
	notes.black = MAX(notes.black, PIN(share, 0.0f, 1.0f));

	return;
}

void screen_note_loading(
	void)
{
	notes.black = 1.0f;

	return;
}

void screen_note_laid_over(
	char const *picture,
	float alpha)
{
	const boolean grey = !strcmp(picture, "ui\\shell\\bitmaps\\semi_transparent_grey");

	if (notes_view() && (grey || !strcmp(picture, "ui\\shell\\bitmaps\\black")))
		notes.light *= 1.0f - PIN(alpha, 0.0f, 1.0f) * (grey ? SCREEN_NOTES_GREY : 1.0f);

	return;
}

void screen_note_page(
	void)
{
	notes.page = 1.0f;

	return;
}

void screen_note_covered(
	void)
{
	if (notes_view())
		notes.black = 1.0f;

	return;
}

void screen_notes_take(
	struct screen_notes *taken)
{
	if (main_menu_is_active())
		notes.page = 1.0f;
	notes.menus = ((float)(halo_screen_width() - SCREEN_NOTES_MENUS_WIDE) * 0.5f + (float)SCREEN_NOTES_MENUS_LEFT) / (float)halo_screen_width();
	*taken = notes;
	memset(&notes, 0, sizeof(notes));
	notes.light = 1.0f;

	return;
}

