/*
LEVEL_VERTICES.C: see level_vertices.h.
*/
#include "cseries.h"

#include <xtl.h>

#include "level_vertices.h"

#ifdef HALO_XENON
void xenon_d3d_own_vertices(int lot, unsigned long first, const void *end);   /* xbox360/graphics/xenon_d3d.inl */
enum { _own_level, _own_models };

/* the lowest of the buffers' addresses, which are the machine's own; 0: there is none */
static unsigned long lowest(void const *buffers, long count)
{
	/* (an index buffer begins as a vertex buffer does: Common, Data) */
	const D3DVertexBuffer *const buffer = buffers;
	unsigned long first = 0;
	long index;

	for (index = 0; index < count; index++)
		if (buffer[index].Data && (!first || buffer[index].Data < first))
			first = buffer[index].Data;
	return first;
}
#endif

void level_vertices_loaded(void const *buffers, long count, void const *end)
{
#ifdef HALO_XENON
	xenon_d3d_own_vertices(_own_level, lowest(buffers, count), end);
#else
	(void)buffers;
	(void)count;
	(void)end;
#endif
}

void level_vertices_gone(void)
{
#ifdef HALO_XENON
	xenon_d3d_own_vertices(_own_level, 0, NULL);
#endif
}

void model_vertices_loaded(void const *buffers, long count, void const *index_buffers, long index_count)
{
#ifdef HALO_XENON
	const unsigned long end = lowest(index_buffers, index_count);

	/* (the vertices' addresses and the indices' are written alike) */
	xenon_d3d_own_vertices(_own_models, end ? lowest(buffers, count) : 0, (const void *)(end | XENON_WINDOW));
#else
	(void)buffers;
	(void)count;
	(void)index_buffers;
	(void)index_count;
#endif
}

void model_vertices_gone(void)
{
#ifdef HALO_XENON
	xenon_d3d_own_vertices(_own_models, 0, NULL);
#endif
}
