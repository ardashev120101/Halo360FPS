/*
OPTIONS_ART.H

Halo 360 FPS: the pause menu's own pictures (game/assets/options) drawn on the game's screen. The
level's maps carry none of the settings pages' art, so each picture is in the
program and stands in for an empty bitmap of the game's
(hud_hires_register_placeholder, as the controllers' button pictures do): it
is unpacked when a page first shows it, and goes when no page has been shown
for a while: a level can be a few megabytes from the end of the console's
memory. On the console a thread of its own unpacks them, and until one is ready
nothing of it is seen; so a page asks ahead for those of the next one, and what
a map's menus begin with is there as long as the map is.

Everything here is in pixels of a page of 1280 by 720, from the corner of the
view that is being drawn (in a split screen the player's own): 2 to one of the
game's units across and 1.5 down, as the boxes, the bars and the titles were
drawn. On the screen a unit is as wide as high (d3d8_gl.c, "the screen's
width"), so what was drawn as it looks, the picture of a thing (the controller,
the television, an arrow round a stick), is THING_WIDE times as wide here as in
its own pixels. (Until 2026-12-27 a wide screen stretched the page by just
that.)
*/
#ifndef HALO_OPTIONS_ART_H
#define HALO_OPTIONS_ART_H

#define THING_WIDE (4.0f / 3.0f)

struct options_piece
{
	short picture, x, y, width, height;
	/* its corner from its own zero point */
	real corner_x, corner_y;
};

#include "options_art_places.h"

extern struct options_piece const options_pieces[NUMBER_OF_OPTIONS_PIECES];

/* once a picture: whether they are to go */
void options_art_frame(void);
/* a map's tags go: the pictures with them */
void options_art_dispose(void);
/* a picture that is soon to be drawn (asked for in every picture as long as it
is so), and one that is to be ready as long as the map is there */
void options_art_soon(short picture);
void options_art_stays(short picture);

/* a piece with its zero point at x, y, so many times its size (less than
none: turned round) */
void options_art_draw(short piece, real x, real y, real scale_x, real scale_y, pixel32 color);
/* the picture of a thing, so many times its size (less than none: turned round) */
void options_art_thing(short piece, real x, real y, real scale, pixel32 color);
/* a thing twice the size it is drawn at, its right along the way (dx, dy), a
way one long as it is seen */
void options_art_draw_along(short piece, real x, real y, real dx, real dy, real scale, pixel32 color);
/* the part of a piece from u0, v0 to u1, v1 (its own pixels) stretched over a
box, in one colour above and another below */
void options_art_part(short piece, real u0, real v0, real u1, real v1, real x0, real y0, real x1, real y1, pixel32 above, pixel32 below);
/* a box of one colour, or of one above and another below */
void options_art_box(real x0, real y0, real x1, real y1, pixel32 above, pixel32 below);
/* a line with a dark one under it, of the pointers' width */
void options_art_line(real x0, real y0, real x1, real y1, pixel32 color, real alpha);

#endif
