/*
SKY_BEHIND.H

Halo 360 FPS (2026-12-21): the sky drawn after what hides it, and only where nothing does. The game draws the sky first, the
whole of the picture in several layers, and the level over it: in a30's fight 1.0 ms of the GPU's 16 a frame, most of it
never seen. Between sky_behind_begin and _end every point drawn is taken as lying at the farthest depth and is drawn where
no nearer one has been: what the level covers is thrown out by the coarse depth test, sixty-four pixels at a time. The
picture is the same: the passes before it that change the picture (the objects, the lightmaps) write depth wherever they
do, and the next that adds to what is there comes after it (xbox360/graphics/xenon_d3d_direct.inl).
*/
#ifndef __SKY_BEHIND_H
#define __SKY_BEHIND_H

void sky_behind_begin(void);
void sky_behind_end(void);

#endif
