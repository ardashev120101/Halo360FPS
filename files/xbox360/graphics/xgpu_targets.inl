/* xgpu_targets.inl: render targets, the small pictures, the screen copy, clears.
   Part of xbox360/graphics/xgpu.c, which #includes it at its end: not compiled on its own. One translation unit,
   so the layer's file-scope variables stay static and GCC addresses them as before;
   they, the types and the #defines are in xgpu.c. */

/* A vertex buffer as the draw's stream, described to the GPU rightly. libxenon's
   Xe_SetStreamSource gives the length as "space - offset" (space in 32-bit words, offset in
   bytes) shifted into a field of 24 bits. For the 96 MB buffer of kept vertices the number does
   not fit and sets the bit above the field, which the per-frame buffer's never does: the same
   vertices drawn from a kept copy and from the frame's buffer then gave different pictures (every
   level's sky; the kept copy's bytes were the same as a fresh conversion's, checked on the console
   with HALO_XENON_KEEP_VERIFY=1; 2026-12-01). The length here is the words from the offset to
   the buffer's end, at most what the field holds. (xe: the emitter's device, draw_emit) */
static void stream_source(struct XenosDevice *xe, struct XenosVertexBuffer *vb, unsigned int offset, unsigned int stride)
{
	unsigned int words = (unsigned int)vb->space > offset / 4 ? (unsigned int)vb->space - offset / 4 : 0;

	Xe_SetStreamSource(xe, 0, vb, (int)offset, (int)stride);
	xe->fetch_constants[95 * 2 + 1] = 0x10000002u | ((words > 0xFFFFFFu ? 0xFFFFFFu : words) << 2);
}

/* the three shaders of blit_shaders.h, once */
static void blit_load(void)
{
	static const struct XenosVBFFormat format = { 2, {
		{ XE_USAGE_POSITION, 0, XE_TYPE_FLOAT3 },
		{ XE_USAGE_TEXCOORD, 0, XE_TYPE_FLOAT2 } } };

	if (blit_vertex)
		return;
	blit_vertex = Xe_LoadShaderFromMemory(xe, (void *)blit_vert_data);
	blit_pixel = Xe_LoadShaderFromMemory(xe, (void *)blit_frag_data);
	blit_flat = Xe_LoadShaderFromMemory(xe, (void *)blit_flat_data);
	if (!blit_vertex || !blit_pixel || !blit_flat)
	{
		blit_vertex = blit_pixel = blit_flat = NULL;
		return;
	}
	Xe_InstantiateShader(xe, blit_vertex, 0);
	Xe_ShaderApplyVFetchPatches(xe, blit_vertex, 0, &format);
	Xe_InstantiateShader(xe, blit_pixel, 0);
	Xe_InstantiateShader(xe, blit_flat, 0);
}

static void small_start(void)
{
	static const float corners[6][5] = {
		{ -1, 1, 0, 0, 0 }, { 1, 1, 0, 1, 0 }, { -1, -1, 0, 0, 1 },
		{ 1, 1, 0, 1, 0 }, { 1, -1, 0, 1, 1 }, { -1, -1, 0, 0, 1 } };
	const char *setting = getenv("HALO_XENON_RENDER_SIZE");
	int width, height;

	if (!setting || !setting[0])
		return;
	if (sscanf(setting, "%dx%d", &width, &height) != 2 || width < 320 || height < 180 || width > screen->width ||
		height > screen->height || (width & 31))
	{
		printf("xgpu: HALO_XENON_RENDER_SIZE=%s not used (a width that is a multiple of 32, 320x180 to the screen's size)\n", setting);
		return;
	}
	blit_load();
	blit_vertices = Xe_CreateVertexBuffer(xe, sizeof(corners));
	small = Xe_CreateTexture(xe, (unsigned int)width, (unsigned int)height, 1, XE_FMT_8888 | XE_FMT_ARGB, 0);
	if (!blit_vertex || !blit_pixel || !blit_vertices || !small)
	{
		printf("xgpu: HALO_XENON_RENDER_SIZE: no memory or no shader; drawing at the screen's size\n");
		small = NULL;
		return;
	}
	memcpy(Xe_VB_Lock(xe, blit_vertices, 0, sizeof(corners), XE_LOCK_WRITE), corners, sizeof(corners));
	Xe_VB_Unlock(xe, blit_vertices);
	small->use_filtering = 1;
	small->u_addressing = small->v_addressing = XE_TEXADDR_CLAMP;
	Xe_SetRenderTarget(xe, small);
	printf("xgpu: the game is drawn at %dx%d and stretched over the screen (HALO_XENON_RENDER_SIZE)\n", width, height);
}

/* the frame's end when it was drawn small: the picture to the texture, the texture over the screen */
static void small_resolve(void)
{
	unsigned int index;

	Xe_Resolve(xe);   /* (to the texture; clears) */
	Xe_SetRenderTarget(xe, screen);
	xe->controlpacket[3] = 0;
	Xe_InvalidateState(xe);
	Xe_SetCullMode(xe, XE_CULL_NONE);
	Xe_SetZEnable(xe, 0);
	Xe_SetZWrite(xe, 0);
	Xe_SetAlphaTestEnable(xe, 0);
	Xe_SetBlendControl(xe, XE_BLEND_ONE, XE_BLENDOP_ADD, XE_BLEND_ZERO, XE_BLEND_ONE, XE_BLENDOP_ADD, XE_BLEND_ZERO);
	Xe_SetShader(xe, SHADER_TYPE_PIXEL, blit_pixel, 0);
	Xe_SetShader(xe, SHADER_TYPE_VERTEX, blit_vertex, 0);
	for (index = 0; index < blit_vert_constant_count; index++)
		Xe_SetVertexShaderConstantF(xe, (int)blit_vert_constants[index].index, blit_vert_constants[index].value, 1);
	for (index = 0; index < blit_frag_constant_count; index++)
		Xe_SetPixelShaderConstantF(xe, (int)blit_frag_constants[index].index, blit_frag_constants[index].value, 1);
	Xe_SetTexture(xe, 0, small);
	Xe_SetTexture(xe, 1, NULL);
	Xe_SetTexture(xe, 2, NULL);
	Xe_SetTexture(xe, 3, NULL);
	Xe_SetStreamSource(xe, 0, blit_vertices, 0, 20);
	Xe_DrawPrimitive(xe, XE_PRIMTYPE_TRIANGLELIST, 0, 2);
	/* (to the screen, nothing cleared: the small picture's own colour and depth are cleared next, where they are) */
	system_draw();
	Xe_ResolveInto(xe, screen, XE_SOURCE_COLOR, 0);
	Xe_SetRenderTarget(xe, small);
	Xe_Clear(xe, XE_CLEAR_COLOR | XE_CLEAR_DS);
	small_forget_constants();
}

static unsigned int target_across(const struct native_texture *native, unsigned int level)
{
	unsigned int side = native->layout.width >> level;

	return side < 32 ? 32 : side;
}

static unsigned int target_down(const struct native_texture *native, unsigned int level)
{
	unsigned int side = native->layout.height >> level;

	return side < 32 ? 32 : side;
}

/* a picture the game draws into that has a depth buffer (the mirrors') */
static int target_has_depth(int handle)
{
	return handle && natives[handle - 1]->target == 2;
}

static void target_switch(int handle, unsigned int level)
{
	if (handle == target_now && (!handle || level == target_now_level))
		return;
	if (target_now)
	{
		struct native_texture *native = natives[target_now - 1];
		struct XenosSurface surface;

		memset(&surface, 0, sizeof(surface));
		surface.width = (int)target_across(native, target_now_level);
		surface.height = surface.hpitch = (int)target_down(native, target_now_level);
		surface.wpitch = surface.width * 4;
		surface.format = XE_FMT_8888 | XE_FMT_ARGB;
		surface.tiled = 1;
		surface.bypp = 4;
		surface.base = (unsigned char *)(native->layout.level[target_now_level].in_mips ? native->mips : native->base) +
			(native->layout.level[target_now_level].offset & ~4095u);
		surface.ptr = chip_address(surface.base);
		resolve_into(&surface, XE_SOURCE_COLOR, 0, 1);
	}
	MARK_COUNT(15);
	target_now = handle;
	target_now_level = level;
	if (handle)
	{
		xe->vp_xres = (int)target_across(natives[handle - 1], level);
		xe->vp_yres = (int)target_down(natives[handle - 1], level);
		/* (320x240: 4 tiles across and 15 down, its depth the same again; the small ones are 2 across) */
		xe->edram_pitch = xe->edram_hizpitch = target_has_depth(handle) ? 320 : 160;
		xe->edram_color0base = TARGET_FIRST_TILE;
		xe->edram_depthbase = TARGET_FIRST_TILE + (target_has_depth(handle) ? 64 : 16);
	}
	else
		Xe_SetRenderTarget(xe, small ? small : screen);
	Xe_InvalidateState(xe);
}

/* kind: native_texture's target */
static int target_new(unsigned int width, unsigned int height, unsigned int levels, int kind)
{
	struct native_texture *native;
	int handle;

	if (!xenon_gpu_ready() || small || screen->width != 1280 || screen->height != 720)
		return 0;
	job_wait();
	if (!texture_handle_left() || !(native = calloc(1, sizeof(*native))))
		return 0;
	native->layout.format = XTEXTURE_8_8_8_8;
	native->layout.endian = XTEXTURE_SWAP_8_IN_32;
	native->layout.swizzle = XTEXTURE_SWIZZLE(2, 1, 0, 3);
	native->layout.width = width;
	native->layout.height = height;
	native->layout.levels = levels < 1 ? 1 : levels;
	/* (levels down to 16 texels: below that a level shares its piece of memory with others.
	HALO_XENON_TARGET_SMALLEST=<texels>, a test of 2026-12-04: a larger smallest level, to see what
	fewer levels do to what is drawn from the picture (the far sea's streaks, b30)) */
	{
		const unsigned int smallest = 16;

		while (native->layout.levels > 1 && width >> (native->layout.levels - 1) < smallest)
			native->layout.levels--;
	}
	native->layout.faces = 1;
	native->layout.tiled = 1;   /* (as the GPU's copies leave it) */
	native->target = kind;
	xtexture_layout(&native->layout);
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
	memset(native->base, 0, native->layout.base_bytes);
	if (native->mips)
		memset(native->mips, 0, native->layout.mip_bytes);
	texture_memory_changed(native->base, native->layout.base_bytes);
	texture_memory_changed(native->mips, native->layout.mip_bytes);
	handle = texture_handle_new();
	natives[handle - 1] = native;
	textures[handle - 1] = NULL;
	texture_is_cube[handle - 1] = 0;
	texture_bytes += native->layout.base_bytes + native->layout.mip_bytes;
	printf("xgpu: a %ux%u picture the game draws into (%u levels%s)\n", width, height, native->layout.levels,
		kind == 2 ? ", with depth" : kind == 3 ? ", the screen's copy" : "");
	return handle;
}

int xenon_gpu_target(unsigned int width, unsigned int height, unsigned int levels, int depth)
{
	if (depth ? width != 320 || height != 240 : width != height || width < 32 || width > 128 || (width & (width - 1)))
		return 0;
	return target_new(width, height, levels, depth ? 2 : 1);
}

int xenon_gpu_screen_copy(void)
{
	static int asked;

	if (!asked)
	{
		asked = 1;
		screen_copy_handle = target_new(1280, 720, 1, 3);
	}
	return screen_copy_handle;
}

/* the screen as it is now, into its copy */
static void screen_copy_make(void)
{
	struct native_texture *native = natives[screen_copy_handle - 1];
	struct XenosSurface surface;

	target_switch(0, 0);
	if (!screen_copy_stale)
		return;
	memset(&surface, 0, sizeof(surface));
	surface.width = 1280;
	surface.height = surface.hpitch = 720;
	surface.wpitch = 1280 * 4;
	surface.format = XE_FMT_8888 | XE_FMT_ARGB;
	surface.tiled = 1;
	surface.bypp = 4;
	surface.base = native->base;
	surface.ptr = chip_address(native->base);
	resolve_into(&surface, XE_SOURCE_COLOR, 0, 2);
	Xe_InvalidateState(xe);
	screen_copy_stale = 0;
}

/* the picture being drawn into starts from one colour: its part of the fast memory, whatever was there */
static void target_fill(unsigned int argb)
{
	struct native_texture *native = natives[target_now - 1];
	struct XenosSurface surface, *was = xe->rt;
	u32 colour = xe->clear_color;

	memset(&surface, 0, sizeof(surface));
	surface.width = (int)target_across(native, 0);
	surface.height = surface.hpitch = (int)target_down(native, 0);
	surface.wpitch = surface.width * 4;
	surface.format = XE_FMT_8888 | XE_FMT_ARGB;
	surface.ptr = chip_address(native->base);
	/* (what is copied into the texture here is written over by the copy after the draws) */
	Xe_SetClearColor(xe, red_low(argb));
	resolve_into(&surface, XE_SOURCE_COLOR, XE_CLEAR_COLOR | (native->target == 2 ? XE_CLEAR_DS : 0), 4);
	xe->clear_color = colour;
	xe->rt = was;
	Xe_InvalidateState(xe);
}

void xenon_gpu_target_clear(struct xenon_gpu_recorder *r, int handle, unsigned int argb)
{
	struct xenon_gpu_draw clear;

	/* (noted in the draws' order, as a draw of no primitives: draw_emit) */
	memset(&clear, 0, sizeof(clear));
	clear.target = handle;
	clear.first_index = argb;
	clear.end_frame = 2;
	xenon_gpu_draw(r, &clear);
}

/* (2026-12-03) A clear in the middle of a frame, as the fog screen's of alpha (and depth) that the
   mist of 343 Guilty Spark needs: a rectangle over the screen, or over one player's part of it, that keeps the colours. */
void xenon_gpu_clear_within(struct xenon_gpu_recorder *r, int alpha, int depth, unsigned int from, unsigned int to)
{
	struct xenon_gpu_draw clear;

	memset(&clear, 0, sizeof(clear));
	clear.end_frame = 3;
	clear.keep_color = 1;
	clear.keep_alpha = !alpha;
	clear.depth_write = depth != 0;
	clear.scissor_from = from;
	clear.scissor_to = to;
	xenon_gpu_draw(r, &clear);
}

/* (2026-12-23) The same with a colour (blend_color), for a player's view that begins with another than the frame did */
void xenon_gpu_clear_view(struct xenon_gpu_recorder *r, unsigned int argb, unsigned int from, unsigned int to)
{
	struct xenon_gpu_draw clear;

	memset(&clear, 0, sizeof(clear));
	clear.end_frame = 3;
	clear.blend_color = argb;
	clear.scissor_from = from;
	clear.scissor_to = to;
	xenon_gpu_draw(r, &clear);
}

static void clear_within(const struct xenon_gpu_draw *draw)
{
	static struct XenosVertexBuffer *square;
	unsigned int index;

	if (!square)
	{
		float far = (xe->clear_stencil_z >> 8) < 0x800000 ? 0.0f : 1.0f;   /* (the depth the frame is cleared to) */
		float corners[6][5] = { { -1, 1, far, 0, 0 }, { 1, 1, far, 0, 0 }, { -1, -1, far, 0, 0 },
			{ 1, 1, far, 0, 0 }, { 1, -1, far, 0, 0 }, { -1, -1, far, 0, 0 } };

		blit_load();
		square = blit_vertex ? Xe_CreateVertexBuffer(xe, sizeof(corners)) : NULL;
		if (!square)
			return;
		memcpy(Xe_VB_Lock(xe, square, 0, sizeof(corners), XE_LOCK_WRITE), corners, sizeof(corners));
		Xe_VB_Unlock(xe, square);
	}
	Xe_SetCullMode(xe, XE_CULL_NONE);
	Xe_SetStencilEnable(xe, 0);
	Xe_SetZEnable(xe, draw->depth_write);
	Xe_SetZWrite(xe, draw->depth_write);
	Xe_SetZFunc(xe, XE_CMP_ALWAYS);
	/* (depth goes away from the viewer here: the coarse depth test is off for the rest of the frame) */
	if (draw->depth_write)
		hiz_live = 0;
	xe->controlpacket[3] = 0;
	if (draw->keep_color)
		Xe_SetBlendControl(xe, XE_BLEND_ZERO, XE_BLENDOP_ADD, XE_BLEND_ONE,
			XE_BLEND_ZERO, XE_BLENDOP_ADD, draw->keep_alpha ? XE_BLEND_ONE : XE_BLEND_ZERO);
	else
		Xe_SetBlendControl(xe, XE_BLEND_ONE, XE_BLENDOP_ADD, XE_BLEND_ZERO, XE_BLEND_ONE, XE_BLENDOP_ADD, XE_BLEND_ZERO);
	if (draw->scissor_to)
		Xe_SetScissor(xe, 1, (int)(draw->scissor_from & 0xFFFFu), (int)(draw->scissor_from >> 16), (int)(draw->scissor_to & 0xFFFFu),
			(int)(draw->scissor_to >> 16));
	Xe_SetShader(xe, SHADER_TYPE_PIXEL, blit_flat, 0);
	Xe_SetShader(xe, SHADER_TYPE_VERTEX, blit_vertex, 0);
	for (index = 0; index < blit_vert_constant_count; index++)
		Xe_SetVertexShaderConstantF(xe, (int)blit_vert_constants[index].index, blit_vert_constants[index].value, 1);
	for (index = 0; index < 4; index++)
		Xe_SetTexture(xe, (int)index, NULL);
	Xe_SetStreamSource(xe, 0, square, 0, 20);
	if (!draw->keep_color)
	{
		/* (register 0 of the vertex shader is the colour it hands on: blit_shaders.h) */
		const float color[4] = { (float)(draw->blend_color >> 16 & 255u) / 255.0f, (float)(draw->blend_color >> 8 & 255u) / 255.0f,
			(float)(draw->blend_color & 255u) / 255.0f, (float)(draw->blend_color >> 24) / 255.0f };

		Xe_SetVertexShaderConstantF(xe, 0, color, 1);
	}
	Xe_DrawPrimitive(xe, XE_PRIMTYPE_TRIANGLELIST, 0, 2);
	if (draw->scissor_to)
		Xe_SetScissor(xe, 0, -1, -1, -1, -1);
	small_forget_constants();
}
