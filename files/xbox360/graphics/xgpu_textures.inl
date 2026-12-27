/* xgpu_textures.inl: textures: made, freed, native, rows, the HUD's, volume and cube.
   Part of xbox360/graphics/xgpu.c, which #includes it at its end: not compiled on its own. One translation unit,
   so the layer's file-scope variables stay static and GCC addresses them as before;
   they, the types and the #defines are in xgpu.c. */

/* a handle for a new texture: one given back, else the next; 0 when there are none */
static __attribute__((noinline)) int texture_handle_new(void)
{
	int handle;

	if (free_handle_count)
		handle = free_handles[--free_handle_count];
	else if (texture_count == MAXIMUM_TEXTURES)
		handle = 0;
	else
		handle = (int)++texture_count;
	return handle;
}

static int texture_handle_left(void)
{
	return free_handle_count || texture_count < MAXIMUM_TEXTURES;
}

/* A texture is given up: its memory is freed and its handle may be handed out again. Until
   2026-12-02 nothing was ever given up: the copy of every texture the game had drawn stayed, and a
   long scene filled the program's memory (the console then could not even take the next program). */
void xenon_gpu_texture_free(int handle)
{
	unsigned int stage;

	if (!xenon_gpu_ready() || handle < 1 || handle > (int)texture_count)
		return;
	if (!natives[handle - 1] && !textures[handle - 1])
		return;
	if (direct_on)
	{
		/* (xgpu_direct.inl: the memory goes back to the heap once the GPU is past it; the handle is free at once, as
		what was recorded holds the texture's description, not its handle) */
		struct native_texture *native = natives[handle - 1];
		struct XenosSurface *surface = textures[handle - 1];

		if (native)
		{
			if (!native->placed)
			{
				texture_bytes -= native->layout.base_bytes + native->layout.mip_bytes;
				direct_retire(native->base);
				direct_retire(native->mips);
			}
			free(native);
		}
		else
		{
			texture_bytes -= texture_is_cube[handle - 1] ?
				((((unsigned int)surface->wpitch * (unsigned int)surface->hpitch) + 4095) & ~4095u) * 6 :
				(unsigned int)(surface->wpitch * surface->hpitch);
			direct_retire(surface->base);
			free(surface);
		}
		natives[handle - 1] = NULL;
		textures[handle - 1] = NULL;
		texture_is_cube[handle - 1] = 0;
		direct.texture_serial++;
		free_handles[free_handle_count++] = handle;
		statistics.textures_freed++;
		return;
	}
	job_wait();
	gpu_finish_frame();   /* (the GPU may be reading it) */
	flush_deferred();     /* (noted draws must see the textures as they were) */
	gpu_finish_frame();
	if (natives[handle - 1])
	{
		struct native_texture *native = natives[handle - 1];

		texture_bytes -= native->layout.base_bytes + native->layout.mip_bytes;
		free(native->base);
		free(native->mips);
		free(native);
		natives[handle - 1] = NULL;
	}
	else if (texture_is_cube[handle - 1])
	{
		struct XenosSurface *surface = textures[handle - 1];
		unsigned int pitch = (unsigned int)surface->wpitch, rows = (unsigned int)surface->hpitch;

		texture_bytes -= ((pitch * rows + 4095) & ~4095u) * 6;
		free(surface->base);
		free(surface);
		textures[handle - 1] = NULL;
	}
	else
	{
		struct XenosSurface *surface = textures[handle - 1];

		texture_bytes -= (unsigned int)(surface->wpitch * surface->hpitch);
		Xe_DestroyTexture(xe, surface);
		textures[handle - 1] = NULL;
	}
	texture_is_cube[handle - 1] = 0;
	/* (libxenon remembers the texture last set at each stage) */
	for (stage = 0; stage < 4; stage++)
		Xe_SetTexture(xe, (int)stage, NULL);
	free_handles[free_handle_count++] = handle;
	statistics.textures_freed++;
}

/* before a texture's memory is written. handle 0: a new one. With direct draws nothing waits: one written again gets new
   memory (direct_renew) */
static void texture_write_begin(int handle)
{
	if (direct_on)
		return;
	job_wait();
	if (handle)
		gpu_finish_frame();   /* (written again where the GPU may be reading) */
	else
		gpu_before_frame_write();
	flush_deferred();   /* (noted draws must see the textures as they were) */
}

int xenon_gpu_texture(int handle, unsigned int width, unsigned int height, const unsigned long *argb)
{
	struct XenosSurface *surface;
	const int again = handle != 0;
	unsigned int y;

	if (!xenon_gpu_ready())
		return 0;
	texture_write_begin(handle);
	if (!handle)
	{
		if (!texture_handle_left())
			return 0;
		/* (libxenon ends the program when it has no memory: asked first) */
		{
			void *probe = memalign(4096, (size_t)((width * 4 + 127) & ~127u) * ((height + 31) & ~31u) + 65536);

			if (!probe)
			{
				statistics.textures_refused++;
				return 0;
			}
			free(probe);
		}
		surface = Xe_CreateTexture(xe, width, height, 1, XE_FMT_8888 | XE_FMT_ARGB, 0);
		if (!surface)
			return 0;
		handle = texture_handle_new();
		textures[handle - 1] = surface;
		natives[handle - 1] = NULL;
		texture_is_cube[handle - 1] = 0;
		texture_bytes += (unsigned int)(surface->wpitch * surface->hpitch);
	}
	surface = textures[handle - 1];
	if (!surface || texture_is_cube[handle - 1] || (unsigned int)surface->width != width || (unsigned int)surface->height != height)
		return 0;
	if (direct_on && again)
	{
		if (!direct_renew(&surface->base, (unsigned int)(surface->wpitch * surface->hpitch), 0))
			return 0;
		surface->ptr = chip_address(surface->base);
	}
	{
		unsigned char *base = Xe_Surface_LockRect(recorder_xe(), surface, 0, 0, 0, 0, XE_LOCK_WRITE);
		unsigned int across = 0, down = 0;

		/* A texture whose shorter side is 16 texels or less does not start at
		   the corner of its memory. libxenon describes every texture to the GPU
		   as having "packed" small levels (the 0x800 bit of the sixth word,
		   TEXTURE_FETCH in its xe.c), and the GPU then looks for such a texture
		   16 texels in, inside one 32x32 tile: 16 across when it is square or
		   taller than wide, 16 down when it is wider than tall (Xenia,
		   src/xenia/gpu/texture_util.cc, GetPackedMipOffset, level 0).
		   Found 2026-11-30: the walls' 4x4 detail textures were read from
		   memory nothing had written, a different colour from run to run. */
		if (width <= 16 || height <= 16)
		{
			if (width > height)
				down = 16;
			else
				across = 16;
			memset(base, 0, (size_t)surface->wpitch * (size_t)surface->hpitch);
		}
		for (y = 0; y < height; y++)
			memcpy(base + (size_t)(y + down) * (size_t)surface->wpitch + (size_t)across * 4, argb + (size_t)y * width,
				(size_t)width * 4);
		Xe_Surface_Unlock(recorder_xe(), surface);
	}
	if (direct_on)
		direct_changed(surface->base, (unsigned int)(surface->wpitch * surface->hpitch));
	statistics.texture_uploads++;
	return handle;
}

static void texture_memory_changed(void *start, unsigned int bytes)
{
	char *at;

	if (!bytes)
		return;
	if (direct_on)
	{
		direct_changed(start, bytes);
		return;
	}
	for (at = start; at < (char *)start + bytes; at += 32)
		__asm__ volatile("dcbst 0, %0" : : "r"(at));
	__asm__ volatile("sync");
	/* (as libxenon's unlock does for its own buffers. UNPROVEN on the console:
	   the test build that first made this call, is the one
	   after which the console went quiet, 2026-12-01 00:11.) */
	Xe_pInvalidateGpuCache(xe, (int)chip_address(start), (int)((bytes + 4095) & ~4095u));
	MARK_COUNT(16);
}

int xenon_gpu_texture_native(int handle, const struct xenon_gpu_native_texture *texture)
{
	struct native_texture *native;
	unsigned int level, face;
	const int again = handle != 0;

	if (!xenon_gpu_ready())
		return 0;
	texture_write_begin(handle);
	if (!handle)
	{
		if (!texture_handle_left())
			return 0;
		native = calloc(1, sizeof(*native));
		if (!native)
			return 0;
		native->layout.format = texture->kind == 1 ? XTEXTURE_DXT1 : texture->kind == 2 ? XTEXTURE_DXT2_3 :
			texture->kind == 3 ? XTEXTURE_DXT4_5 : texture->kind == 4 ? texture->format : XTEXTURE_8_8_8_8;
		/* (decoded pixels are this processor's 32-bit words; the maps' blocks are as stored) */
		native->layout.endian = texture->kind == 4 ? texture->endian : texture->kind ? XTEXTURE_AS_STORED : XTEXTURE_SWAP_8_IN_32;
		native->layout.swizzle = texture->kind == 4 ? texture->swizzle : texture->kind ? XTEXTURE_SWIZZLE(0, 1, 2, 3) :
			XTEXTURE_SWIZZLE(2, 1, 0, 3);
		native->layout.width = texture->width;
		native->layout.height = texture->height;
		native->layout.levels = texture->levels;
		/* A texture whose shorter side is 16 texels or less is given its largest
		   level only. The mip test's first run (2026-12-01)
		   found such a texture's largest level where Xenia's source says it is
		   but not its smaller ones, and a smaller level read from the wrong
		   place is a wrong colour in the distance; without them the GPU shrinks
		   the largest level itself, which for 16 texels costs nothing. To be
		   taken out when the test finds the smaller levels. */
		if (texture->width <= 16 || texture->height <= 16)
			native->layout.levels = 1;
		native->layout.faces = texture->faces;
		if (!xtexture_layout(&native->layout))
		{
			free(native);
			return 0;
		}
		native->base = memalign(4096, native->layout.base_bytes);
		native->mips = native->layout.mip_bytes ? memalign(4096, native->layout.mip_bytes) : NULL;
		if (!native->base || (native->layout.mip_bytes && !native->mips))
		{
			free(native->base);
			free(native->mips);
			free(native);
			statistics.textures_refused++;
			return 0;
		}
		xtexture_clear(native->base, native->layout.base_bytes);
		if (native->mips)
			xtexture_clear(native->mips, native->layout.mip_bytes);
		handle = texture_handle_new();
		natives[handle - 1] = native;
		textures[handle - 1] = NULL;
		texture_is_cube[handle - 1] = native->layout.faces == 6;
		texture_bytes += native->layout.base_bytes + native->layout.mip_bytes;
	}
	native = natives[handle - 1];
	if (!native || native->layout.width != texture->width || native->layout.height != texture->height)
		return 0;
	if (direct_on && again)
	{
		int keep = 0;

		/* (a level that is not given stays as it is) */
		for (face = 0; face < native->layout.faces; face++)
			for (level = 0; level < native->layout.levels; level++)
				keep |= !texture->data[face][level];
		if (!direct_renew(&native->base, native->layout.base_bytes, keep) ||
			!direct_renew(&native->mips, native->layout.mip_bytes, keep))
			return 0;
	}
	for (face = 0; face < native->layout.faces; face++)
		for (level = 0; level < native->layout.levels; level++)
			if (texture->data[face][level])
				xtexture_copy_level(&native->layout, native->base, native->mips, level, face, texture->data[face][level],
					texture->row_bytes[level]);
	texture_memory_changed(native->base, native->layout.base_bytes);
	texture_memory_changed(native->mips, native->layout.mip_bytes);
	statistics.texture_uploads++;
	return handle;
}

/* ---------- textures put into the GPU's form where they were read (xgpu.h) */

#include "xtexture_form.h"

unsigned int xenon_gpu_stored_bytes(const struct xenon_gpu_stored_texture *texture)
{
	struct xtexture layout;

	return form_layout(texture, &layout) ? layout.base_bytes + layout.mip_bytes : 0;
}

/* (what has to move of the largest texture the levels have, c10's lightmaps of 1024 by 1024 texels of 16 bits; a larger one
   stays as stored) */
#define FORM_SCRATCH_BYTES (2u * 1024u * 1024u)

int xenon_gpu_stored_place(const struct xenon_gpu_stored_texture *texture, void *memory)
{
	static void *scratch;
	struct xtexture layout;

	/* (not before the drawing has started: the reader's thread must not start it) */
	if (state <= 0 || !direct_on || ((uint32_t)memory & 4095u) || !form_layout(texture, &layout))
		return 0;
	if (!scratch)
		scratch = memalign(128, FORM_SCRATCH_BYTES);
	if (!scratch || !form_place(texture, &layout, memory, scratch, FORM_SCRATCH_BYTES))
		return 0;
	texture_memory_changed(memory, layout.base_bytes + layout.mip_bytes);
	return 1;
}

const void *xenon_gpu_stored_texel(const struct xenon_gpu_stored_texture *texture, const void *memory, unsigned int level,
	unsigned int across, unsigned int down)
{
	struct xtexture layout;

	return form_layout(texture, &layout) && level < layout.levels ? form_texel(&layout, memory, level, across, down) : NULL;
}

int xenon_gpu_texture_placed(int handle, const struct xenon_gpu_stored_texture *texture, void *memory)
{
	struct native_texture *native;

	if (!xenon_gpu_ready() || !direct_on)
		return 0;
	if (handle)
		xenon_gpu_texture_free(handle);
	native = calloc(1, sizeof(*native));
	if (!native || !texture_handle_left() || !form_layout(texture, &native->layout))
	{
		free(native);
		return 0;
	}
	native->placed = 1;
	native->base = memory;
	native->mips = native->layout.mip_bytes ? (char *)memory + native->layout.base_bytes : NULL;
	handle = texture_handle_new();
	natives[handle - 1] = native;
	textures[handle - 1] = NULL;
	texture_is_cube[handle - 1] = native->layout.faces == 6;
	return handle;
}

void xenon_gpu_wait_drawn(void)
{
	const uint64_t before = mftb();

	if (state <= 0 || !direct_on)
		return;
	for (direct_look(); direct.words.finished != direct.words.ended; direct_look())
	{
		if (tb_diff_msec(mftb(), before) >= 1000)
		{
			printf("xgpu: the GPU has not finished frame %u of %u in a second: a texture's memory is written under it\n",
				(unsigned int)direct.words.finished, (unsigned int)direct.words.ended);
			return;
		}
		wait_turn();
	}
	waited_since(before);
}

/* (2026-12-05) rows top to bottom (not included) of the largest level of a texture made by
   xenon_gpu_texture_native in rows (not tiled), of one face and one texel a block, copied again from
   source (its rows row_bytes apart): the high-res text's glyph atlas (OpenCE xenon_d3d.inl,
   xenon_text_atlas), whose new glyphs go into rows that no draw already handed over reads, so nothing
   waits for the GPU or for the frame's other thread. The handle, or 0 if it is not such a texture. */
int xenon_gpu_texture_rows(int handle, unsigned int top, unsigned int bottom, const void *source, unsigned int row_bytes)
{
	struct native_texture *native;
	unsigned char *level;
	unsigned int row, bytes, pitch;
	uint32_t first, last;

	if (!xenon_gpu_ready() || handle < 1 || handle > (int)texture_count || !natives[handle - 1])
		return 0;
	native = natives[handle - 1];
	if (native->layout.tiled || native->layout.faces != 1 || native->layout.block_texels != 1 || native->layout.level[0].in_mips)
		return 0;
	if (bottom > native->layout.height)
		bottom = native->layout.height;
	if (top >= bottom)
		return handle;
	level = (unsigned char *)native->base + native->layout.level[0].offset;
	pitch = native->layout.level[0].row_bytes;
	bytes = native->layout.level[0].width_blocks * native->layout.block_bytes;
	for (row = top; row < bottom; row++)
		memcpy(level + row * pitch, (const unsigned char *)source + row * row_bytes, bytes);
	/* (from the page the first row is in to the end of the page of the last) */
	first = (uint32_t)(level + top * pitch) & ~4095u;
	last = ((uint32_t)(level + bottom * pitch) + 4095u) & ~4095u;
	texture_memory_changed((void *)first, last - first);
	statistics.texture_uploads++;
	return handle;
}

static void hud_formats_get(void)
{
	const char *setting = getenv("HALO_XENON_HUD_FORMAT");
	char name[16];
	unsigned int length;

	hud_formats_read = 1;
	if (!setting)
		setting = "dxt5a,dxn,dxt5";
	else if (!strcmp(setting, "none"))
		setting = "";
	while (setting && *setting && hud_format_count < 4)
	{
		for (length = 0; setting[length] && setting[length] != ',' && length < sizeof(name) - 1; length++)
			name[length] = setting[length];
		name[length] = 0;
		if (hudfmt_find(name) < HUDFMT_COUNT)
			hud_formats[hud_format_count++] = hudfmt_find(name);
		else
			printf("xgpu: HALO_XENON_HUD_FORMAT: no format %s\n", name);
		setting += length;
		if (*setting == ',')
			setting++;
	}
	if (hud_format_count)
	{
		unsigned int index;

		printf("xgpu: high-res HUD sheets in");
		for (index = 0; index < hud_format_count; index++)
			printf(" %s", hudfmt_names[hud_formats[index]]);
		printf(" where their channels allow (HALO_XENON_HUD_FORMAT%s; none keeps them 32-bit)\n",
			getenv("HALO_XENON_HUD_FORMAT") ? "" : " unset: the default");
	}
	else
		printf("xgpu: high-res HUD sheets 32-bit (HALO_XENON_HUD_FORMAT=none)\n");
}

/* what a sheet's channels hold: 0 (G) all four are equal, 1 (W) white where it is seen at all, 2 (LA) grey and an alpha of its own,
   3 (C) colour */
static unsigned int hud_sheet_class(const uint32_t *top, unsigned int texels)
{
	unsigned int g = 1, w = 1, la = 1, index;

	for (index = 0; index < texels; index++)
	{
		uint32_t word = top[index];
		unsigned int a = word >> 24, r = (word >> 16) & 255, gr = (word >> 8) & 255, b = word & 255;

		if (r != gr || gr != b)
		{
			g = 0;
			if (a)
				la = 0;
		}
		if (r != a)
			g = 0;
		if (a && (r != 255 || gr != 255 || b != 255))
			w = 0;
	}
	return g ? 0 : w ? 1 : la ? 2 : 3;
}

/* the first of the formats asked for that keeps the channels of such a sheet; the meters stay 32-bit */
static void hud_class_form(unsigned int klass, int meters, struct xenon_gpu_hud_form *form)
{
	unsigned int need = klass < 2 ? 1 : klass == 2 ? 2 : 4, format = HUDFMT_ARGB8888, index;

	if (!hud_formats_read)
		hud_formats_get();
	if (!meters)
		for (index = 0; index < hud_format_count; index++)
			if (hudfmt_channels[hud_formats[index]] >= need)
			{
				format = hud_formats[index];
				break;
			}
	form->encoder = format;
	form->format = format == HUDFMT_ARGB8888 ? 0 : hudfmt_gpu_format[format];
	form->block_texels = hudfmt_block_texels[format];
	form->block_bytes = hudfmt_block_bytes[format];
	/* (which channel the shader gets in red, green, blue and alpha: xtexture.h) */
	if (!form->format)
		form->swizzle = 0;
	else if (hudfmt_channels[format] == 1)
		form->swizzle = klass == 1 ? XTEXTURE_SWIZZLE(5, 5, 5, 0) : XTEXTURE_SWIZZLE(0, 0, 0, 0);
	else if (hudfmt_channels[format] == 2)
		form->swizzle = XTEXTURE_SWIZZLE(0, 0, 0, 1);
	else if (format == HUDFMT_RGB565)
		form->swizzle = XTEXTURE_SWIZZLE(2, 1, 0, 5);
	else if (format == HUDFMT_ARGB4444 || format == HUDFMT_ARGB1555)
		form->swizzle = XTEXTURE_SWIZZLE(2, 1, 0, 3);
	else
		form->swizzle = XTEXTURE_SWIZZLE(0, 1, 2, 3);
}

void xenon_gpu_hud_form(const unsigned long *top, unsigned int width, unsigned int height, int meters, struct xenon_gpu_hud_form *form)
{
	hud_class_form(meters ? 3 : hud_sheet_class((const uint32_t *)top, width * height), meters, form);
}

unsigned long xenon_gpu_hud_encode(const struct xenon_gpu_hud_form *form, const unsigned long *words, unsigned int width,
	unsigned int rows, void *out)
{
	return hudfmt_encode(form->encoder, (const uint32_t *)words, width, rows, out);
}

int xenon_gpu_texture_hud(int handle, const struct xenon_gpu_native_texture *texture, int meters)
{
	static const char *const class_names[4] = { "G", "W", "LA", "C" };
	struct xenon_gpu_hud_form form;
	unsigned int klass, level;
	struct xenon_gpu_native_texture given;
	unsigned char *encoded[13];
	unsigned long bytes = 0;
	uint64_t started = mftb();

	if (!hud_formats_read)
		hud_formats_get();
	if (!hud_format_count || texture->kind != 0 || texture->faces != 1)
		return xenon_gpu_texture_native(handle, texture);
	klass = hud_sheet_class(texture->data[0][0], texture->width * texture->height);
	hud_class_form(klass, meters, &form);
	if (!form.format)
	{
		handle = xenon_gpu_texture_native(handle, texture);
		printf("xgpu: hud sheet %ux%u, %u levels, class %s: argb8888%s, %u bytes on the GPU\n", texture->width, texture->height,
			texture->levels, class_names[klass], meters ? " (meters)" : "",
			handle && natives[handle - 1] ? natives[handle - 1]->layout.base_bytes + natives[handle - 1]->layout.mip_bytes : 0u);
		return handle;
	}
	memset(&given, 0, sizeof(given));
	memset(encoded, 0, sizeof(encoded));
	given.kind = 4;
	given.width = texture->width;
	given.height = texture->height;
	given.faces = 1;
	given.levels = texture->levels;
	given.format = form.format;
	given.endian = XTEXTURE_AS_STORED;
	given.swizzle = form.swizzle;
	for (level = 0; level < given.levels; level++)
	{
		unsigned int lw = texture->width >> level ? texture->width >> level : 1;
		unsigned int lh = texture->height >> level ? texture->height >> level : 1;

		encoded[level] = malloc(hudfmt_level_bytes(form.encoder, lw, lh) + 16);
		if (!encoded[level])
		{
			given.levels = level;
			break;
		}
		bytes += hudfmt_encode(form.encoder, texture->data[0][level], lw, lh, encoded[level]);
		given.data[0][level] = encoded[level];
		given.row_bytes[level] = (lw + form.block_texels - 1) / form.block_texels * form.block_bytes;
	}
	handle = given.levels ? xenon_gpu_texture_native(handle, &given) : 0;
	for (level = 0; level < 13; level++)
		free(encoded[level]);
	printf("xgpu: hud sheet %ux%u, %u levels, class %s: %s, %u bytes on the GPU (%lu of levels), encoded and handed over in %lu us%s\n",
		texture->width, texture->height, given.levels, class_names[klass], hudfmt_names[form.encoder],
		handle && natives[handle - 1] ? natives[handle - 1]->layout.base_bytes + natives[handle - 1]->layout.mip_bytes : 0u, bytes,
		(unsigned long)((mftb() - started) * 1000 / 49875), handle ? "" : "; NOT MADE");
	return handle;
}

/* 3D textures (2026-12-03): the light's falloff around a light (32 texels each way, globals'
   distance attenuation), without which no light reached the walls and floors near it. Plain rows,
   as Xenia documents them (src/xenia/gpu/texture_util.cc, xenos.h): a row of a multiple of 64
   texels here (256 bytes), a multiple of 32 rows a slice, the slices one after another, a multiple
   of 4 of them. NOT YET RUN on the console. */
int xenon_gpu_volume_texture(int handle, unsigned int width, unsigned int height, unsigned int depth, const unsigned long *argb)
{
	struct native_texture *native;
	const int again = handle != 0;
	unsigned int slice, row, pitch = (width + 63) & ~63u, rows = (height + 31) & ~31u, bytes = pitch * 4 * rows * ((depth + 3) & ~3u);

	if (!xenon_gpu_ready() || !width || !height || !depth || width > 256 || height > 256 || depth > 256)
		return 0;
	texture_write_begin(handle);
	if (!handle)
	{
		if (!texture_handle_left() || !(native = calloc(1, sizeof(*native))))
			return 0;
		native->layout.format = XTEXTURE_8_8_8_8;
		native->layout.endian = XTEXTURE_SWAP_8_IN_32;
		native->layout.swizzle = XTEXTURE_SWIZZLE(2, 1, 0, 3);
		native->layout.width = width;
		native->layout.height = height;
		native->layout.levels = native->layout.faces = 1;
		native->layout.pitch_texels = pitch;
		native->layout.base_bytes = (bytes + 4095) & ~4095u;
		native->depth = depth;
		native->base = memalign(4096, native->layout.base_bytes);
		if (!native->base)
		{
			free(native);
			statistics.textures_refused++;
			return 0;
		}
		memset(native->base, 0, native->layout.base_bytes);
		handle = texture_handle_new();
		natives[handle - 1] = native;
		textures[handle - 1] = NULL;
		texture_is_cube[handle - 1] = 0;
		texture_bytes += native->layout.base_bytes;
	}
	native = natives[handle - 1];
	if (!native || native->layout.width != width || native->layout.height != height || native->depth != depth)
		return 0;
	if (direct_on && again && !direct_renew(&native->base, native->layout.base_bytes, 0))
		return 0;
	for (slice = 0; slice < depth; slice++)
		for (row = 0; row < height; row++)
			memcpy((char *)native->base + (slice * rows + row) * pitch * 4, argb + (slice * height + row) * width, width * 4);
	texture_memory_changed(native->base, native->layout.base_bytes);
	statistics.texture_uploads++;
	return handle;
}

/* Cube textures, which libxenon has no call for. The six faces lie one after
   another, each laid out as a 2D texture's largest level (rows of a multiple
   of 32 texels, a multiple of 32 rows; a face of 16 texels or less 16 texels
   across, as xenon_gpu_texture's small textures), and the description is a 2D
   texture's with its "dimension" field set to cube (xenon_gpu_draw). From
   Xenia (src/xenia/gpu/texture_util.cc, xenos.h); shown, 2026-11-30: every face right at 8 to 256 texels. */
int xenon_gpu_cube_texture(int handle, unsigned int side, const unsigned long *const faces[6])
{
	unsigned int pitch = (side * 4 + 127) & ~127u, rows = (side + 31) & ~31u;
	unsigned int face_bytes = (pitch * rows + 4095) & ~4095u, across = side <= 16 ? 16 : 0, face, y;
	struct XenosSurface *surface;
	unsigned char *base, *at;
	const int again = handle != 0;

	if (!xenon_gpu_ready())
		return 0;
	texture_write_begin(handle);
	if (!handle)
	{
		if (!texture_handle_left())
			return 0;
		surface = calloc(1, sizeof(*surface));
		base = surface ? memalign(4096, (size_t)face_bytes * 6) : NULL;
		if (!base)
		{
			free(surface);
			statistics.textures_refused++;
			return 0;
		}
		surface->width = surface->height = (int)side;
		surface->wpitch = (int)pitch;
		surface->hpitch = (int)rows;
		surface->format = XE_FMT_8888 | XE_FMT_ARGB;
		surface->bypp = 4;
		surface->base = base;
		surface->ptr = chip_address(base);
		surface->use_filtering = 1;
		surface->u_addressing = surface->v_addressing = XE_TEXADDR_CLAMP;
		handle = texture_handle_new();
		texture_is_cube[handle - 1] = 1;
		textures[handle - 1] = surface;
		natives[handle - 1] = NULL;
		texture_bytes += face_bytes * 6;
	}
	surface = textures[handle - 1];
	if (!surface || !texture_is_cube[handle - 1] || (unsigned int)surface->width != side)
		return 0;
	if (direct_on && again)
	{
		if (!direct_renew(&surface->base, face_bytes * 6, 0))
			return 0;
		surface->ptr = chip_address(surface->base);
	}
	base = surface->base;
	memset(base, 0, (size_t)face_bytes * 6);
	for (face = 0; face < 6; face++)
		for (y = 0; y < side; y++)
			memcpy(base + (size_t)face * face_bytes + (size_t)y * pitch + across * 4, faces[face] + (size_t)y * side, (size_t)side * 4);
	/* (out of the processor's cache, to where the GPU reads) */
	if (direct_on)
		direct_changed(base, face_bytes * 6);
	else
		for (at = base; at < base + (size_t)face_bytes * 6; at += 32)
			__asm__ volatile("dcbst 0, %0" : : "r"(at));
	__asm__ volatile("sync");
	statistics.texture_uploads++;
	return handle;
}
