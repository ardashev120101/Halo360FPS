/*
LIGHT_BOUNDS.H

Halo 360 FPS (2026-12-21): a moving light's draws kept to the part of the picture the light reaches. The game draws every
surface the light touches in whole, once for its light and once for its shine, though beyond its radius it adds nothing: in
a30's fight 4.5 ms of the GPU's 16 a frame. And (2026-12-22) an object's shadow: the level's triangles it falls on are drawn
in whole for it as well, a floor from wall to wall for the shadow of one that stands on it. The picture is the same. The
console's drawing only (xbox360/graphics/xenon_d3d_direct.inl); the other builds draw as they always did.

	light_bounds_begin(center, box, ball)   from here on. Outside a box of `box` to each side of the light, along the world's
	                                        axes, the draws add nothing; nor farther than `ball` from it (0: not known)
	shadow_bounds_begin(center, forward, left, up, radius)
	                                        the same for a shadow about to be laid on the level: center, forward, left, up as
	                                        rasterizer_xbox_shadows.c has them (local_shadow_matrix), radius the object's
	picture_rows_begin(from, to)            (2026-12-25) the draws from here on show in these of the picture's 480 rows only, whatever
	                                        they are: what else they would draw is covered (game/source/drawing/film_bounds.h)
	light_bounds_end()                      the whole picture again

Between them only draws into the picture the window is drawn into, with the vertex constants 0 to 3 as they are at the
beginning. Each thread that records drawing has its own.

How far a light reaches, by the texture "rasterizer\distance attenuation" (32 texels a side and its smaller levels, a black border),
in radii, with the filter's reach of a texel: read from the maps, 2026-12-21.
  nearest texels when it is made smaller (the light):        box 1, ball 1.25
  smaller levels and their neighbours mixed (the shine):     box 1.25 down to the level of 4 texels. The two below it are used
      where the light is under four pixels high, and add under a 255th there
A shadow: its picture's border and the last texels of its fade, "rasterizer\linear corner fade" (16 a side, the larger of the
two places, so 1 from the box's edge on), take nothing away (tools' look at all 24 maps, 2026-12-22).
*/
#ifndef __LIGHT_BOUNDS_H
#define __LIGHT_BOUNDS_H

#define LIGHT_BOUNDS_BOX 1.0f
#define LIGHT_BOUNDS_BALL 1.25f
#define LIGHT_BOUNDS_SHINE_BOX 1.25f

#ifdef HALO_XENON
void light_bounds_begin(const float *center, float box, float ball);
void shadow_bounds_begin(const float *center, const float *forward, const float *left, const float *up, float radius);
void picture_rows_begin(int from, int to);
void light_bounds_end(void);
#else
#define light_bounds_begin(center, box, ball) ((void)0)
#define shadow_bounds_begin(center, forward, left, up, radius) ((void)0)
#define picture_rows_begin(from, to) ((void)0)
#define light_bounds_end() ((void)0)
#endif

#endif
