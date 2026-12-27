/*
XENON_STORED_TEXTURE.H

Halo 360 FPS, the Xbox 360 build (2026-12-21): the textures of a map put into the GPU's form in the texture cache itself.

A texture is read into the cache by the loader's thread (source/cache/cache_files_windows.c). Before it tells anybody that
the texture is there, it lays the texels out as this GPU reads them, in the same block (xbox360/graphics/
xtexture_form.h, which says why), and marks the texture's Direct3D header: from then on the header's Lock word, which nothing
else uses here, is XENON_TEXTURE_PLACED. The block is asked for with the size that form takes (xenon_stored_texture_bytes).
The drawing layer then only describes the block to the GPU (xbox360/graphics/xenon_d3d.inl).

Who touches a block, and when:
  1. The game's thread takes the block from the cache; what lay there before was last drawn long ago, or the GPU is waited for
     (source/cache/xbox_texture_cache.c). The header is made new, its Lock word 0; the read is asked for.
  2. The loader's thread reads the texture, puts it into the GPU's form and sets the Lock word, then "loaded" (with a barrier).
  3. Whoever sees "loaded" sees the Lock word too, and the block is only read until it is given up.
A texture that stays as the map stores it (one the high-res HUD knows by its pixels, a volume, a linear one, one of 16 texels
or less with smaller levels, one of a format this does not do, all of them until the drawing has started) goes the old way: its
GPU copy is made by its first draw.
*/
#ifndef XENON_STORED_TEXTURE_H
#define XENON_STORED_TEXTURE_H

#define XENON_TEXTURE_PLACED 0x47505546UL   /* "GPUF" */
#define XENON_TEXTURE_IS_PLACED(resource) (((const unsigned long *)(resource))[2] == XENON_TEXTURE_PLACED)

/* xbox360/graphics/xgpu.h, repeated (another compiler's headers) */
struct xenon_gpu_stored_texture
{
	unsigned int kind, bytes, format, swizzle, width, height, levels, faces;
	const unsigned int *palette;
	unsigned int face_bytes, offset[13];
};
unsigned int xenon_gpu_stored_bytes(const struct xenon_gpu_stored_texture *texture);
int xenon_gpu_stored_place(const struct xenon_gpu_stored_texture *texture, void *memory);
int xenon_gpu_texture_placed(int handle, const struct xenon_gpu_stored_texture *texture, void *memory);
const void *xenon_gpu_stored_texel(const struct xenon_gpu_stored_texture *texture, const void *memory, unsigned int level,
	unsigned int across, unsigned int down);
void xenon_gpu_wait_drawn(void);

/* (game/source/platform/graphics/xbox_textures.c) what a texture of the map's is, from its header's Format and Size words; 0: one that stays
as stored. palette: the game's one palette (global_vector_palette) */
int xenon_stored_texture_of(unsigned long format_word, unsigned long size_word, const unsigned long *palette,
	struct xenon_gpu_stored_texture *stored);
/* the memory it needs once in the GPU's form; 0: it stays as stored */
unsigned long xenon_stored_texture_bytes(unsigned long format_word, unsigned long size_word);
/* the loader's thread, the texture read and nobody told: put into the GPU's form and its header marked, or left as it is */
void xenon_stored_texture_place(void *hardware_format);
/* where a texel of a placed texture lies (a compressed one's block of 4 by 4), by its level and its place there; NULL: it is as
the map stores it. The game itself reads the lightmap and the surface under an object, for its light: source/bitmaps/bitmaps.c,
bitmap_2d_get_pixel, the one reader there is besides the high-res HUD */
const void *xenon_stored_texture_texel(const void *hardware_format, unsigned long level, unsigned long across, unsigned long down);

#endif
