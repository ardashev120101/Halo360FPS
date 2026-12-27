/* Halo 360 FPS: one vertex input of the game's, made into the four floats the console's vertex shaders
read (xenon_d3d.inl, xenon_vertices_convert), apart so that it can be tested on the Mac and on an
emulated PowerPC (against the form before 2026-12-05).

The first form (2026-11-29 to 2026-12-04) chose the input's kind for every vertex, made each number
into a float in a four-float array on the stack and copied the array out: the copy loaded words the
processor had just stored as floats, which it waits for (load-hit-store), and one to three floats
were copied by the C library's memcpy, which goes a byte at a time under 16 bytes. Now (2026-12-05)
the kind is chosen once for all the vertices, the four-float array is gone, and no division is left:
  - floats are copied as words (memcpy of a constant size: word loads and stores, which this
    processor does at any alignment for whole numbers; a float load at an odd address traps);
  - bytes and colours (n/255) and the packed normals' fields (n/1023, n/511) come from tables
    the compiler made with the same division (d3d8_unit_tables.h), copied as words;
  - normalized shorts are n * (1/32767) in double precision, rounded to a float once: always the
    float nearest n/32767, which is what the division gave (n/32767 is never within 2^-40 of a
    point halfway between two floats, the double product is within 2^-52; the test compares all
    65,536). A table of them would take 256 KB.
  - shorts, plain and normalized, still go through memory twice: the integer to a float through the
    stack (as before), and the float result is stored, loaded back as a word and stored to the output
    (stfs, lwz, stw: a store-then-reload is left there; seen in the machine code, reviewer 2026-12-05).
  - floats are copied as words only with the game's -include xenon_builtins.h (HALO_XENON_BUILTINS=on):
    the build is freestanding, and without it every memcpy here is a call (92 in this code).
The results are the first form's, bit for bit (built with the
game's flags). */
#ifndef XENON_VERTEX_CONVERT_H
#define XENON_VERTEX_CONVERT_H

#include <string.h>
#include "platform/graphics/d3d8_unit_tables.h"

/* a packed normal's 11-bit fields over 1023, its 10-bit field over 511 (as signed numbers) */
#define XENON_UNIT_ELEVEN(n) { (float)((n) < 1024 ? (n) : (n) - 2048) / 1023.0f }
#define XENON_UNIT_TEN(n) { (float)((n) < 512 ? (n) : (n) - 1024) / 511.0f }
static const union d3d8_unit xenon_unit_eleven[2048] = { D3D8_UNIT_1024(XENON_UNIT_ELEVEN, 0), D3D8_UNIT_1024(XENON_UNIT_ELEVEN, 1024) };
static const union d3d8_unit xenon_unit_ten[1024] = { D3D8_UNIT_1024(XENON_UNIT_TEN, 0) };

#define XENON_WORD_ZERO 0x00000000u
#define XENON_WORD_ONE 0x3F800000u   /* 1.0f */

static __inline__ void xenon_put_word(unsigned char *out, unsigned int word)
{
	memcpy(out, &word, 4);
}

/* the output's words from `from` on are what an input without them has: 0, 0, 0, 1 */
static __inline__ void xenon_put_rest(unsigned char *out, int from)
{
	int index;

	for (index = from; index < 4; index++)
		xenon_put_word(out + index * 4, index == 3 ? XENON_WORD_ONE : XENON_WORD_ZERO);
}

/* (each helper below is called with a constant count, so that the compiler makes a loop for each) */
static __inline__ void xenon_convert_floats(int floats, const unsigned char *source, unsigned long stride,
	unsigned long count, unsigned char *out, unsigned long out_stride)
{
	unsigned long vertex;

	for (vertex = 0; vertex < count; vertex++, source += stride, out += out_stride)
	{
		memcpy(out, source, (size_t)floats * 4);
		xenon_put_rest(out, floats);
	}
}

static __inline__ void xenon_convert_shorts(int shorts, int normalized, const unsigned char *source, unsigned long stride,
	unsigned long count, unsigned char *out, unsigned long out_stride)
{
	unsigned long vertex;
	int index;

	for (vertex = 0; vertex < count; vertex++, source += stride, out += out_stride)
	{
		for (index = 0; index < shorts; index++)
		{
			short number;
			float value;

			memcpy(&number, source + index * 2, 2);
			if (!normalized)
				value = (float)number;
			else if (number < -32767)
				value = -1.0f;
			else
				value = (float)((double)number * (1.0 / 32767.0));
			memcpy(out + index * 4, &value, 4);
		}
		xenon_put_rest(out, shorts);
	}
}

static __inline__ void xenon_convert_bytes(int bytes, const unsigned char *source, unsigned long stride,
	unsigned long count, unsigned char *out, unsigned long out_stride)
{
	unsigned long vertex;
	int index;

	for (vertex = 0; vertex < count; vertex++, source += stride, out += out_stride)
	{
		for (index = 0; index < bytes; index++)
			xenon_put_word(out + index * 4, d3d8_unit_byte[source[index]].word);
		xenon_put_rest(out, bytes);
	}
}

/* count vertices of one input of the kind `type` (D3DVSDT_*), a vertex every stride bytes from
source, as four floats each into out, a vertex every out_stride bytes */
static void xenon_vertex_convert_input(unsigned int type, const unsigned char *source, unsigned long stride,
	unsigned long count, unsigned char *out, unsigned long out_stride)
{
	unsigned long vertex;

	switch (type)
	{
	case D3DVSDT_FLOAT1: xenon_convert_floats(1, source, stride, count, out, out_stride); break;
	case D3DVSDT_FLOAT2: xenon_convert_floats(2, source, stride, count, out, out_stride); break;
	/* (the homogeneous two floats are three, as before) */
	case D3DVSDT_FLOAT3: case D3DVSDT_FLOAT2H: xenon_convert_floats(3, source, stride, count, out, out_stride); break;
	case D3DVSDT_FLOAT4: xenon_convert_floats(4, source, stride, count, out, out_stride); break;
	case D3DVSDT_SHORT1: xenon_convert_shorts(1, 0, source, stride, count, out, out_stride); break;
	case D3DVSDT_SHORT2: xenon_convert_shorts(2, 0, source, stride, count, out, out_stride); break;
	case D3DVSDT_SHORT3: xenon_convert_shorts(3, 0, source, stride, count, out, out_stride); break;
	case D3DVSDT_SHORT4: xenon_convert_shorts(4, 0, source, stride, count, out, out_stride); break;
	case D3DVSDT_NORMSHORT1: xenon_convert_shorts(1, 1, source, stride, count, out, out_stride); break;
	case D3DVSDT_NORMSHORT2: xenon_convert_shorts(2, 1, source, stride, count, out, out_stride); break;
	case D3DVSDT_NORMSHORT3: xenon_convert_shorts(3, 1, source, stride, count, out, out_stride); break;
	case D3DVSDT_NORMSHORT4: xenon_convert_shorts(4, 1, source, stride, count, out, out_stride); break;
	case D3DVSDT_PBYTE1: xenon_convert_bytes(1, source, stride, count, out, out_stride); break;
	case D3DVSDT_PBYTE2: xenon_convert_bytes(2, source, stride, count, out, out_stride); break;
	case D3DVSDT_PBYTE3: xenon_convert_bytes(3, source, stride, count, out, out_stride); break;
	case D3DVSDT_PBYTE4: xenon_convert_bytes(4, source, stride, count, out, out_stride); break;
	case D3DVSDT_D3DCOLOR:
		for (vertex = 0; vertex < count; vertex++, source += stride, out += out_stride)
		{
			unsigned int color;

			memcpy(&color, source, 4);
			xenon_put_word(out, d3d8_unit_byte[(color >> 16) & 0xff].word);
			xenon_put_word(out + 4, d3d8_unit_byte[(color >> 8) & 0xff].word);
			xenon_put_word(out + 8, d3d8_unit_byte[color & 0xff].word);
			xenon_put_word(out + 12, d3d8_unit_byte[color >> 24].word);
		}
		break;
	case D3DVSDT_NORMPACKED3:
		for (vertex = 0; vertex < count; vertex++, source += stride, out += out_stride)
		{
			unsigned int packed;

			memcpy(&packed, source, 4);
			xenon_put_word(out, xenon_unit_eleven[packed & 0x7ff].word);
			xenon_put_word(out + 4, xenon_unit_eleven[(packed >> 11) & 0x7ff].word);
			xenon_put_word(out + 8, xenon_unit_ten[packed >> 22].word);
			xenon_put_word(out + 12, XENON_WORD_ONE);
		}
		break;
	default:
		/* (a kind not known: 0, 0, 0, 1, as before) */
		for (vertex = 0; vertex < count; vertex++, out += out_stride)
			xenon_put_rest(out, 0);
		break;
	}
}

#endif
