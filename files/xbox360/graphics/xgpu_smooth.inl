/* xgpu_smooth.inl: EDGE SMOOTHING, a setting of the game's VIDEO SETUP (2026-12-27): the edges of the 3D picture, once it is
   finished and before the HUD is laid over it.
   Part of xbox360/graphics/xgpu.c, which #includes it at its end: not compiled on its own.

   The picture is copied out of the chip's fast memory, as for the active camouflage (xgpu_targets.inl), and drawn over itself in two steps, which look
   for edges in the copy:
     1  the points without an edge get the nearest depth there is, those with one keep the farthest (smooth/edges.xasm);
     2  the edges are smoothed (smooth/smooth.xasm), at a depth between the two. The coarse depth test (xgpu_hiz.inl) leaves out the blocks of points
        in which nothing is an edge, four of five, before any work is done on them.
   So a point without an edge is not written at all, and stays as it was to the last bit. The scene's depth is given up for this: the copy clears it.
   Nothing that is drawn after a player's 3D picture looks at it; the tests of his lights, which are counted later, have a copy of his part of it that was
   made before (xgpu_visibility.inl, depth_copy_into); and the next picture begins with a clear of its own.

   What it costs the chip, 1280 by 720, console three (2026-12-28, HALO_XENON_PASS_TIMES=1): 1.2 ms a picture in Hang 'Em High, 1.6 in Blood Gulch, whose
   ground is grainy: 0.3 the copy, 0.6 the first step, the rest the second. In one step it was 3.0 ms, since the chip goes through all of a program when it
   could leave out parts of it; with a jump over them 2.4: it puts the points it works on together from all over the screen, and two of three such groups
   hold an edge. */

#include "smooth_shaders.h"

static struct XenosShader *smooth_vertex, *smooth_edges, *smooth_pixel;
static struct XenosVertexBuffer *smooth_squares;      /* two as large as the screen: at the nearest depth, and at the one between */

static int smooth_load(void)
{
	static const struct XenosVBFFormat format = { 2, {
		{ XE_USAGE_POSITION, 0, XE_TYPE_FLOAT3 },
		{ XE_USAGE_TEXCOORD, 0, XE_TYPE_FLOAT2 } } };
	const float near = (xe->clear_stencil_z >> 8) < 0x800000 ? 1.0f : 0.0f;
	const float corners[6][5] = { { -1, 1, near, 0, 0 }, { 1, 1, near, 1, 0 }, { -1, -1, near, 0, 1 },
		{ -1, 1, 0.5f, 0, 0 }, { 1, 1, 0.5f, 1, 0 }, { -1, -1, 0.5f, 0, 1 } };
	static int tried;

	if (tried)
		return smooth_squares != NULL;
	tried = 1;
	smooth_vertex = Xe_LoadShaderFromMemory(xe, (void *)smooth_vert_data);
	smooth_edges = Xe_LoadShaderFromMemory(xe, (void *)edges_frag_data);
	smooth_pixel = Xe_LoadShaderFromMemory(xe, (void *)smooth_frag_data);
	if (smooth_vertex && smooth_edges && smooth_pixel)
		smooth_squares = Xe_CreateVertexBuffer(xe, sizeof(corners));
	if (!smooth_squares)
	{
		printf("xgpu: the edges are not smoothed: no room for the programs\n");
		return 0;
	}
	Xe_InstantiateShader(xe, smooth_vertex, 0);
	Xe_ShaderApplyVFetchPatches(xe, smooth_vertex, 0, &format);
	Xe_InstantiateShader(xe, smooth_edges, 0);
	Xe_InstantiateShader(xe, smooth_pixel, 0);
	memcpy(Xe_VB_Lock(xe, smooth_squares, 0, sizeof(corners), XE_LOCK_WRITE), corners, sizeof(corners));
	Xe_VB_Unlock(xe, smooth_squares);
	printf("xgpu: the edges of the 3D picture are smoothed (VIDEO SETUP)\n");
	return 1;
}

/* the screen as it is, into its copy, and depth cleared to the farthest with it. (All of it, in a split screen, too: the other players' parts of the depth are
   clear still, or done with but for the tests of their lights, which have a copy) */
static void smooth_copy(const struct native_texture *copy)
{
	struct XenosSurface surface;

	target_switch(0, 0);
	memset(&surface, 0, sizeof(surface));
	surface.width = 1280;
	surface.height = surface.hpitch = 720;
	surface.wpitch = 1280 * 4;
	surface.format = XE_FMT_8888 | XE_FMT_ARGB;
	surface.tiled = 1;
	surface.bypp = 4;
	surface.base = copy->base;
	surface.ptr = chip_address(copy->base);
	if (hiz_wanted > 0)
		hiz_resolve(&surface, XE_SOURCE_COLOR, XE_CLEAR_DS);
	else
		resolve_into(&surface, XE_SOURCE_COLOR, XE_CLEAR_DS, 2);
	hiz_frame();
	Xe_InvalidateState(xe);
	/* (what is copied here is the picture before this; and the scene's depth is gone) */
	screen_copy_stale = visibility_copy_stale = depth_read_stale = 1;
}

/* the hand-off: the screen as it is, smoothed; from, to: this part of it (a draw's scissor_from and scissor_to; to 0: all of it) */
static void smooth_within(unsigned int from, unsigned int to)
{
	/* (smooth.xasm says what each is for. c1: a step in brightness of a sixth of the point's own and a sixteenth more is an edge, most of the ground's grain
	   is not (an eighth and a twentieth: the same edges, but more of the grain, and up to 0.25 ms more); a lone point is moved half of what the method would) */
	static float numbers[8][4] = {
		{ 1.0f / 1280.0f, 1.0f / 720.0f, 0.0f, 0.5f }, { 0.166f, 0.0625f, 0.5f, 0.25f }, { 0.299f, 0.587f, 0.114f, 0.0f }, { -1.0f, -1.0f, 1.0f, 1.0f },
		{ -1.5f, 1.5f, -2.0f, 2.0f }, { -4.0f, 4.0f, -12.0f, 12.0f }, { 1.0f / 6.0f, 1.0f / 12.0f, -2.0f, 2.0f }, { 0.5f / 1280.0f, 0.5f / 720.0f, 0.0f, 3.0f } };
	const int greater = (xe->clear_stencil_z >> 8) < 0x800000;
	const struct native_texture *copy;
	unsigned int index;

	if (!screen_copy_handle || !smooth_load())
		return;
	copy = natives[screen_copy_handle - 1];
	smooth_copy(copy);
	Xe_SetCullMode(xe, XE_CULL_NONE);
	Xe_SetStencilEnable(xe, 0);
	Xe_SetAlphaTestEnable(xe, 0);
	Xe_SetZEnable(xe, 1);
	if (to)
		Xe_SetScissor(xe, 1, (int)(from & 0xFFFFu), (int)(from >> 16), (int)(to & 0xFFFFu), (int)(to >> 16));
	Xe_SetShader(xe, SHADER_TYPE_VERTEX, smooth_vertex, 0);
	for (index = 0; index < smooth_vert_constant_count; index++)
		Xe_SetVertexShaderConstantF(xe, (int)smooth_vert_constants[index].index, smooth_vert_constants[index].value, 1);
	Xe_SetPixelShaderConstantF(xe, 0, numbers[0], 8);
	for (index = 1; index < 4; index++)
		Xe_SetTexture(xe, (int)index, NULL);
	/* (clamped at its edges, filtered) */
	xtexture_describe(&copy->layout, chip_address(copy->base), chip_address(copy->mips), 2, 2, 1, (uint32_t *)&xe->fetch_constants[0]);
	Xe_DirtyFetch(xe, 0, 3);
	Xe_SetStreamSource(xe, 0, smooth_squares, 0, 20);

	/* 1: depth alone, the colours stay. (Not by the chip's mask for them: libxenon sets that anew with every draw. The coarse test's buffer takes a block's
	   new depth only when no point of it was thrown away: xgpu.c, "The hierarchical depth test") */
	Xe_SetBlendControl(xe, XE_BLEND_ZERO, XE_BLENDOP_ADD, XE_BLEND_ONE, XE_BLEND_ZERO, XE_BLENDOP_ADD, XE_BLEND_ONE);
	Xe_SetZWrite(xe, 1);
	Xe_SetZFunc(xe, greater ? XE_CMP_GREATEREQUAL : XE_CMP_LESSEQUAL);
	xe->controlpacket[3] = hiz_wanted > 0 ? greater ? 0x13u : 0x03u : 0;
	Xe_SetShader(xe, SHADER_TYPE_PIXEL, smooth_edges, 0);
	Xe_DrawPrimitive(xe, XE_PRIMTYPE_RECTLIST, 0, 1);
	{
		/* 2. (In a split screen not the outermost row and column towards another player's part: across that border lies another picture, which has no part
		   in this one's colours) */
		if (to)
			Xe_SetScissor(xe, 1, (int)(from & 0xFFFFu) + ((from & 0xFFFFu) != 0), (int)(from >> 16) + ((from >> 16) != 0),
				(int)(to & 0xFFFFu) - ((to & 0xFFFFu) < 1280u), (int)(to >> 16) - ((to >> 16) < 720u));
		Xe_SetBlendControl(xe, XE_BLEND_ONE, XE_BLENDOP_ADD, XE_BLEND_ZERO, XE_BLEND_ONE, XE_BLENDOP_ADD, XE_BLEND_ZERO);
		Xe_SetZWrite(xe, 0);
		Xe_SetZFunc(xe, greater ? XE_CMP_GREATER : XE_CMP_LESS);
		xe->controlpacket[3] = hiz_wanted > 0 ? greater ? 0x12u : 0x02u : 0;
		Xe_SetShader(xe, SHADER_TYPE_PIXEL, smooth_pixel, 0);
		Xe_DrawPrimitive(xe, XE_PRIMTYPE_RECTLIST, 3, 1);
	}
	xe->controlpacket[3] = 0;
	if (to)
		Xe_SetScissor(xe, 0, -1, -1, -1, -1);
	small_forget_constants();
}

/* the game's thread, in the draws' order (xgpu.h) */
void xenon_gpu_smooth(struct xenon_gpu_recorder *r, unsigned int from, unsigned int to)
{
	struct direct_item *item;

	if (!direct_on || state <= 0 || !screen_copy_handle)
		return;
	direct_cut(r);
	item = direct_item(r, DIRECT_SMOOTH, 0);
	if (item)
	{
		item->from = from;
		item->to = to;
	}
	/* (the copy leaves the screen as what is drawn into; it is the picture's from before this; and the scene's depth is gone) */
	r->target = 0;
	r->level = 0;
	r->screen_copy_stale = 1;
	r->depth_given = 0;
}
