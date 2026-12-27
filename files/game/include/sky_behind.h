/*
SKY_BEHIND.H

Halo 360 FPS (2026-12-21): the sky drawn after what hides it, and only where nothing does. The game draws the sky first, the
whole of the picture in several layers, and the level over it: in a30's fight 1.0 ms of the GPU's 16 a frame, most of it
never seen. Between sky_behind_begin and _end every point drawn is taken as lying at the farthest depth and is drawn where
no nearer one has been: what the level covers is thrown out by the coarse depth test, sixty-four pixels at a time. The
picture is the same: the passes before it that change the picture (the objects, the lightmaps) write depth wherever they
do, and the next that adds to what is there comes after it. The console's drawing only
(xbox360/graphics/xenon_d3d_direct.inl); the other builds draw the sky first, as the game does.
*/
#ifndef __SKY_BEHIND_H
#define __SKY_BEHIND_H

#ifdef HALO_XENON
#define SKY_BEHIND 1
void sky_behind_begin(void);
void sky_behind_end(void);
#else
#define SKY_BEHIND 0
#define sky_behind_begin() ((void)0)
#define sky_behind_end() ((void)0)
#endif

#endif
