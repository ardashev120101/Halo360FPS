/*
DIRECT_VERTICES.H

Halo 360 FPS direct-draws (2026-12-21): a primitive whose vertices the caller writes itself, straight into the GPU's memory
and in the vertex shader's own layout, in place of D3DDevice_Begin, a call for each register of each vertex, and
D3DDevice_End. For the drawing code that makes thousands of vertices a frame (the decals). The console's drawing only
(xbox360/graphics/xenon_d3d_direct.inl); the other builds draw by the calls.

	made = direct_vertices_begin(primitive, count, registers, &vertices);
	made > 0    write count vertices of vertices.stride floats from vertices.at, every register named in full (four
	            floats at vertices.place[register]), then direct_vertices_end()
	made < 0    nothing is to be drawn (as the calls would find: no room, a picture not shown)
	made == 0   not this way: draw it by the calls (registers are not exactly those the vertex shader reads, a
	            visibility test is being drawn, the drawing is only counted)

Nothing else may be drawn or set between the two. Each thread that records drawing has its own.
*/
#ifndef __DIRECT_VERTICES_H
#define __DIRECT_VERTICES_H

struct direct_vertices
{
	float *at;                /* the first vertex, on a sixteen-byte boundary */
	unsigned int stride;      /* a vertex, in floats */
	unsigned int place[16];   /* where in a vertex each register named is, in floats */
};

int direct_vertices_begin(int primitive, unsigned long count, unsigned int registers, struct direct_vertices *vertices);
void direct_vertices_end(void);

#endif
