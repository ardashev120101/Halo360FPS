/* xgpu_draw.inl: the draws: the game's draw, its emit to the GPU, depth first.
   Part of xbox360/graphics/xgpu.c, which #includes it at its end: not compiled on its own. One translation unit,
   so the layer's file-scope variables stay static and GCC addresses them as before;
   they, the types and the #defines are in xgpu.c. */

/* (read once, by the drawing layer's thread) */
static void half_pixel_read(void)
{
	if (half_pixel < 0)
	{
		const char *setting = getenv("HALO_XENON_FIX_OFF");

		half_pixel = !(setting && (strtol(setting, NULL, 0) & 256));
	}
}

static void viewport_half_pixel(struct emitter *em)
{
	struct XenosDevice *const xe = em->xe;
	union { float value; uint32_t word; } v[4];
	int i;

	half_pixel_read();
	if (!half_pixel)
		return;
	v[0].value = (float)xe->vp_xres * 0.5f;
	v[1].value = (float)xe->vp_xres * 0.5f - 0.5f;
	v[2].value = -(float)xe->vp_yres * 0.5f;
	v[3].value = (float)xe->vp_yres * 0.5f - 0.5f;
	rput32(0x0003210f);
	for (i = 0; i < 4; i++)
		rput32(v[i].word);
	/* (libxenon's next draw writes its own values again) */
	xe->dirty |= DIRTY_MISC;
}

/* The game's draws: libxenon's draw calls with the viewport above, and the depth bias that grows with
   the tilt where a draw has one */
static void draw_game(struct emitter *em, const struct xenon_gpu_draw *draw)
{
	struct XenosDevice *const xe = em->xe;
	union { float value; uint32_t word; } scale;
	int count = Xe_pCalcVtxCount(xe, draw->primitive, (int)draw->primitive_count), face;

	scale.value = draw->depth_slope * 16.0f;
	if (draw->depth_slope != 0.0f)
	{
		xe->controlpacket[5] |= 0x1800;   /* (PA_SU_SC_MODE_CNTL: the offset for front and back faces) */
		Xe_SetZEnable(xe, draw->depth_test && (!draw->target || target_has_depth(draw->target)));   /* (marks the registers as changed) */
	}
	else
		scale.word = 0;
	rput32(0x00072380);
	for (face = 0; face < 2; face++)
	{
		rput32(scale.word);
		rput32(0);
	}
	for (face = 0; face < 4; face++)
		rput32(0);
	Xe_pSetState(xe);
	if (*em->lean_check_draw)
	{
		/* (HALO_XENON_LAYER's 8: the command buffer read back and compared with libxenon's arrays; the main emitter's) */
		xgpu_lean_check(&lean_check, xe);
		*em->lean_check_draw = 0;
	}
	viewport_half_pixel(em);
	/* (2026-12-16 xsdk study items 1 and 2 tried writing these two only when they changed: no gain, taken out 2026-12-17) */
	rput32(0x00002007);
	rput32(0);
	Xe_pSetIndexOffset(xe, 0);
	if (draw->index_count)
		Xe_pDrawIndexedPrimitive(xe, draw->primitive, count, xe->current_ib->phys_base + (2u << xe->current_ib->fmt) * draw->first_index,
			(u32)count, xe->current_ib->fmt);
	else
		Xe_pDrawNonIndexed(xe, count, draw->primitive);
	if (draw->depth_slope != 0.0f)
	{
		xe->controlpacket[5] &= ~0x1800u;
		Xe_SetZEnable(xe, draw->depth_test && (!draw->target || target_has_depth(draw->target)));
	}
}

/* a draw's stencil test (a small picture has no stencil; both faces alike: libxenon leaves the back faces' own numbers
on). A draw with it sets all five; one without leaves them as they were */
static void draw_stencil(struct XenosDevice *xe, const struct xenon_gpu_draw *draw)
{
	Xe_SetStencilEnable(xe, draw->stencil && !draw->target);
	if (!draw->stencil || draw->target)
		return;
	Xe_SetStencilFunc(xe, 3, draw->stencil_function);
	Xe_SetStencilOp(xe, 3, draw->stencil_fail, draw->stencil_depth_fail, draw->stencil_pass);
	Xe_SetStencilRef(xe, 3, draw->stencil_reference);
	Xe_SetStencilMask(xe, 3, draw->stencil_mask);
	Xe_SetStencilWriteMask(xe, 3, draw->stencil_write_mask);
}

/* em: the main emitter (the drawing layer's), or a recorder's (xgpu_direct.inl), which is given only draws that switch no
target, copy nothing and clear nothing, after the frame's first (the main emitter's own work, in order) */
static void draw_emit(struct emitter *em, const struct xenon_gpu_draw *draw, const struct deferred_draw *recorded)
{
	struct XenosDevice *const xe = em->xe;
	struct shader *shader, *pixel_of_pair = NULL;
	uint64_t entered = mftb();
	int words_before = xe->rb_secondary_wptr;

	if (state > 0 && draw->end_frame == 2)
	{
		if (!recorded)
			gpu_finish_frame();
		target_switch(0, 0);
		target_switch(draw->target, 0);
		target_fill(draw->first_index);
		return;
	}
	if (state > 0 && draw->end_frame == 3)
	{
		if (!recorded)
			gpu_finish_frame();
		target_switch(0, 0);
		clear_within(draw);
		return;
	}
	if (state > 0 && draw->end_frame == 4)
	{
		if (!recorded)
			gpu_finish_frame();
		depth_copy_make((int)draw->first_index, draw->scissor_from, draw->scissor_to);
		return;
	}
	if (state <= 0 || draw->shader < 1 || draw->shader > (int)shader_count)
		return;
	if (!recorded)
	{
		gpu_finish_frame();
		emit_vertices = vertices;
		emit_indices = indices;
	}
	shader = &shaders[draw->shader - 1];
	if (!draw->end_frame)
		draw_shaders(draw, &shader, &pixel_of_pair);
	*em->lean_check_draw = !draw->end_frame && LEAN_CHECK();
	if (!emit_began)
	{
		/* (once a frame: xenon_gpu_present ends it) */
		emit_began = 1;
		Xe_InvalidateState(xe);
	}
	if (draw->end_frame)
	{
		emit_began = 0;
		return;
	}
	if (draw->copy_screen && screen_copy_handle)
		screen_copy_make();
	target_switch(draw->target, draw->target_level);
	if (!draw->target)
		*em->screen_copy_stale = 1;
	/* the bytes written since the last draw, on their way to the GPU */
	if (!draw->vertices_kept && !recorded)
	{
		Xe_VB_Lock(xe, vertices, (int)draw->vertex_offset, (int)(draw->vertex_count * shader->stride), XE_LOCK_WRITE);
		Xe_VB_Unlock(xe, vertices);
		emit_vertices = vertices;
		emit_indices = indices;
	}
	{
		struct shader *pixel = pixel_of_pair;
		int stage;

		Xe_SetShader(xe, SHADER_TYPE_PIXEL, pixel->loaded, 0);
		if (!recorded)
			draw_constants(draw, shader, pixel);
		else
		{
			unsigned int one;

			for (one = recorded->first_constant; one < recorded->first_constant + recorded->constant_count; one++)
				if (emit_constants[one].pixel)
					Xe_SetPixelShaderConstantF(xe, emit_constants[one].reg, emit_constants[one].value, 1);
				else
					Xe_SetVertexShaderConstantF(xe, emit_constants[one].reg, emit_constants[one].value, 1);
		}
		for (stage = 0; stage < 4; stage++)
		{
			struct XenosSurface *surface = draw->textures[stage] >= 1 && draw->textures[stage] <= (int)texture_count ?
				textures[draw->textures[stage] - 1] : NULL;
			struct native_texture *native = draw->textures[stage] >= 1 && draw->textures[stage] <= (int)texture_count ?
				natives[draw->textures[stage] - 1] : NULL;

			if (native)
			{
				/* its description, straight into libxenon's copy of the GPU's texture slots */
				int cube = native->layout.faces == 6;

				if (native->depth)
				{
					/* (3D: the sizes in other bits, the third addressing number, no packed levels) */
					uint32_t *words = (uint32_t *)&xe->fetch_constants[stage * 6];
					unsigned int filter = STAGE_SMOOTH(draw, stage);

					words[0] = 2u | ((uint32_t)draw->address_u[stage] << 10) | ((uint32_t)draw->address_v[stage] << 13) |
						((uint32_t)draw->address_u[stage] << 16) | ((native->layout.pitch_texels / 32) << 22);
					words[1] = native->layout.format | (native->layout.endian << 6) | (chip_address(native->base) & 0xFFFFF000u);
					words[2] = (native->layout.width - 1) | ((native->layout.height - 1) << 11) | ((native->depth - 1) << 22);
					words[3] = (native->layout.swizzle << 1) | (filter << 19) | (filter << 21) | (2u << 23);
					words[4] = 0;
					words[5] = 2u << 9;
					Xe_DirtyFetch(xe, stage * 3, 3);
					continue;
				}
				struct xtexture seen = native->layout;

				if (native->target && draw->stage_levels[stage] && draw->stage_levels[stage] < seen.levels)
					seen.levels = draw->stage_levels[stage];
				xtexture_describe(&seen, chip_address(native->base), chip_address(native->mips),
					cube ? 2u : draw->address_u[stage], cube ? 2u : draw->address_v[stage], STAGE_SMOOTH(draw, stage),
					(uint32_t *)&xe->fetch_constants[stage * 6]);
				((uint32_t *)&xe->fetch_constants[stage * 6])[4] |= stage_level_bias(draw, stage);
				Xe_DirtyFetch(xe, stage * 3, 3);
				continue;
			}

			if (surface && !em->main)
			{
				/* (a recorder's emitter writes no shared description: its own copy, read by Xe_SetTexture alone;
				nothing else reads the shared one but this code, right after writing it) */
				struct XenosSurface seen = *surface;

				seen.u_addressing = texture_is_cube[draw->textures[stage] - 1] ? XE_TEXADDR_CLAMP : draw->address_u[stage];
				seen.v_addressing = texture_is_cube[draw->textures[stage] - 1] ? XE_TEXADDR_CLAMP : draw->address_v[stage];
				seen.use_filtering = STAGE_SMOOTH(draw, stage);
				Xe_SetTexture(xe, stage, &seen);
				if (texture_is_cube[draw->textures[stage] - 1])
					xe->fetch_constants[stage * 6 + 5] |= 0x600;
				continue;
			}
			if (surface)
			{
				/* (a cube's faces do not repeat) */
				surface->u_addressing = texture_is_cube[draw->textures[stage] - 1] ? XE_TEXADDR_CLAMP : draw->address_u[stage];
				surface->v_addressing = texture_is_cube[draw->textures[stage] - 1] ? XE_TEXADDR_CLAMP : draw->address_v[stage];
				surface->use_filtering = STAGE_SMOOTH(draw, stage);
			}
			Xe_SetTexture(xe, stage, surface);
			/* (the description libxenon wrote is a 2D texture's: a cube's has dimension 3) */
			if (surface && texture_is_cube[draw->textures[stage] - 1])
				xe->fetch_constants[stage * 6 + 5] |= 0x600;
		}
	}
	Xe_SetCullMode(xe, draw->cull);
	/* (a small picture has no depth; the 320x240 one has its own) */
	Xe_SetZEnable(xe, draw->depth_test && (!draw->target || target_has_depth(draw->target)));
	Xe_SetZWrite(xe, draw->depth_write && (!draw->target || target_has_depth(draw->target)));
	Xe_SetZFunc(xe, draw->depth_function);
	draw_stencil(xe, draw);
	xe->controlpacket[3] = hiz_for_draw(em, draw, pixel_of_pair);
	{
		/* The colour write mask is done with the blend: a channel the draw
		   must leave alone gets "nothing of the new, all of the old" (libxenon
		   has no call for the GPU's own mask; colour and alpha have separate
		   blend factors). Red, green and blue are kept or written together. */
		int source = draw->blend ? draw->blend_source : XE_BLEND_ONE;
		int destination = draw->blend ? draw->blend_destination : XE_BLEND_ZERO;
		int operation = draw->blend ? draw->blend_operation : XE_BLENDOP_ADD;

		/* (2026-12-04) a blend that reads the constant colour (factors 12 to 15): the colour into
		   RB_BLEND_RED to RB_BLEND_ALPHA (0x2105 to 0x2108, red first, floats; libraries/xsdk/docs/HARDWARE.md,
		   "Blend constants"). Nothing wrote them before, and a power-up's screen flash, which blends by
		   one minus that colour, turned the view purple and then black */
		if (draw->blend && ((source >= 12 && source <= 15) || (destination >= 12 && destination <= 15)))
		{
			union { float value; uint32_t word; } channel;
			int shift;

			rput32(0x00032105);
			for (shift = 16; shift >= -8; shift -= 8)
			{
				channel.value = (float)((shift >= 0 ? draw->blend_color >> shift : draw->blend_color >> 24) & 0xFF) / 255.0f;
				rput32(channel.word);
			}
		}
		Xe_SetBlendControl(xe,
			draw->keep_color ? XE_BLEND_ZERO : source, draw->keep_color ? XE_BLENDOP_ADD : operation,
			draw->keep_color ? XE_BLEND_ONE : destination,
			draw->keep_alpha ? XE_BLEND_ZERO : source, draw->keep_alpha ? XE_BLENDOP_ADD : operation,
			draw->keep_alpha ? XE_BLEND_ONE : destination);
	}
	Xe_SetShader(xe, SHADER_TYPE_VERTEX, shader->loaded, 0);
	stream_source(xe, draw->vertices_kept ? kept_piece(draw->vertex_offset) : emit_vertices,
		draw->vertices_kept ? draw->vertex_offset % KEPT_PIECE_BYTES : draw->vertex_offset, shader->stride);
	if (draw->index_count)
	{
		if (!recorded)
		{
			Xe_IB_Lock(xe, indices, (int)(draw->first_index * 2), (int)(draw->index_count * 2), XE_LOCK_WRITE);
			Xe_IB_Unlock(xe, indices);
		}
		Xe_SetIndices(xe, emit_indices);
	}
	draw_game(em, draw);
	em->statistics->draws++;
	em->statistics->vertices += draw->vertex_count;
	MARK_ADD(20, (uint32_t)(xe->rb_secondary_wptr - words_before));
	*em->draw_ticks += mftb() - entered;
}

static void depth_first(void)
{
	static int wanted = -1;
	unsigned int index, one, reg;
	int greater = (xe->clear_stencil_z >> 8) < 0x800000, live = 1, drawn = 0;

	if (wanted < 0)
	{
		const char *setting = getenv("HALO_XENON_DEPTH_FIRST");

		wanted = setting && setting[0] == '1';
		if (wanted)
			printf("xgpu: solid surfaces' depth is drawn first, in the GPU's depth-only mode (HALO_XENON_DEPTH_FIRST)\n");
	}
	if (!wanted || !hiz_live || emit_thread || !plain || !plain->loaded)
		return;
	Xe_InvalidateState(xe);
	Xe_SetBlendControl(xe, XE_BLEND_ONE, XE_BLENDOP_ADD, XE_BLEND_ZERO, XE_BLEND_ONE, XE_BLENDOP_ADD, XE_BLEND_ZERO);
	Xe_SetAlphaTestEnable(xe, 0);
	Xe_SetShader(xe, SHADER_TYPE_PIXEL, plain->loaded, 0);
	for (index = 0; index < deferred_count; index++)
	{
		const struct xenon_gpu_draw *draw = &deferred[index].draw;
		struct shader *shader;
		int function = draw->depth_function;

		for (one = deferred[index].first_constant; one < deferred[index].first_constant + deferred[index].constant_count; one++)
			if (!deferred_constants[one].pixel)
				Xe_SetVertexShaderConstantF(xe, deferred_constants[one].reg, deferred_constants[one].value, 1);
		if (draw->end_frame || draw->shader < 1 || draw->shader > (int)shader_count)
			continue;
		/* (a draw that writes depth with another compare: the frame's depth from there on is not
		   what a first pass can know) */
		if (draw->depth_test && draw->depth_write && function != (greater ? XE_CMP_GREATEREQUAL : XE_CMP_LESSEQUAL) &&
			function != (greater ? XE_CMP_GREATER : XE_CMP_LESS) && function != XE_CMP_EQUAL && function != XE_CMP_NEVER)
			live = 0;
		if (draw->target || draw->stencil || draw->depth_slope != 0.0f || !live || !draw->depth_test || !draw->depth_write || draw->blend || draw->discards ||
			sets_depth(draw_pixel_shader(draw)) ||
			function != (greater ? XE_CMP_GREATEREQUAL : XE_CMP_LESSEQUAL))
			continue;
		shader = &shaders[draw->shader - 1];
		if (!shader->loaded)
			continue;
		Xe_SetCullMode(xe, draw->cull);
		Xe_SetZEnable(xe, 1);
		Xe_SetZWrite(xe, 1);
		Xe_SetZFunc(xe, function);
		xe->controlpacket[3] = greater ? 0x13u : 0x03u;
		xe->controlpacket[8] = 5;   /* (RB_MODECONTROL: depth only) */
		Xe_SetShader(xe, SHADER_TYPE_VERTEX, shader->loaded, 0);
		stream_source(xe, draw->vertices_kept ? kept_piece(draw->vertex_offset) : emit_vertices,
		draw->vertices_kept ? draw->vertex_offset % KEPT_PIECE_BYTES : draw->vertex_offset, shader->stride);
		if (draw->index_count)
			Xe_SetIndices(xe, emit_indices);
		draw_game(&main_emitter, draw);   /* (the same viewport as the colour draws: their depths must agree) */
		drawn++;
	}
	xe->controlpacket[8] = 4;
	xe->controlpacket[3] = 0;
	Xe_SetZEnable(xe, 0);   /* (marks the control registers as changed) */
	/* the vertex constants back as the batch's first draw found them */
	for (reg = 0; reg < 256; reg++)
		if (memcmp(depth_first_start[reg], constants_given[0][reg], 16))
			Xe_SetVertexShaderConstantF(xe, (int)reg, depth_first_start[reg], 1);
	statistics.depth_first += (unsigned int)drawn;
}

void xenon_gpu_draw(struct xenon_gpu_recorder *r, const struct xenon_gpu_draw *draw)
{
	static int defer = -1;

	if (direct_on)
	{
		direct_other(r, draw);
		return;
	}
	gpu_peek();
	if (draw->depth_write || draw->stencil)
		visibility_copy_stale = 1;
	struct deferred_draw *entry;
	struct shader *shader, *pixel;

	if (defer < 0)
	{
		defer = setting_defer();
		printf("xgpu: draws are %s\n", defer ? "noted and handed to the GPU at the frame's end (HALO_XENON_DEFER_DRAWS=0 turns that off)" :
			"handed to the GPU as they come (HALO_XENON_DEFER_DRAWS=0, or a render size set)");
	}
	if (!defer || draw->end_frame == 1)
	{
		draw_emit(&main_emitter, draw, NULL);
		return;
	}
	if (state <= 0 || (!draw->end_frame && (draw->shader < 1 || draw->shader > (int)shader_count)))
		return;
	gpu_before_frame_write();
	if (deferred_count == DEFERRED_DRAWS || deferred_constant_count > DEFERRED_CONSTANTS - 1024)
		flush_deferred();
	if (draw->end_frame)
	{
		if (!deferred_count)
			memcpy(depth_first_start, constants_given[0], sizeof(depth_first_start));
		entry = &deferred[deferred_count++];
		entry->draw = *draw;
		entry->first_constant = deferred_constant_count;
		entry->constant_count = 0;
		return;
	}
	draw_shaders(draw, &shader, &pixel);
	if (!deferred_count)
		memcpy(depth_first_start, constants_given[0], sizeof(depth_first_start));
	entry = &deferred[deferred_count++];
	entry->draw = *draw;
	entry->first_constant = deferred_constant_count;
	recording = 1;
	draw_constants(draw, shader, pixel);
	recording = 0;
	entry->constant_count = deferred_constant_count - entry->first_constant;
	/* (its constants are the noted ones now: the places they were read from will be overwritten) */
	entry->draw.constants = entry->draw.constants_extra = entry->draw.pixel_constants = NULL;
	entry->draw.constants_changed = NULL;
}
