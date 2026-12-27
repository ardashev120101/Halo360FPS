/*
SPRITE_BOX.H

Halo 360 FPS (2026-12-21): the part of a sprite that shows.

A particle is a square of its texture, and most squares of smoke show nothing round their edge: three quarters of the texels of
"smoke impact", of drifting and of residual smoke have no alpha at all. The graphics chip works through every pixel of the
square all the same, and in thick smoke it is what a picture waits for. So when a texture has been read from the drive, the
smallest upright box round what shows of each of its sprites is worked out (sprite_boxes_make, on the thread that reads), and
build_sprite (render/render_sprite.c) draws that box of the square: four corners as before, half the pixels for those kinds of
smoke, four fifths for an explosion's.

What does not show depends on the blending (rasterizer_xbox_transparent_geometry.c, the effect shader): with alpha blending a
texel without alpha, where light is added or taken away or the brighter one is kept a black one. The other blendings have no such
texel in these textures, and their squares stay whole. The box is good for a texture drawn at its own size or larger, and down
to half of it (the texture's first two levels); a smaller sprite costs little and stays whole.

The box lies in two fields of the sprite's own that nothing uses (0 in all 22,640 sprites of the shipped maps): 0 is "not known".
*/

#ifndef __SPRITE_BOX_H
#define __SPRITE_BOX_H
#pragma once

#include "cseries/cseries.h"

struct bitmap_data;
struct bitmap_group_sprite;

/* the texture has been read: its texels as they are in the map's file */
void sprite_boxes_make(struct bitmap_data const *bitmap, byte const *texels);

/* the box of the sprite's bounds that shows with this blending (shader_effect's framebuffer_blend_function), at this many of the
texture's texels a pixel; FALSE: all of it, `shown` untouched */
boolean sprite_box_shown(struct bitmap_group_sprite const *sprite, short framebuffer_blend_function, real texels_a_pixel,
	real_rectangle2d *shown);

#endif /* __SPRITE_BOX_H */
