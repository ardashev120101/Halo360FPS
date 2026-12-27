/* xtexture_form.h: a texture as the Xbox's maps store it, put into the form this GPU reads in the memory it was read into
   (2026-12-21).

   Until then every texture was in memory twice: as the map stores it, in the game's texture cache, and as the GPU reads it, made
   by the picture that first showed it. A view of a new place made 20 to 40 of them, 13 to 26 ms in one picture (c40, b40, b30), and their second memory was 25 to 35 MB. Here the thread that
   read a texture leaves it as the GPU reads it, once, and a draw only needs its description.

   The two forms: a compressed texture's blocks are the same (their largest level, when its rows are as far apart as the GPU's,
   does not even move), the smaller levels lie further apart (xtexture.c). The other textures are stored in the Xbox's order, a
   texel's place made of the bits of its x and y taken in turn, and are laid out in rows; their texels stay as they are, 8, 16
   or 32 bits, little-endian as the Xbox wrote them: the GPU knows every one of these formats (until then they were unpacked to
   32 bits, two to four times the memory). Only a texture of a palette becomes 32 bits, as this GPU has none.

   No GPU in it: tested on every texture of the maps against the way they were made before. */
#ifndef XTEXTURE_FORM_H
#define XTEXTURE_FORM_H

#include <stdint.h>
#include <string.h>
#include "xgpu.h"
#include "xtexture.h"

/* the layout it has in the GPU's form; 0: not one this makes */
static int form_layout(const struct xenon_gpu_stored_texture *t, struct xtexture *x)
{
	if (t->kind < 1 || t->kind > 4 || !t->levels || t->levels > XTEXTURE_MAXIMUM_LEVELS || (t->faces != 1 && t->faces != 6) ||
		(t->width & (t->width - 1)) || (t->height & (t->height - 1)))
		return 0;
	/* (one whose shorter side is 16 texels or less has its largest level only on this GPU, as xenon_gpu_texture_native says:
	with smaller ones it stays as stored, or the game could not read those any more, form_texel) */
	if ((t->width <= 16 || t->height <= 16) && t->levels > 1)
		return 0;
	memset(x, 0, sizeof(*x));
	x->format = t->kind == 1 ? XTEXTURE_DXT1 : t->kind == 2 ? XTEXTURE_DXT2_3 : t->kind == 3 ? XTEXTURE_DXT4_5 : t->format;
	x->endian = XTEXTURE_AS_STORED;
	x->swizzle = t->kind == 4 ? t->swizzle : XTEXTURE_SWIZZLE(0, 1, 2, 3);
	x->width = t->width;
	x->height = t->height;
	x->levels = t->levels;
	x->faces = t->faces;
	return xtexture_layout(x);
}

/* bytes in memory, as stored, of a level's row of blocks (compressed) */
static unsigned int form_stored_row(const struct xenon_gpu_stored_texture *t, unsigned int level)
{
	const unsigned int width = t->width >> level ? t->width >> level : 1;

	return (width + 3) / 4 * (t->kind == 1 ? 8 : 16);
}

/* one level's texels out of the Xbox's order into rows. The bits of x and of y, taken in turn from the lowest until the
   shorter side has no more, each count up by themselves: the next x is (x - xs) & xs, with xs the bits x has */
static void form_rows(const struct xenon_gpu_stored_texture *t, unsigned int level, const unsigned char *from, unsigned char *to,
	unsigned int row_bytes, const uint32_t *colours)
{
	const unsigned int width = t->width >> level ? t->width >> level : 1, height = t->height >> level ? t->height >> level : 1;
	unsigned int xs = 0, ys = 0, bit, at = 1, x, y, across, down = 0;

	for (bit = 1; bit < width || bit < height; bit <<= 1)
	{
		if (bit < width)
			xs |= at, at <<= 1;
		if (bit < height)
			ys |= at, at <<= 1;
	}
	for (y = 0; y < height; y++, to += row_bytes, down = (down - ys) & ys)
	{
		across = 0;
		if (colours)
			for (x = 0; x < width; x++, across = (across - xs) & xs)
				((uint32_t *)to)[x] = colours[from[across | down]];
		/* (two texels next to each other are so in the Xbox's order too, x having the lowest bit) */
		else if (width < 2)
			memcpy(to, from + down * t->bytes, t->bytes);
		else if (t->bytes == 1)
			for (x = 0; x < width; x += 2, across = (across - (xs & ~1u)) & (xs & ~1u))
				((uint16_t *)to)[x >> 1] = *(const uint16_t *)(from + (across | down));
		else if (t->bytes == 2)
			for (x = 0; x < width; x += 2, across = (across - (xs & ~1u)) & (xs & ~1u))
				((uint32_t *)to)[x >> 1] = *(const uint32_t *)(from + (across | down) * 2);
		else
			for (x = 0; x < width; x += 2, across = (across - (xs & ~1u)) & (xs & ~1u))
			{
				const uint32_t *two = (const uint32_t *)(from + (across | down) * 4);

				((uint32_t *)to)[x] = two[0];
				((uint32_t *)to)[x + 1] = two[1];
			}
	}
}

/* where a texel, or the block of 4 by 4 it is in, lies once the texture is in the GPU's form in `memory` (its first face):
   the game reads a few of them itself, the lightmap under an object for its light (OpenCE source/bitmaps/bitmaps.c,
   bitmap_2d_get_pixel). A texture of a palette has its colours there, 32 bits */
static const void *form_texel(const struct xtexture *x, const void *memory, unsigned int level, unsigned int across, unsigned int down)
{
	return (const unsigned char *)memory + (x->level[level].in_mips ? x->base_bytes : 0) + x->level[level].offset +
		down / x->block_texels * x->level[level].row_bytes + across / x->block_texels * x->block_bytes;
}

/* memory (on a page of 4 KB, base_bytes + mip_bytes of it) holds the texture as stored, from its start: it is put into the
   GPU's form there. scratch: scratch_bytes of memory for what has to move; 0: they are too few, and nothing was changed */
static int form_place(const struct xenon_gpu_stored_texture *t, const struct xtexture *x, void *memory, void *scratch,
	unsigned int scratch_bytes)
{
	unsigned char *base = memory, *mips = base + x->base_bytes;
	const unsigned int stored = t->face_bytes * t->faces;
	/* (the largest level's blocks are where they belong) */
	const int stays = t->kind < 4 && t->faces == 1 && !t->offset[0] && !x->level[0].offset && x->level[0].row_bytes == form_stored_row(t, 0);
	const unsigned int moved_from = stays ? x->level[0].row_bytes * x->level[0].height_blocks : 0;
	const unsigned char *from = (const unsigned char *)scratch - moved_from;
	unsigned int face, level;

	if (stored > moved_from && stored - moved_from > scratch_bytes)
		return 0;
	if (stored > moved_from)
		memcpy(scratch, base + moved_from, stored - moved_from);
	/* (what no texel is written to is empty, as in memory made for a texture) */
	xtexture_clear(base + moved_from, x->base_bytes + x->mip_bytes - moved_from);
	if (t->kind < 4)
	{
		for (face = 0; face < x->faces; face++)
			for (level = stays; level < x->levels; level++)
				xtexture_copy_level(x, base, mips, level, face, from + face * t->face_bytes + t->offset[level], form_stored_row(t, level));
		return 1;
	}
	{
		uint32_t colours[256];
		unsigned int index;

		/* (in memory as the texels of 32 bits the maps store are: the lowest byte first) */
		for (index = 0; t->palette && index < 256; index++)
		{
			const unsigned int colour = t->palette[index];
			unsigned char *bytes = (unsigned char *)&colours[index];

			bytes[0] = (unsigned char)colour, bytes[1] = (unsigned char)(colour >> 8);
			bytes[2] = (unsigned char)(colour >> 16), bytes[3] = (unsigned char)(colour >> 24);
		}
		for (face = 0; face < x->faces; face++)
			for (level = 0; level < x->levels; level++)
				form_rows(t, level, from + face * t->face_bytes + t->offset[level],
					(x->level[level].in_mips ? mips : base) + x->level[level].offset + face * x->level[level].face_bytes,
					x->level[level].row_bytes, t->palette ? colours : NULL);
	}
	return 1;
}

#endif
