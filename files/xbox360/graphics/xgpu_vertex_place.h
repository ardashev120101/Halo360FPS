/* xgpu_vertex_place.h (Halo 360 FPS, 2026-12-22): a vertex program told to read the game's own vertices, as they lie in memory.

Every vertex program here is compiled for inputs of four floats each, one after another, and the game's vertices were turned
into that form before the GPU read them: for the level's own that is six to eight copies of each vertex, one for each program
that draws it, of 32 to 112 bytes in place of the game's 32 and 8. The copies stay, but each is made when its surfaces first
come into view: 410 of them, 8 MB, in the picture where a room of d20 opened (tick 19596), and 5 to 10 ms in passes that
take a third of one.

The GPU can read the game's form itself: a vertex fetch says where in the vertex its value lies and in which of the GPU's
formats. This file changes a program's vertex fetches so (three words each, xsdk xenos-toolchain/xdis/xenos_ucode.py,
VertexFetchInstruction): the format, the place, the bytes a vertex, which of the draw's two streams, and how the format's
components go to the four the program expects (x, y, z, 1; what the game's form does not have is 0, 0, 0, 1).

A word in memory is the same number to the GPU as to the processor (the fetch constants say so: swapped as 32-bit words). The
formats' components begin at the word's lowest bits, so of two shorts the second in memory is the format's first. A
fraction's smallest number, -1024 of 1023, is -1 to the GPU and -1.001 as this layer converts it; no normal has it.

Arithmetic alone, tested on the Mac: every vertex program of the shader file in xsdk's
simulator on the game's vertices and on the converted ones. */
#ifndef XGPU_VERTEX_PLACE_H
#define XGPU_VERTEX_PLACE_H

#include <stdint.h>

/* where one of a program's 16 inputs is in the game's vertices */
struct xvp_input
{
	unsigned char given;         /* 0: no stream has it */
	unsigned char stream;        /* 0 or 1 */
	unsigned char type;          /* Direct3D 8's number for its form (D3DVSDT_*) */
	unsigned char offset;        /* bytes into the vertex */
};

struct xvp_layout
{
	struct xvp_input input[16];
	unsigned int stride[2];      /* bytes a vertex of each stream, at most 1020 */
};

/* the streams' places among the GPU's vertex fetch constants: 95 as libxenon has it, and the one before */
#define XVP_STREAM_0 95u
#define XVP_STREAM_1 94u

/* the GPU's vertex formats used here */
enum { XVP_8_8_8_8 = 6, XVP_10_11_11 = 16, XVP_16_16 = 25, XVP_16_16_16_16 = 26, XVP_32_FLOAT = 36, XVP_32_32_FLOAT = 37,
	XVP_32_32_32_32_FLOAT = 38, XVP_32_32_32_FLOAT = 57 };
enum { XVP_ZERO = 4, XVP_ONE = 5 };   /* (a component's source in a fetch's swizzle: 0 to 3 the format's, these, 7 none) */

/* how a form of the game's is read: the format, whether signed, whether a fraction, and from which of the format's
components each of x, y, z, w comes. 0: not a form this file knows */
static inline int xvp_form(unsigned int type, unsigned int offset, unsigned int *format, unsigned int *is_signed,
	unsigned int *fraction, unsigned char from[4])
{
	static const struct { unsigned char type, format, is_signed, fraction, from[4]; } forms[] = {
		{ 0x12, XVP_32_FLOAT, 0, 0, { 0, XVP_ZERO, XVP_ZERO, XVP_ONE } },                /* D3DVSDT_FLOAT1 */
		{ 0x22, XVP_32_32_FLOAT, 0, 0, { 0, 1, XVP_ZERO, XVP_ONE } },                    /* D3DVSDT_FLOAT2 */
		{ 0x32, XVP_32_32_32_FLOAT, 0, 0, { 0, 1, 2, XVP_ONE } },                        /* D3DVSDT_FLOAT3 */
		{ 0x42, XVP_32_32_32_32_FLOAT, 0, 0, { 0, 1, 2, 3 } },                           /* D3DVSDT_FLOAT4 */
		{ 0x16, XVP_10_11_11, 1, 1, { 0, 1, 2, XVP_ONE } },                              /* D3DVSDT_NORMPACKED3 */
		{ 0x11, XVP_16_16, 1, 1, { 1, XVP_ZERO, XVP_ZERO, XVP_ONE } },                   /* D3DVSDT_NORMSHORT1 */
		{ 0x21, XVP_16_16, 1, 1, { 1, 0, XVP_ZERO, XVP_ONE } },                          /* D3DVSDT_NORMSHORT2 */
		{ 0x41, XVP_16_16_16_16, 1, 1, { 1, 0, 3, 2 } },                                 /* D3DVSDT_NORMSHORT4 */
		{ 0x15, XVP_16_16, 1, 0, { 1, XVP_ZERO, XVP_ZERO, XVP_ONE } },                   /* D3DVSDT_SHORT1 */
		{ 0x25, XVP_16_16, 1, 0, { 1, 0, XVP_ZERO, XVP_ONE } },                          /* D3DVSDT_SHORT2 */
		{ 0x14, XVP_8_8_8_8, 0, 1, { 3, XVP_ZERO, XVP_ZERO, XVP_ONE } },                 /* D3DVSDT_PBYTE1 */
		{ 0x24, XVP_8_8_8_8, 0, 1, { 3, 2, XVP_ZERO, XVP_ONE } },                        /* D3DVSDT_PBYTE2 */
		{ 0x34, XVP_8_8_8_8, 0, 1, { 3, 2, 1, XVP_ONE } },                               /* D3DVSDT_PBYTE3 */
		{ 0x44, XVP_8_8_8_8, 0, 1, { 3, 2, 1, 0 } },                                     /* D3DVSDT_PBYTE4 */
		{ 0x40, XVP_8_8_8_8, 0, 1, { 2, 1, 0, 3 } } };                                   /* D3DVSDT_D3DCOLOR */
	unsigned int index, part;

	for (index = 0; index < sizeof(forms) / sizeof(forms[0]); index++)
		if (forms[index].type == type)
		{
			/* (the format's words begin on four bytes. A single short may be a word's second: the format's first then;
			anything else that begins inside a word is not read) */
			if ((offset & 3u) && !((offset & 3u) == 2u && (type == 0x11 || type == 0x15)))
				return 0;
			*format = forms[index].format;
			*is_signed = forms[index].is_signed;
			*fraction = forms[index].fraction;
			for (part = 0; part < 4; part++)
				from[part] = forms[index].from[part];
			if (offset & 3u)
				from[0] = 0;
			return 1;
		}
	return 0;
}

/* whether each of the program's inputs (a bit each) can be read where the layout says */
static inline int xvp_can(const struct xvp_layout *layout, unsigned int inputs)
{
	unsigned int location, format, is_signed, fraction;
	unsigned char from[4];

	for (location = 0; location < 16; location++)
	{
		const struct xvp_input *input = &layout->input[location];

		if (!(inputs >> location & 1u))
			continue;
		if (!input->given || input->stream > 1 || (layout->stride[input->stream] & 3u) || !layout->stride[input->stream] ||
			layout->stride[input->stream] > 1020 || !xvp_form(input->type, input->offset, &format, &is_signed, &fraction, from))
			return 0;
	}
	return 1;
}

/* one vertex fetch, as it was compiled for four floats, made to read the input where it is */
static inline void xvp_fetch(uint32_t word[3], const struct xvp_layout *layout, unsigned int location)
{
	const struct xvp_input *input = &layout->input[location];
	const unsigned int slot = input->stream ? XVP_STREAM_1 : XVP_STREAM_0;
	unsigned int format = 0, is_signed = 0, fraction = 0, part, swizzle = 0;
	unsigned char from[4] = { 0, 1, 2, 3 };

	xvp_form(input->type, input->offset, &format, &is_signed, &fraction, from);
	for (part = 0; part < 4; part++)
	{
		const unsigned int wanted = word[1] >> (3u * part) & 7u;

		swizzle |= (wanted < 4u ? from[wanted] : wanted) << (3u * part);
	}
	/* (which fetch constant: a group of three and the one in it. One vertex at a time, as libxenon) */
	word[0] = (word[0] & ~(0x1fu << 20 | 3u << 25 | 7u << 27)) | (slot / 3u) << 20 | (slot % 3u) << 25;
	/* (bit 12 signed, 13 not a fraction, 14 the smallest fraction is -1, 16 the format, 24 no power of two) */
	word[1] = (word[1] & ~(0xfffu | 7u << 12 | 0x3fu << 16 | 0x7fu << 24)) | swizzle | is_signed << 12 | (fraction ? 0u : 1u << 13) |
		format << 16;
	word[2] = (word[2] & 0x80000000u) | layout->stride[input->stream] / 4u | (uint32_t)(input->offset / 4u) << 8;
}

#endif
