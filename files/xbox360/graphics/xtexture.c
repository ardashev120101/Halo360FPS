/* xtexture: see xtexture.h.

   libxenon's driver makes textures of four plain formats with one level.
   The game needs mipmaps (2026-12-01: a full-screen layer
   of four samples from large textures shrunk without mipmaps costs 40 ms)
   and the compressed formats its maps hold, so the layout and the
   description are worked out here.

   The rules are the GPU's, as Xenia documents them
   (src/xenia/gpu/texture_util.cc, GetGuestTextureLayout and
   GetPackedMipOffset; xenos.h, xe_gpu_texture_fetch_t), for textures that
   are not tiled (tiled ones: the same, without the 256 bytes below):
   - a row of the largest level is a multiple of 32 texels long (the
     description carries that length), and a level takes a multiple of 32
     rows of blocks;
   - the smaller levels are in memory of their own, one after another from
     the first below the largest; each is laid out as if the texture's sides
     were rounded up to powers of two: a row a multiple of 32 blocks and of
     256 bytes, a multiple of 32 rows of blocks, the level (each face of it)
     a multiple of 4096 bytes;
   - once a level's shorter side is 16 texels or less, that level and all
     smaller ones share one such piece of memory (the "packed" levels), each
     at its own place in it (packed_place below). A texture whose largest
     level is already that small has it packed too, in the base memory, and
     its smaller levels packed in the mip memory;
   - a cube's six faces follow one another, each a multiple of 4096 bytes.

   Checked. */
#include <string.h>
#include "xtexture.h"

int xtexture_small_guess;

/* rows of texels and cleared memory go line by line with the lines asked for ahead (2026-12-21): newlib's memcpy waits for
   memory once a line, 0.35 to 0.5 GB/s, where this makes 2.4, and a new texture's
   memory was read before it was cleared. The picture waits for both when a texture first comes into view. */
#define LINE 128u

static void lines_copy(unsigned char *to, const unsigned char *from, unsigned int bytes)
{
	unsigned int at = 0;

#ifdef XENON
	if (!((uint32_t)to & (LINE - 1)) && !((uint32_t)from & 7))
		for (; at + LINE <= bytes; at += LINE)
		{
			__asm__ volatile("dcbt 0,%0" : : "r"(from + at + 16 * LINE));   /* (it never faults) */
			__asm__ volatile(
				"dcbz 0,%1\n\t"
				"lfd 0,0(%0)\n\tlfd 1,8(%0)\n\tlfd 2,16(%0)\n\tlfd 3,24(%0)\n\t"
				"lfd 4,32(%0)\n\tlfd 5,40(%0)\n\tlfd 6,48(%0)\n\tlfd 7,56(%0)\n\t"
				"stfd 0,0(%1)\n\tstfd 1,8(%1)\n\tstfd 2,16(%1)\n\tstfd 3,24(%1)\n\t"
				"stfd 4,32(%1)\n\tstfd 5,40(%1)\n\tstfd 6,48(%1)\n\tstfd 7,56(%1)\n\t"
				"lfd 0,64(%0)\n\tlfd 1,72(%0)\n\tlfd 2,80(%0)\n\tlfd 3,88(%0)\n\t"
				"lfd 4,96(%0)\n\tlfd 5,104(%0)\n\tlfd 6,112(%0)\n\tlfd 7,120(%0)\n\t"
				"stfd 0,64(%1)\n\tstfd 1,72(%1)\n\tstfd 2,80(%1)\n\tstfd 3,88(%1)\n\t"
				"stfd 4,96(%1)\n\tstfd 5,104(%1)\n\tstfd 6,112(%1)\n\tstfd 7,120(%1)\n\t"
				: : "b"(from + at), "b"(to + at) : "fr0", "fr1", "fr2", "fr3", "fr4", "fr5", "fr6", "fr7", "memory");
		}
#endif
	if (at < bytes)
		memcpy(to + at, from + at, bytes - at);
}

void xtexture_clear(void *memory, unsigned int bytes)
{
	unsigned int at = 0;

#ifdef XENON
	if (!((uint32_t)memory & (LINE - 1)))
		for (; at + LINE <= bytes; at += LINE)
			__asm__ volatile("dcbz 0,%0" : : "r"((unsigned char *)memory + at) : "memory");
#endif
	if (at < bytes)
		memset((unsigned char *)memory + at, 0, bytes - at);
}

static unsigned int log2_ceiling(unsigned int value)
{
	unsigned int result = 0;

	while ((1u << result) < value)
		result++;
	return result;
}

static unsigned int align(unsigned int value, unsigned int to)
{
	return (value + to - 1) / to * to;
}

/* where a packed level sits in its shared memory, in texels across and down
   (GetPackedMipOffset); 0 if this level is not a packed one */
static int packed_place(unsigned int width, unsigned int height, unsigned int level, unsigned int *across, unsigned int *down)
{
	unsigned int log2_width = log2_ceiling(width), log2_height = log2_ceiling(height);
	unsigned int log2_size = log2_width < log2_height ? log2_width : log2_height;
	unsigned int first_packed, packed;

	*across = *down = 0;
	if (log2_size > 4 + level)
		return 0;
	first_packed = log2_size > 4 ? log2_size - 4 : 0;
	packed = level - first_packed;
	if (packed < 3)
	{
		if (log2_width > log2_height)
			*down = 16u >> packed;
		else
			*across = 16u >> packed;
	}
	else if (log2_width > log2_height)
		*across = (1u << (log2_width - first_packed)) >> (packed - 2);
	else
		*down = (1u << (log2_height - first_packed)) >> (packed - 2);
	return 1;
}

int xtexture_layout(struct xtexture *texture)
{
	unsigned int level, first_packed, log2_width, log2_height, log2_size, mip_offset = 0;

	switch (texture->format)
	{
	case XTEXTURE_8: texture->block_texels = 1; texture->block_bytes = 1; break;
	case XTEXTURE_1_5_5_5: case XTEXTURE_5_6_5: case XTEXTURE_8_8: case XTEXTURE_4_4_4_4:
		texture->block_texels = 1; texture->block_bytes = 2; break;
	case XTEXTURE_8_8_8_8: texture->block_texels = 1; texture->block_bytes = 4; break;
	case XTEXTURE_DXT1: case XTEXTURE_DXT3A: case XTEXTURE_DXT5A: case XTEXTURE_CTX1: case XTEXTURE_DXT3A_AS_1_1_1_1:
		texture->block_texels = 4; texture->block_bytes = 8; break;
	case XTEXTURE_DXT2_3: case XTEXTURE_DXT4_5: case XTEXTURE_DXN: texture->block_texels = 4; texture->block_bytes = 16; break;
	default: return 0;
	}
	if (!texture->width || !texture->height || texture->width > 4096 || texture->height > 4096)
		return 0;
	if (texture->faces != 6)
		texture->faces = 1;
	if (texture->levels < 1)
		texture->levels = 1;
	log2_width = log2_ceiling(texture->width);
	log2_height = log2_ceiling(texture->height);
	log2_size = log2_width < log2_height ? log2_width : log2_height;
	if (texture->levels > (log2_width > log2_height ? log2_width : log2_height) + 1)
		texture->levels = (log2_width > log2_height ? log2_width : log2_height) + 1;
	if (texture->levels > XTEXTURE_MAXIMUM_LEVELS)
		texture->levels = XTEXTURE_MAXIMUM_LEVELS;
	first_packed = log2_size > 4 ? log2_size - 4 : 0;
	memset(texture->level, 0, sizeof(texture->level));

	/* the largest level */
	texture->pitch_texels = align(texture->width, 32);
	texture->level[0].width_blocks = align(texture->width, texture->block_texels) / texture->block_texels;
	texture->level[0].height_blocks = align(texture->height, texture->block_texels) / texture->block_texels;
	texture->level[0].row_bytes = texture->pitch_texels / texture->block_texels * texture->block_bytes;
	texture->level[0].face_bytes = align(texture->level[0].row_bytes * align(texture->level[0].height_blocks, 32), 4096);
	if (first_packed == 0)
	{
		unsigned int across, down;

		packed_place(texture->width, texture->height, 0, &across, &down);
		texture->level[0].offset = down / texture->block_texels * texture->level[0].row_bytes +
			across / texture->block_texels * texture->block_bytes;
	}
	texture->base_bytes = texture->level[0].face_bytes * texture->faces;

	/* the smaller ones. Levels from first_packed on (from 1, when the largest
	is itself a packed one) share one piece of the mip memory, laid out as
	level first_packed would be. */
	{
		unsigned int packed_start = 0;

		for (level = 1; level < texture->levels; level++)
		{
			unsigned int shift = level < first_packed ? level : first_packed;
			unsigned int row_texels = (1u << log2_width) >> shift, rows_texels = (1u << log2_height) >> shift;
			unsigned int row_blocks, block_rows, across, down;

			if (!row_texels) row_texels = 1;
			if (!rows_texels) rows_texels = 1;
			row_blocks = align(align(row_texels, texture->block_texels) / texture->block_texels, 32);
			block_rows = align(align(rows_texels, texture->block_texels) / texture->block_texels, 32);
			texture->level[level].in_mips = 1;
			/* (the 256 is the plain rows' rule only: the drawing test's fourth level was looked for 4096 bytes
			before the place this rule gave it, 2026-12-03) */
			texture->level[level].row_bytes = align(row_blocks * texture->block_bytes, texture->tiled ? 1 : 256);
			texture->level[level].face_bytes = align(texture->level[level].row_bytes * block_rows, 4096);
			texture->level[level].width_blocks = align((texture->width >> level) ? (texture->width >> level) : 1,
				texture->block_texels) / texture->block_texels;
			texture->level[level].height_blocks = align((texture->height >> level) ? (texture->height >> level) : 1,
				texture->block_texels) / texture->block_texels;
			if (level < first_packed)
			{
				texture->level[level].offset = mip_offset;
				mip_offset += texture->level[level].face_bytes * texture->faces;
				continue;
			}
			if (level == first_packed || (first_packed == 0 && level == 1))
			{
				packed_start = mip_offset;
				mip_offset += texture->level[level].face_bytes * texture->faces;
			}
			packed_place(texture->width, texture->height, level, &across, &down);
			texture->level[level].offset = packed_start + down / texture->block_texels * texture->level[level].row_bytes +
				across / texture->block_texels * texture->block_bytes;
			/* (the test's other guesses for a texture whose largest level is packed: see xtexture.h) */
			if (first_packed == 0 && xtexture_small_guess)
			{
				texture->level[level].row_bytes = texture->level[0].row_bytes;
				texture->level[level].offset = (xtexture_small_guess == 2 ? 0 : packed_start) +
					down / texture->block_texels * texture->level[level].row_bytes +
					across / texture->block_texels * texture->block_bytes;
				if (xtexture_small_guess == 2)
					texture->level[level].in_mips = 0;
			}
		}
	}
	texture->mip_bytes = mip_offset;
	return 1;
}

void xtexture_copy_level(const struct xtexture *texture, void *base, void *mips, unsigned int level, unsigned int face,
	const void *source, unsigned int source_row_bytes)
{
	unsigned char *to = (unsigned char *)(texture->level[level].in_mips ? mips : base) + texture->level[level].offset +
		face * texture->level[level].face_bytes;
	const unsigned char *from = source;
	unsigned int row, bytes = texture->level[level].width_blocks * texture->block_bytes;

	for (row = 0; row < texture->level[level].height_blocks; row++)
		lines_copy(to + row * texture->level[level].row_bytes, from + row * source_row_bytes, bytes);
}

void xtexture_describe(const struct xtexture *texture, uint32_t base, uint32_t mips, unsigned int address_u,
	unsigned int address_v, unsigned int filter, uint32_t words[6])
{
	unsigned int mip_filter = texture->levels > 1 ? (filter ? 1u : 0u) : 2u;   /* (2: the largest level only) */

	/* type 2 (a texture), the two clamp numbers, the row's length in units of 32 texels; bit 31: tiled */
	words[0] = 2u | (address_u << 10) | (address_v << 13) | (2u << 16) | ((texture->pitch_texels / 32) << 22) |
		(texture->tiled ? 0x80000000u : 0u);
	words[1] = texture->format | (texture->endian << 6) | (base & 0xFFFFF000u);
	words[2] = (texture->width - 1) | ((texture->height - 1) << 13);
	/* values as fractions; the component order; magnify, minify and mip filters */
	words[3] = (texture->swizzle << 1) | ((filter ? 1u : 0u) << 19) | ((filter ? 1u : 0u) << 21) | (mip_filter << 23);
	/* the smallest and largest level numbers to use */
	words[4] = ((texture->levels - 1) << 6);
	/* 2D or cube; small levels packed; where the smaller levels are */
	words[5] = ((texture->faces == 6 ? 3u : 1u) << 9) | (1u << 11) | (texture->levels > 1 ? (mips & 0xFFFFF000u) : 0u) |
		0u;
}
