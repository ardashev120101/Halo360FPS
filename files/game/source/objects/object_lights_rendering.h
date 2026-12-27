/*
OBJECT_LIGHTS_RENDERING.H

Narrow cross-translation-unit rendering interface owned by OBJECT_LIGHTS.C.
*/

#ifndef __OBJECT_LIGHTS_RENDERING_H
#define __OBJECT_LIGHTS_RENDERING_H
#pragma once

/* ---------- headers */

#include "cseries/cseries.h"

/* ---------- structures */

union real_point3d;
struct render_lighting;

/* ---------- prototypes/OBJECT_LIGHTS.C */

/* port (Halo 360 FPS draw-reads, HALO_XENON_DRAW_READS bit 0x80): the lights' step of the tick */
void lights_tick_update(
	void);
/* port (Halo 360 FPS draw-reads, bit 0x8000): at the tick's start, the rasterizer lights the drawing decided */
void lights_take_drawn(
	void);
void lights_preprocess_scene(
	void);
/* port (Halo 360 FPS draw-parts): the diffuse or the specular pass, cut into parts */
void lights_add_parts(
	boolean specular);
void lights_render_diffuse(
	void);
void lights_render_specular(
	void);
boolean lights_distant_lighting_at_point(
	long flags,
	union real_point3d const *position,
	struct render_lighting *lighting);
void lights_prepare_for_object_static(
	long object_index,
	struct render_lighting *lighting);

/* ---------- globals */

extern boolean object_light_interpolate;
extern real object_light_ambient_base;
extern real object_light_ambient_scale;
extern real object_light_secondary_scale;

#endif /* __OBJECT_LIGHTS_RENDERING_H */
