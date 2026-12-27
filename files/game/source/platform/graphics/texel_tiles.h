/*
TEXEL_TILES.H

Halo 360 FPS (2026-12-21): a level of a swizzled texture unpacked to 32-bit pixels a tile of 8x8 texels at a time.

An Xbox texture that is not compressed (lightmaps, bump maps and most small pictures) is unpacked when it first comes into
view. decode_level did it a texel at a time: the texel's place worked out, a switch over every format there is, the colour
put together, 262,144 times for a 512x512 lightmap, while the picture waited: the long pictures that were left once no
texture was read from the drive in a fight (halo_dd26: 57 to 76 ms of drawing where a new part of the level came into view).

A tile of 8x8 texels lies together in the texture (a cache line, for 16-bit texels), so it is taken whole. A texel of one
byte is one entry of a table; of two bytes, an entry for each byte with their bits together, which is the same for every
format whose colours are bits of the texel copied to other places; of four bytes, the word turned round. The tables are filled
by the function that unpacked the texels before (convert_texel), so the pixels are the same bit for bit.
*/
#ifndef __TEXEL_TILES_H
#define __TEXEL_TILES_H

struct texel_tables
{
	unsigned int low[256];     /* by the texel's first byte in memory */
	unsigned int high[256];    /* by its second, for texels of two */
};

#define TEXEL_TILE 8
#define TEXEL_TILES_ACROSS 512     /* 4,096 texels */

#ifdef HALO_XENON
#define TEXEL_AHEAD(address) __asm__ volatile("dcbt 0,%0" : : "r"(address))
#else
#define TEXEL_AHEAD(address) ((void)(address))
#endif

/* `width` and `height` at least a tile, powers of two; `across`: where each tile of a row begins, in texels, by the x bits of
the texture's order; row_starts(y): the same by the y bits. `ored`: put into every pixel of a four-byte texel */
static void texel_tiles_row(
	const unsigned char *source,
	unsigned long bytes,
	const unsigned int *across,
	unsigned int down,
	unsigned long tiles,
	unsigned long width,
	const struct texel_tables *tables,
	unsigned int ored,
	unsigned int *destination)
{
	/* (inside a tile the bits of x and y alternate, x first) */
	static const unsigned char row_offsets[TEXEL_TILE] = { 0, 2, 8, 10, 32, 34, 40, 42 };
	static const unsigned char pair_offsets[TEXEL_TILE / 2] = { 0, 4, 16, 20 };
	unsigned long tile, row, pair;

	for (tile = 0; tile < tiles; tile++)
	{
		const unsigned char *from = source + (across[tile] | down) * bytes;
		unsigned int *to = destination + tile * TEXEL_TILE;

		if (tile + 4 < tiles)
		{
			const unsigned char *next = source + (across[tile + 4] | down) * bytes;

			TEXEL_AHEAD(next);
			if (bytes == 4)
				TEXEL_AHEAD(next + 128);
		}
		for (row = 0; row < TEXEL_TILE; row++, to += width)
		{
			const unsigned char *texels = from + row_offsets[row] * bytes;

			if (!(tile & 3))
				TEXEL_AHEAD(to + 64);
			if (bytes == 2)
			{
				for (pair = 0; pair < TEXEL_TILE / 2; pair++)
				{
					const unsigned char *two = texels + pair_offsets[pair] * 2;

					to[pair * 2] = tables->low[two[0]] | tables->high[two[1]];
					to[pair * 2 + 1] = tables->low[two[2]] | tables->high[two[3]];
				}
			}
			else if (bytes == 1)
			{
				for (pair = 0; pair < TEXEL_TILE / 2; pair++)
				{
					const unsigned char *two = texels + pair_offsets[pair];

					to[pair * 2] = tables->low[two[0]];
					to[pair * 2 + 1] = tables->low[two[1]];
				}
			}
			else
			{
				for (pair = 0; pair < TEXEL_TILE / 2; pair++)
				{
					const unsigned int *two = (const unsigned int *)(texels + pair_offsets[pair] * 4);

#if defined(__BYTE_ORDER__) && __BYTE_ORDER__ == __ORDER_BIG_ENDIAN__
					to[pair * 2] = __builtin_bswap32(two[0]) | ored;
					to[pair * 2 + 1] = __builtin_bswap32(two[1]) | ored;
#else
					to[pair * 2] = two[0] | ored;
					to[pair * 2 + 1] = two[1] | ored;
#endif
				}
			}
		}
	}
}

#endif
