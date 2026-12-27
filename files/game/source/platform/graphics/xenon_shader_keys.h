/*
XENON_SHADER_KEYS.H

Halo 360 FPS, the Xbox 360 build (2026-12-21): the pixel shaders the game's levels use, by the keys they are asked for with
(xenon_shader_keys.c, made from recorded play-throughs of every level). They are
made ready before the first picture (xenon_d3d.inl, xenon_shaders_prepare): the first draw with one made its text to find it in
the shader file, 0.1 to 0.3 ms while the picture waited, up to 33 of them where a new place came into view.
*/
#ifndef XENON_SHADER_KEYS_H
#define XENON_SHADER_KEYS_H

#include "xgpu.h"

struct xenon_shader_key
{
	unsigned int variant;
	struct nv2a_pixel_shader_key key;
};
extern const struct xenon_shader_key xenon_shader_keys[];
extern const unsigned int xenon_shader_key_count;

#endif
