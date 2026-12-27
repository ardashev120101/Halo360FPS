/*
RASTERIZER_TRANSPARENT_GEOMETRY.H

Narrow cross-translation-unit interface owned by RASTERIZER_TRANSPARENT_GEOMETRY.C.
*/

#ifndef __RASTERIZER_TRANSPARENT_GEOMETRY_H
#define __RASTERIZER_TRANSPARENT_GEOMETRY_H
#pragma once

#include "cseries.h"

struct transparent_geometry_group;

/* port: static enclosure recognition, used when model tags load. */
struct shader;
struct vertex_buffer;
struct triangle_buffer;
boolean rasterizer_transparent_geometry_is_enclosure(
	struct shader const *glass, struct vertex_buffer const *outer,
	struct triangle_buffer const *triangles,
	struct shader const *energy, struct vertex_buffer const *inner);

void rasterizer_transparent_geometry_groups_begin(
	void);
void rasterizer_transparent_geometry_groups_end(
	void);
boolean rasterizer_transparent_geometry_group_reads_screen( /* Halo 360 FPS */
	struct transparent_geometry_group const *group);
void rasterizer_transparent_geometry_group_draw(
	struct transparent_geometry_group *group,
	boolean dirty);
void rasterizer_transparent_geometry_group_draw__internal(
	struct transparent_geometry_group const *group,
	boolean has_lightmap);

/* port: refine centroid sorting using planar BSP glass and model bounds. */
void rasterizer_transparent_geometry_order_models(short *order, long count);
/* port (Halo 360 FPS): a model's group is filled in: its extent is worked out by the thread that did; a window begins: the
last one's extents, `count` of them, are forgotten */
void rasterizer_transparent_geometry_note_model(
	struct transparent_geometry_group const *group);
void rasterizer_transparent_geometry_forget_models(
	long count);

/* port (Halo 360 FPS): rasterizer_xbox_transparent_geometry.c; first_vertex: rasterizer_dynamic_vertices_first and the sprite's own */
byte *rasterizer_transparent_geometry_sprite_corners(
	long first_vertex);

#endif /* __RASTERIZER_TRANSPARENT_GEOMETRY_H */
