/* xtexture: a 2D or cube texture with its mipmaps, laid out in memory the way
   the Xbox 360's GPU reads it, and the six words that describe it to the GPU.
   See xtexture.c. Used by the game's drawing (xgpu.c) and by the test grids. No libxenon calls: plain memory in, plain memory out. */
#ifndef XENON_XTEXTURE_H
#define XENON_XTEXTURE_H

#include <stdint.h>

/* the GPU's format numbers (Xenia, src/xenia/gpu/xenos.h, TextureFormat) */
#define XTEXTURE_8 2
#define XTEXTURE_1_5_5_5 3
#define XTEXTURE_5_6_5 4
#define XTEXTURE_8_8_8_8 6
#define XTEXTURE_8_8 10
#define XTEXTURE_4_4_4_4 15
#define XTEXTURE_DXT1 18
#define XTEXTURE_DXT2_3 19
#define XTEXTURE_DXT4_5 20
/* (2026-12-04, HUD formats: xbox360/graphics/hudformat.h; Xenia's numbers, DXN and DXT5A also xsdk's texture.c) */
#define XTEXTURE_DXN 49
#define XTEXTURE_DXT3A 58
#define XTEXTURE_DXT5A 59
#define XTEXTURE_CTX1 60
#define XTEXTURE_DXT3A_AS_1_1_1_1 61

/* byte order of each texel or block word in memory (Endian) */
#define XTEXTURE_AS_STORED 0
#define XTEXTURE_SWAP_8_IN_16 1
#define XTEXTURE_SWAP_8_IN_32 2

/* which stored component each of red, green, blue, alpha comes from:
   0 to 3 the texel's first to fourth component, 4 zero, 5 one */
#define XTEXTURE_SWIZZLE(r, g, b, a) ((unsigned)(r) | ((unsigned)(g) << 3) | ((unsigned)(b) << 6) | ((unsigned)(a) << 9))

#define XTEXTURE_MAXIMUM_LEVELS 13

struct xtexture
{
	/* what the caller sets */
	unsigned int format, endian, swizzle;
	unsigned int width, height;   /* texels, of the largest level */
	unsigned int levels;          /* 1: no mipmaps */
	unsigned int faces;           /* 1, or 6 for a cube */
	unsigned int tiled;           /* 1: the GPU's own order of texels, as its copies leave it (0: rows) */
	/* what xtexture_layout works out */
	unsigned int block_texels;    /* 1, or 4 for the compressed formats */
	unsigned int block_bytes;
	unsigned int base_bytes, mip_bytes;   /* memory needed, each a multiple of 4096 */
	unsigned int pitch_texels;    /* the largest level's row, for the description */
	struct
	{
		unsigned int in_mips;     /* 0: in the base memory; 1: in the mip memory */
		unsigned int offset;      /* bytes from that memory's start to the level's first face's first row */
		unsigned int row_bytes;   /* bytes from one row of blocks to the next */
		unsigned int face_bytes;  /* bytes from one face to the next */
		unsigned int width_blocks, height_blocks;
	} level[XTEXTURE_MAXIMUM_LEVELS];
};

/* For a test only: other guesses at where the smaller levels of a
   texture go when its largest level is itself 16 texels or less (the first
   run found the largest level but not the smaller ones, 2026-12-01).
   0: as Xenia documents (a packed piece of the mip memory, rows 256 bytes
   apart); 1: the same with rows as far apart as the largest level's;
   2: in the base memory, beside the largest level. */
extern int xtexture_small_guess;

/* fills in the layout from format, width, height, levels and faces; 0 if the
   format is not one it knows */
int xtexture_layout(struct xtexture *texture);
/* copies one face of one level into place: source is rows of blocks, each
   source_row_bytes apart (at least width_blocks * block_bytes) */
void xtexture_copy_level(const struct xtexture *texture, void *base, void *mips, unsigned int level, unsigned int face,
	const void *source, unsigned int source_row_bytes);
/* zeroes, whole cache lines at a time where it can */
void xtexture_clear(void *memory, unsigned int bytes);
/* An experiment (2026-12-22, HALO_XENON_ONE_LEVEL): a texture with smaller levels is read with two of them blended, which the chip does at half speed. 1, 2 or 3:
   it keeps to the nearer one alone while the place between the two is within a sixth, a quarter or three eighths of it. 0: always both, as it has always been. The picture
   changes a little where one level goes over into the next: not on in any build that is played before it has been looked at */
extern unsigned int xtexture_one_level;

/* the six words of the GPU's description (a "fetch constant"). base and mips
   are the memory's physical addresses (multiples of 4096); address_u and
   address_v the GPU's clamp numbers (0 repeat, 1 mirror, 2 clamp to edge);
   filter 0 nearest, 1 linear (between mip levels too). */
void xtexture_describe(const struct xtexture *texture, uint32_t base, uint32_t mips, unsigned int address_u,
	unsigned int address_v, unsigned int filter, uint32_t words[6]);

#endif
