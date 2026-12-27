/* xgpu_hiz.inl: the hierarchical (coarse) depth test.
   Part of xbox360/graphics/xgpu.c, which #includes it at its end: not compiled on its own. One translation unit,
   so the layer's file-scope variables stay static and GCC addresses them as before;
   they, the types and the #defines are in xgpu.c. */

/* a whole-screen rectangle at the far depth that the buffer rejects whole */
static void hiz_settle(void)
{
	unsigned int index;
	int greater = (xe->clear_stencil_z >> 8) < 0x800000;

	Xe_InvalidateState(xe);
	Xe_SetCullMode(xe, XE_CULL_NONE);
	Xe_SetZEnable(xe, 1);
	Xe_SetZWrite(xe, 0);
	Xe_SetZFunc(xe, XE_CMP_NEVER);
	Xe_SetAlphaTestEnable(xe, 0);
	Xe_SetBlendControl(xe, XE_BLEND_ONE, XE_BLENDOP_ADD, XE_BLEND_ZERO, XE_BLEND_ONE, XE_BLENDOP_ADD, XE_BLEND_ZERO);
	/* (rejected whole, as xsdk's: over a clear to 0 the rectangle is at depth 1 and tested
	   less-than; over a clear to 1 it is at 0 and tested greater-than) */
	xe->controlpacket[3] = greater ? 0x02 : 0x12;
	Xe_SetShader(xe, SHADER_TYPE_PIXEL, blit_flat, 0);
	Xe_SetShader(xe, SHADER_TYPE_VERTEX, blit_vertex, 0);
	for (index = 0; index < blit_vert_constant_count; index++)
		Xe_SetVertexShaderConstantF(xe, (int)blit_vert_constants[index].index, blit_vert_constants[index].value, 1);
	for (index = 0; index < 4; index++)
		Xe_SetTexture(xe, (int)index, NULL);
	Xe_SetStreamSource(xe, 0, hiz_square, 0, 20);
	Xe_DrawPrimitive(xe, XE_PRIMTYPE_TRIANGLELIST, 0, 2);
	xe->controlpacket[3] = 0;
	small_forget_constants();
}

/* the setting and the rectangle hiz_settle draws, once */
static void hiz_prepare(void)
{
	if (hiz_wanted < 0)
	{
		const char *setting = getenv("HALO_XENON_HIZ");
		/* (the depth hiz_settle's rectangle is drawn at: the one opposite the clear's) */
		float far = (xe->clear_stencil_z >> 8) < 0x800000 ? 1.0f : 0.0f;
		float corners[6][5] = { { -1, 1, far, 0, 0 }, { 1, 1, far, 0, 0 }, { -1, -1, far, 0, 0 },
			{ 1, 1, far, 0, 0 }, { 1, -1, far, 0, 0 }, { -1, -1, far, 0, 0 } };

		hiz_wanted = 0;
		/* (on unless HALO_XENON_HIZ=0, since 2026-12-01: three levels, four saved frames each,
		against the frames without it: identical but for one frame's smoke and spent shells,
		which two runs do not place alike) */
		if (!(setting && setting[0] == '0'))
		{
			blit_load();
			hiz_square = Xe_CreateVertexBuffer(xe, sizeof(corners));
			if (blit_vertex && hiz_square)
			{
				memcpy(Xe_VB_Lock(xe, hiz_square, 0, sizeof(corners), XE_LOCK_WRITE), corners, sizeof(corners));
				Xe_VB_Unlock(xe, hiz_square);
				hiz_wanted = 1;
			}
			printf("xgpu: %s\n", hiz_wanted ? "the hierarchical depth test is on (HALO_XENON_HIZ=0 turns it off)" : "the hierarchical depth test: no memory or no shader");
		}
	}
}

/* after the frame's own clear: the buffer set for the frame to come */
static void hiz_frame(void)
{
	hiz_prepare();
	if (!hiz_wanted || small)
		return;
	hiz_settle();
	hiz_live = 1;
}

/* RB_HIZCONTROL for one of the game's draws: the hierarchical depth test (hiz_clear's comment).
   A draw whose pixel shader sets depth goes without it (2026-12-12): the GPU would throw away whole blocks of
   pixels by the flat polygon's depth, though the shader puts them in front (muzzle flashes and plasma hits were
   cut in 4-pixel steps where they met a wall; xsdk docs/HARDWARE.md, "A pixel shader's depth"). The buffer stays
   good for the draws after it: depth it writes passed a compare on the clear's side, so it only comes nearer. */
static int hiz_on_side(int greater, int function)
{
	return function == XE_CMP_EQUAL || function == XE_CMP_NEVER || (greater ?
		function == XE_CMP_GREATER || function == XE_CMP_GREATEREQUAL : function == XE_CMP_LESS || function == XE_CMP_LESSEQUAL);
}

/* (the emitter's "still good": the main emitter's is hiz_live, a recorder's its own) */
static u32 hiz_for_draw(struct emitter *em, const struct xenon_gpu_draw *draw, const struct shader *pixel)
{
	struct XenosDevice *const xe = em->xe;
	int greater = (xe->clear_stencil_z >> 8) < 0x800000;
	int on_side = hiz_on_side(greater, draw->depth_function);

	if (!*em->hiz_live || !draw->depth_test || draw->target)
		return 0;
	if (!on_side)
	{
		if (draw->depth_write)
			*em->hiz_live = 0;
		return 0;
	}
	if (sets_depth(pixel))
		return 0;
	return (greater ? 0x12u : 0x02u) | (draw->depth_write ? 1u : 0u);
}
