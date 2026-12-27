/*
LEVEL_VERTICES.H

Halo 360 FPS (2026-12-22): the console's drawing layer is told which vertices never change while they are in memory, so that it
can hand them to the graphics chip as they are (xbox360/graphics/xenon_d3d.inl, xenon_d3d_own_vertices).

A part of a level (a structure bsp) holds its vertices in one stretch, from the first vertex buffer's to where the part's own
structure begins (d20's third part: 3.3 of its 8 MB). A map holds its models' in one stretch of its tags, from the first vertex
buffer's to the first index buffer's (2.3 to 5.0 MB in the game's maps). Elsewhere than on the console, and for a Halo Custom
Edition map, whose vertices are given buffers of their own (custom_edition_geometry.c), nothing is told.
*/
#ifndef __LEVEL_VERTICES_H
#define __LEVEL_VERTICES_H

/* the part has been loaded and its buffers registered: their list, as the part's header has it (D3DVertexBuffer); end: where
the part's structure begins, past the last vertex */
void level_vertices_loaded(void const *buffers, long count, void const *end);
/* it is about to go, or its place to be written over */
void level_vertices_gone(void);

/* the same of the map's models: the lists of its vertex and its index buffers (D3DVertexBuffer, D3DIndexBuffer) */
void model_vertices_loaded(void const *buffers, long count, void const *index_buffers, long index_count);
void model_vertices_gone(void);

#endif
