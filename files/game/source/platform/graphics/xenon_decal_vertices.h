/*
XENON_DECAL_VERTICES.H

Halo 360 FPS direct-draws (2026-12-21): a decal's vertices written straight into the GPU's memory, in the vertex shader's
layout, in place of three Direct3D calls a vertex (SetVertexData4ub, 2f and 4f), each of which stored four numbers in the
drawing's registers and again in the vertex being made, which was then copied to a list and the list to the GPU's memory.
In a30's fight those calls were half of what the decals took.

A decal's own vertex is sixteen bytes: a position (three floats) and its texture coordinates (two shorts, u first). The
GPU's is a register of sixteen bytes for each input of the vertex shader, in register order: the position with 1.0, the
texture coordinates (s / 32767.0f, exactly as the game makes them, then 0.0 and 1.0) and the decal's colour.

Pure functions.
*/
#ifndef XENON_DECAL_VERTICES_H
#define XENON_DECAL_VERTICES_H

#ifdef __ALTIVEC__
#include <altivec.h>
#endif

/* where in a vertex each of a decal's three registers is, in floats from its beginning; stride: a vertex, in floats */
struct xenon_decal_layout
{
	unsigned int position, texcoord, colour, stride;
};

/* one vertex: vertex, sixteen bytes of the decal's; in_order: u is the first of the two shorts (else the second, as before
2026-12-03) */
static __inline__ void xenon_decal_vertex_plain(float *out, const struct xenon_decal_layout *layout, const void *vertex,
	const float colour[4], int in_order)
{
	const float *in = (const float *)vertex;
	const short *uv = (const short *)(in + 3);
	float *at = out + layout->position;
	int index;

	at[0] = in[0];
	at[1] = in[1];
	at[2] = in[2];
	at[3] = 1.0f;
	at = out + layout->texcoord;
	at[0] = (float)uv[in_order ? 0 : 1] / 32767.0f;
	at[1] = (float)uv[in_order ? 1 : 0] / 32767.0f;
	at[2] = 0.0f;
	at[3] = 1.0f;
	at = out + layout->colour;
	for (index = 0; index < 4; index++)
		at[index] = colour[index];
}

/* count vertices from out (sixteen-byte aligned) */
static __inline__ void xenon_decal_vertices(float *out, const struct xenon_decal_layout *layout, const void *vertices,
	unsigned long count, const float colour[4], int in_order)
{
	const unsigned char *in = (const unsigned char *)vertices;
	unsigned long index = 0;

#ifdef __ALTIVEC__
	if (!((unsigned long)in & 15) && !((unsigned long)colour & 15))
	{
		const vector float colours = vec_ld(0, colour), zero_one = { 0.0f, 0.0f, 0.0f, 1.0f };
		const vector unsigned int last = { 0u, 0u, 0u, 0xFFFFFFFFu }, last_two = { 0u, 0u, 0xFFFFFFFFu, 0xFFFFFFFFu };
		/* the two shorts first, in their order or turned round (the rest is not used) */
		const vector unsigned char first = { 12, 13, 14, 15, 12, 13, 14, 15, 12, 13, 14, 15, 12, 13, 14, 15 };
		const vector unsigned char turned = { 14, 15, 12, 13, 14, 15, 12, 13, 14, 15, 12, 13, 14, 15, 12, 13 };
		const vector unsigned char pick = in_order ? first : turned;
		const vector float most = { 32767.0f, 32767.0f, 32767.0f, 32767.0f };
		const vector float share = { 1.0f / 32767.0f, 1.0f / 32767.0f, 1.0f / 32767.0f, 1.0f / 32767.0f };
		const vector float nothing = { -0.0f, -0.0f, -0.0f, -0.0f };

		for (; index < count; index++, in += 16, out += layout->stride)
		{
			const vector float vertex = vec_ld(0, (const float *)in);
			const vector signed short shorts = (vector signed short)vec_perm((vector unsigned char)vertex,
				(vector unsigned char)vertex, pick);
			const vector float whole = vec_ctf(vec_unpackh(shorts), 0);
			/* s / 32767 as the divide rounds it: the product, then what is left over of it (one rounding each) brought in;
			the test compares all 65,536 */
			const vector float near = vec_madd(whole, share, nothing);
			const vector float uv = vec_madd(vec_nmsub(near, most, whole), share, near);

			vec_st(vec_sel(vertex, zero_one, last), 0, out + layout->position);
			vec_st(vec_sel(uv, zero_one, last_two), 0, out + layout->texcoord);
			vec_st(colours, 0, out + layout->colour);
		}
	}
#endif
	for (; index < count; index++, in += 16, out += layout->stride)
		xenon_decal_vertex_plain(out, layout, in, colour, in_order);
}

#endif
