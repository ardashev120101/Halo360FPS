/* xenon_d3d_memo.inl: what the last draw was translated to, kept for the next one (2026-12-21). Part of xenon_d3d.inl, which includes it once the texture and pixel shader tables are there; its
structures are in xenon_d3d_convert.inl.

A draw is the game's Direct3D state turned into the console's (struct xenon_gpu_draw): the pixel shader a key of 65 words
stands for, four textures, 33 pixel constants, the tests and the blending. All of it was worked out again for every draw,
though most draws change a texture and a few vertex constants. Now:

  - the 576 bytes of render states and the 512 of texture stage states are compared with the last draw's, sixteen words at
    a time by the vector unit (xenon_memo_look). A word that differs says which part it belongs to (XENON_FOR_*): the
    shader's key, the pixel constants, the tests and blending, the five vertex constants past the game's, how textures
    are bound, or nothing the console draws. The game writes these words through macros in many files, so they are
    compared, not marked: a mark forgotten somewhere would be a wrong picture
  - a texture bound to a stage is a binding, kept in a small table by the texture's address with everything it was made
    from (xenon_binding_get)
  - only the parts that changed are made again (xenon_translate); the others are said to be the same, so that the writer
    of the commands does not look at them either (xenon_gpu_draw's `same`)

Nothing is kept past a frame: the tables of textures and shaders note in which frame an entry was last asked for, and the
texture cache's and the HUD's pictures come and go between frames. HALO_XENON_DIRECT_CHECK=1 (a measurement switch) also
makes every draw anew and compares (xenon_memo_check). */

/* ---------- which part a word of the state belongs to */

static unsigned char xenon_render_for[D3DRS_MAX], xenon_stage_for[D3DTSS_MAXSTAGES * D3DTSS_MAX];

static void xenon_memo_parts(void)
{
	static const struct { unsigned char state, part; } renders[] = {
		{ D3DRS_PSTEXTUREMODES, XENON_FOR_KEY | XENON_FOR_TEXTURES },
		{ D3DRS_ALPHATESTENABLE, XENON_FOR_KEY }, { D3DRS_ALPHAFUNC, XENON_FOR_KEY }, { D3DRS_FOGENABLE, XENON_FOR_KEY },
		{ D3DRS_FOGTABLEMODE, XENON_FOR_KEY },
		{ D3DRS_FOGCOLOR, XENON_FOR_CONSTANTS }, { D3DRS_FOGSTART, XENON_FOR_CONSTANTS }, { D3DRS_FOGEND, XENON_FOR_CONSTANTS },
		{ D3DRS_FOGDENSITY, XENON_FOR_CONSTANTS }, { D3DRS_ALPHAREF, XENON_FOR_CONSTANTS },
		{ D3DRS_ZENABLE, XENON_FOR_STATE }, { D3DRS_ZWRITEENABLE, XENON_FOR_STATE }, { D3DRS_ZFUNC, XENON_FOR_STATE },
		{ D3DRS_STENCILENABLE, XENON_FOR_STATE }, { D3DRS_STENCILFUNC, XENON_FOR_STATE }, { D3DRS_STENCILFAIL, XENON_FOR_STATE },
		{ D3DRS_STENCILZFAIL, XENON_FOR_STATE }, { D3DRS_STENCILPASS, XENON_FOR_STATE }, { D3DRS_STENCILREF, XENON_FOR_STATE },
		{ D3DRS_STENCILMASK, XENON_FOR_STATE }, { D3DRS_STENCILWRITEMASK, XENON_FOR_STATE },
		{ D3DRS_SOLIDOFFSETENABLE, XENON_FOR_STATE | XENON_FOR_EXTRA }, { D3DRS_POLYGONOFFSETZSLOPESCALE, XENON_FOR_STATE },
		{ D3DRS_POLYGONOFFSETZOFFSET, XENON_FOR_EXTRA }, { D3DRS_POINTSIZE, XENON_FOR_EXTRA },
		{ D3DRS_CULLMODE, XENON_FOR_STATE }, { D3DRS_COLORWRITEENABLE, XENON_FOR_STATE },
		{ D3DRS_ALPHABLENDENABLE, XENON_FOR_STATE }, { D3DRS_SRCBLEND, XENON_FOR_STATE }, { D3DRS_DESTBLEND, XENON_FOR_STATE },
		{ D3DRS_BLENDOP, XENON_FOR_STATE }, { D3DRS_BLENDCOLOR, XENON_FOR_STATE } };
	static const struct { unsigned char state, part; } stages[] = {
		{ D3DTSS_ADDRESSU, XENON_FOR_TEXTURES }, { D3DTSS_ADDRESSV, XENON_FOR_TEXTURES }, { D3DTSS_MAGFILTER, XENON_FOR_TEXTURES },
		{ D3DTSS_MIPMAPLODBIAS, XENON_FOR_TEXTURES },
		{ D3DTSS_ALPHAKILL, XENON_FOR_KEY }, { D3DTSS_COLORSIGN, XENON_FOR_KEY },
		{ D3DTSS_BUMPENVMAT00, XENON_FOR_CONSTANTS }, { D3DTSS_BUMPENVMAT01, XENON_FOR_CONSTANTS },
		{ D3DTSS_BUMPENVMAT10, XENON_FOR_CONSTANTS }, { D3DTSS_BUMPENVMAT11, XENON_FOR_CONSTANTS },
		{ D3DTSS_BUMPENVLSCALE, XENON_FOR_CONSTANTS }, { D3DTSS_BUMPENVLOFFSET, XENON_FOR_CONSTANTS } };
	unsigned int index, stage;

	/* (the combiners' states are the shader's key, but for the colours in them) */
	for (index = 0; index < D3DRS_PS_MAX; index++)
		xenon_render_for[index] = XENON_FOR_KEY;
	for (index = 0; index < 16; index++)
		xenon_render_for[D3DRS_PSCONSTANT0_0 + index] = XENON_FOR_CONSTANTS;
	xenon_render_for[D3DRS_PSFINALCOMBINERCONSTANT0] = xenon_render_for[D3DRS_PSFINALCOMBINERCONSTANT1] = XENON_FOR_CONSTANTS;
	for (index = 0; index < sizeof(renders) / sizeof(renders[0]); index++)
		xenon_render_for[renders[index].state] = renders[index].part;
	for (stage = 0; stage < D3DTSS_MAXSTAGES; stage++)
		for (index = 0; index < sizeof(stages) / sizeof(stages[0]); index++)
			xenon_stage_for[stage * D3DTSS_MAX + stages[index].state] = stages[index].part;
	xenon_render_for[0] |= XENON_FOR_KEY;   /* (made: xenon_memo_look asks) */
}

/* sixteen words, both on 16 bytes: whether any differs */
static inline int xenon_differ(const DWORD *a, const DWORD *b)
{
	const unsigned int *x = (const unsigned int *)a, *y = (const unsigned int *)b;
	__vector unsigned int one = vec_xor(vec_ld(0, x), vec_ld(0, y)), two = vec_xor(vec_ld(16, x), vec_ld(16, y));
	__vector unsigned int three = vec_xor(vec_ld(32, x), vec_ld(32, y)), four = vec_xor(vec_ld(48, x), vec_ld(48, y));

	return vec_any_ne(vec_or(vec_or(one, two), vec_or(three, four)), vec_splat_u32(0));
}

/* one word of the state, read where it lies. (Without this the compiler took the sixteen words out of the vectors
xenon_differ had just compared: stored on the stack and read back a word at a time, for every sixteen, different or not.
A load of what was just stored waits about 40 cycles here: 0.19 ms a frame of a30's fight; the profile of 2026-12-21) */
static inline DWORD xenon_word_at(const DWORD *place) { return *(const volatile DWORD *)place; }

/* four floats, both on 16 bytes: whether any bit differs */
static inline int xenon_differ_four(const float *a, const float *b)
{
	return vec_any_ne(vec_ld(0, (const unsigned int *)a), vec_ld(0, (const unsigned int *)b));
}

/* the parts whose words differ from the last draw's; the words are kept, and those of the key put in it */
static unsigned int xenon_memo_look(struct xenon_memo *m)
{
	unsigned int found = 0, block, index;

	if (m->frame != xenon_frame_number + 1)
	{
		/* (a frame's first draw: everything) */
		if (!xenon_render_for[0])
			xenon_memo_parts();
		m->frame = xenon_frame_number + 1;
		memcpy(m->render, D3D__RenderState, sizeof(m->render));
		memcpy(m->stage, D3D__TextureState, sizeof(m->stage));
		for (index = 0; index < D3DRS_PS_MAX; index++)
			m->key.combiner_state[index] = xenon_render_for[index] & XENON_FOR_KEY ? m->render[index] : 0;
		m->program = NULL;
		return XENON_FOR_ALL;
	}
	for (block = 0; block < D3DRS_MAX; block += 16)
	{
		if (!xenon_differ(D3D__RenderState + block, m->render + block))
			continue;
		for (index = block; index < block + 16; index++)
		{
			const DWORD word = xenon_word_at(D3D__RenderState + index);

			if (xenon_word_at(m->render + index) != word)
			{
				m->render[index] = word;
				found |= xenon_render_for[index];
				if (index < D3DRS_PS_MAX && (xenon_render_for[index] & XENON_FOR_KEY))
					m->key.combiner_state[index] = word;
			}
		}
	}
	for (block = 0; block < D3DTSS_MAXSTAGES * D3DTSS_MAX; block += 16)
	{
		const DWORD *now = &D3D__TextureState[0][0] + block;

		if (!xenon_differ(now, m->stage + block))
			continue;
		for (index = 0; index < 16; index++)
		{
			const DWORD word = xenon_word_at(now + index);

			if (xenon_word_at(m->stage + block + index) != word)
			{
				m->stage[block + index] = word;
				found |= xenon_stage_for[block + index];
			}
		}
	}
	return found;
}

/* ---------- textures */

/* a texture at a stage as the console's GPU takes it, made anew into *b, whose first half says what of. `palette`: the
stage's, for a texture that has one */
static void xenon_binding_make(struct xenon_cv *cv, struct xenon_binding *b, D3DBaseTexture *texture, const D3DPalette *palette)
{
	struct xgpu_texture_description description;
	struct xenon_texture *entry;
	int atlas;

	b->handle = 0;
	b->levels = b->address_u = b->address_v = b->filter = 0;
	b->reads_screen = b->hires = 0;
	b->keep = 1;
	b->scale[0] = b->scale[1] = b->scale[2] = b->scale[3] = 1.0f;
	xgpu_texture_describe(texture->Format, texture->Size, &description);
	b->sampler = description.cube_map ? _xgpu_sampler_cube : description.depth > 1 ? _xgpu_sampler_3d : _xgpu_sampler_2d;
	if (description.linear)
	{
		b->scale[0] = 1.0f / (float)description.width;
		b->scale[1] = 1.0f / (float)description.height;
	}
	/* (one the game draws into; the picture shown last; the screen, or the hidden picture the screen effects use; one it
	draws into that the console does not; the high-res text's glyphs) */
	b->handle = xenon_target_texture(texture->Data);
	if (b->handle)
		b->levels = (unsigned char)description.levels;
	else if (device.front_buffer.Data && texture->Data == device.front_buffer.Data)
	{
		/* (xenon_d3d_last.inl: made as the frame before ended, so no copy now) */
		b->handle = xenon_gpu_screen_copy();
		b->levels = 1;
	}
	else if (xenon_targets_wanted() >= 4 && description.linear && (texture->Data == device.back_buffer.Data ||
		xenon_hidden_picture(texture->Data, texture->Format, texture->Size)) && xenon_gpu_screen_copy())
	{
		b->handle = xenon_gpu_screen_copy();
		b->levels = 1;
		b->reads_screen = 1;
	}
	else if (xgpu_render_target_find(texture->Data))
	{
		xenon_skips[_xenon_skip_target_stage]++;
		b->sampler = _xgpu_sampler_2d;
		return;
	}
	else if ((atlas = xenon_text_atlas(cv, texture->Data)) != 0)
		b->handle = atlas;
	else
	{
		/* (3D textures, 2026-12-03: their third addressing is taken to be the first's, as in all the game's uses) */
		if (b->sampler == _xgpu_sampler_3d)
		{
			xenon_skips[_xenon_skip_volume_stage]++;
			if (!xenon_fix(2))
				return;
		}
		entry = xenon_texture_get(cv, (const DWORD *)texture, palette && palette->Data ?
			(const D3DCOLOR *)PLATFORM_PHYSICAL_TO_VIRTUAL(palette->Data) : NULL);
		/* (the game changes palettes in place, and the pixels of textures its cache does not hold: those are looked at for
		every draw, xenon_texture_get) */
		b->keep = entry && entry->cache_generation &&
			((texture->Format & D3DFORMAT_FORMAT_MASK) >> D3DFORMAT_FORMAT_SHIFT) != 0x0b;
		if (!entry)
			return;
		b->handle = entry->handle;
		b->address_u = (unsigned char)(b->states >> 8);
		b->address_v = (unsigned char)(b->states >> 16);
		b->filter = (unsigned char)(b->states >> 24);
		/* (a high-res HUD texture, 2026-12-04: filtered whatever the game asks, as the Mac's configure_sampler does; at
		stage 0 the meter's coverage and exact thresholds go into the pixel shader's text, and the texture's size into
		the scale's last two numbers, where the rewritten threshold read finds it)
		*/
		if (entry->hires)
		{
			b->filter = 1;
			b->hires = entry->hires;
			b->scale[2] = (float)entry->width;
			b->scale[3] = (float)entry->height;
		}
		return;
	}
	b->address_u = (unsigned char)(b->states >> 8);
	b->address_v = (unsigned char)(b->states >> 16);
	b->filter = (unsigned char)(b->states >> 24);
}

/* how a stage's texture is filtered, as struct xenon_gpu_draw's `filter` wants it (xbox360/graphics/xgpu.h): smooth or not, and above
that by how much another level than the one that fits is taken. Only the game's water asks for one (0.2 and 0.6 of a level larger, so that its
ripples show further out); until 2026-12-23 it was left out, and the sea of The Silent Cartographer lay smooth where the Mac's has ripples */
static inline unsigned int xenon_smoothing(const DWORD *states)
{
	unsigned int smooth = states[D3DTSS_MAGFILTER] != D3DTEXF_POINT;

	if (states[D3DTSS_MIPMAPLODBIAS])
	{
		const float levels = dword_to_float(states[D3DTSS_MIPMAPLODBIAS]) * 32.0f;
		int bias = (int)(levels < 0.0f ? levels - 0.5f : levels + 0.5f);

		bias = bias < -64 ? -64 : bias > 63 ? 63 : bias;
		smooth |= (unsigned int)(bias & 0x7F) << 1;
	}
	return smooth;
}

/* the texture at a stage: from the table when nothing it was made from has changed since, in this frame */
static const struct xenon_binding *xenon_binding_get(struct xenon_cv *cv, int stage)
{
	static const struct xenon_binding none = { .sampler = _xgpu_sampler_none, .scale = { 1.0f, 1.0f, 1.0f, 1.0f } };
	static const struct xenon_binding none_flat = { .sampler = _xgpu_sampler_2d, .scale = { 1.0f, 1.0f, 1.0f, 1.0f } };
	struct xenon_memo *m = &cv->memo;
	D3DBaseTexture *texture = recording.textures[stage];
	const DWORD *states = D3D__TextureState[stage];
	const unsigned int mode = (unsigned int)stage_texture_mode(stage);
	struct xenon_binding *b;
	unsigned int how, others;

	if (!texture || !texture->Data || mode == 0 || mode == 0x04 || mode == 0x05 || mode == 0x11)
		return mode == 0x11 ? &none_flat : &none;
	how = mode | (unsigned int)xenon_address(states[D3DTSS_ADDRESSU]) << 8 | (unsigned int)xenon_address(states[D3DTSS_ADDRESSV]) << 16 |
		xenon_smoothing(states) << 24;
	/* (the HUD's pictures made or gone, and the pictures the game draws into: numbers that only grow) */
	others = (unsigned int)(xenon_hudpics_changes + xenon_targets_known);
	b = &m->bindings[((unsigned int)(unsigned long)texture >> 4 ^ (unsigned int)(unsigned long)texture >> 11 ^ how >> 5) % XENON_BINDINGS];
	if (b->texture == texture && b->data == texture->Data && b->format == texture->Format && b->size == texture->Size &&
		b->states == how && b->frame == m->frame && b->generation == (unsigned int)xenon_texture_cache_generation &&
		b->write_serial == (unsigned int)xenon_texture_write_serial && b->others == others)
		return b;
	b->texture = texture;
	b->data = texture->Data;
	b->format = texture->Format;
	b->size = texture->Size;
	b->states = how;
	b->generation = (unsigned int)xenon_texture_cache_generation;
	b->write_serial = (unsigned int)xenon_texture_write_serial;
	b->others = others;
	xenon_tables_enter();
	xenon_binding_make(cv, b, texture, recording.palettes[stage]);
	xenon_tables_leave();
	b->frame = b->keep ? m->frame : 0;
	m->counts.bindings++;
	return b;
}

/* ---------- the parts */

/* which pixel shader draws: the key from the state as it is (as prepare_draw makes it), and the handle for it */
static void xenon_make_shader(struct xenon_cv *cv, const struct xenon_program *program)
{
	struct xenon_memo *m = &cv->memo;
	struct nv2a_pixel_shader_key *key = &m->key;
	const DWORD *rs = D3D__RenderState;
	const struct xenon_hudcode_cell *code_cell = NULL;
	static int shortening = -1;
	unsigned int variant = 0;
	int stage;

	key->texture_modes = rs[D3DRS_PSTEXTUREMODES];
	/* (only with the meter's blend, as prepare_draw: hud_hires.h, nv2a_pixel_shader_key) */
	key->coverage_alpha = (m->hires & 2) && rs[D3DRS_ALPHABLENDENABLE] && rs[D3DRS_SRCBLEND] == D3DBLEND_CONSTANTCOLOR &&
		rs[D3DRS_DESTBLEND] == D3DBLEND_SRCALPHA;
	key->point_threshold = (m->hires & 4) && key->coverage_alpha;
	key->alpha_test_function = rs[D3DRS_ALPHATESTENABLE] ? rs[D3DRS_ALPHAFUNC] : 0;
	key->fog_enable = rs[D3DRS_FOGENABLE] != 0;
	key->source_blend = source_blend_in_shader();
	key->fog_table_mode = (unsigned char)rs[D3DRS_FOGTABLEMODE];
	/* (for xbox360/graphics's depth-first pass: a draw whose shader throws pixels away is not a solid surface: an alpha test,
	an alpha kill, or a stage in the clip-plane texture mode, 5 (nv2a_psh.c), which cuts pixels away by their texture
	coordinates: the vehicle level's sea went pink without this, 2026-12-01) */
	cv->draw.discards = key->alpha_test_function != 0;
	for (stage = 0; stage < D3DTSS_MAXSTAGES; stage++)
	{
		key->alpha_kill[stage] = D3D__TextureState[stage][D3DTSS_ALPHAKILL] == D3DTALPHAKILL_ENABLE;
		key->color_sign[stage] = (unsigned char)((D3D__TextureState[stage][D3DTSS_COLORSIGN] >> 28) & 0xf);
		cv->draw.discards = cv->draw.discards || key->alpha_kill[stage] || stage_texture_mode(stage) == 5;
	}
	if (shortening < 0)
	{
		const char *setting = getenv("HALO_XENON_SHORT_SHADERS");

		shortening = setting && setting[0] == '1';
	}
	if (shortening)
	{
		/* (bit 8: without the range clamps that can never do anything; true of every draw) */
		variant |= 0x100;
		for (stage = 0; stage < D3DTSS_MAXSTAGES; stage++)
		{
			/* (only a plain 2D stage's line has the work to leave out) */
			if (key->sampler_type[stage] != _xgpu_sampler_2d || stage_texture_mode(stage) != 1)
				continue;
			if (program && !(program->writes_fourth & (1u << stage)))
				variant |= 1u << stage;
			if (m->scale[stage][0] == 1.0f && m->scale[stage][1] == 1.0f)
				variant |= 16u << stage;
		}
	}
	/* (the HUD drawn with code: the code variant of the cell under the draw, never shortened; its table after the game's
	33 constants: xenon_hudcode.h) */
	cv->draw.pixel_constant_count = 0;
	xenon_hudcode_sheet = m->hires >> 3;
	if (xenon_hudcode_sheet)
		code_cell = xenon_hudcode_cell(cv, xenon_hudcode_sheet, m->scale[0]);
	if (code_cell && code_cell->rows <= 192)
	{
		static unsigned char said[128];

		variant = (unsigned int)code_cell->code << 9;
		memcpy(cv->pixel_constants[XENON_GPU_PIXEL_CONSTANTS], code_cell->table, (size_t)code_cell->rows * 16);
		cv->draw.pixel_constant_count = (unsigned short)(XENON_GPU_PIXEL_CONSTANTS + code_cell->rows);
		if (!said[code_cell->code & 127])
		{
			said[code_cell->code & 127] = 1;
			platform_log("xgpu: hud code %d (%s %d, map texels %d,%d to %d,%d) drawn by code",
				code_cell->code, code_cell->tag, code_cell->bitmap, code_cell->x0, code_cell->y0, code_cell->x1, code_cell->y1);
		}
	}
	cv->draw.pixel_shader = m->loading_screen ? loading_screen_shader(key) : 0;
	if (!cv->draw.pixel_shader)
		cv->draw.pixel_shader = xenon_pixel_shader_get(key, variant, program);
}

/* the pixel shader's constants the game gives */
static void xenon_make_constants(struct xenon_cv *cv)
{
	float (*constants)[4] = cv->pixel_constants;
	const DWORD *rs = D3D__RenderState;
	int stage;

	for (stage = 0; stage < 8; stage++)
	{
		color_to_vec4(rs[D3DRS_PSCONSTANT0_0 + stage], constants[stage]);
		color_to_vec4(rs[D3DRS_PSCONSTANT1_0 + stage], constants[8 + stage]);
	}
	color_to_vec4(rs[D3DRS_PSFINALCOMBINERCONSTANT0], constants[16]);
	color_to_vec4(rs[D3DRS_PSFINALCOMBINERCONSTANT1], constants[17]);
	color_to_vec4(rs[D3DRS_FOGCOLOR], constants[18]);
	constants[19][0] = dword_to_float(rs[D3DRS_FOGSTART]);
	constants[19][1] = dword_to_float(rs[D3DRS_FOGEND]);
	constants[19][2] = dword_to_float(rs[D3DRS_FOGDENSITY]);
	constants[20][0] = (float)(rs[D3DRS_ALPHAREF] & 0xff);
	for (stage = 0; stage < D3DTSS_MAXSTAGES; stage++)
	{
		const DWORD *state = D3D__TextureState[stage];

		constants[21 + stage][0] = dword_to_float(state[D3DTSS_BUMPENVMAT00]);
		constants[21 + stage][1] = dword_to_float(state[D3DTSS_BUMPENVMAT01]);
		constants[21 + stage][2] = dword_to_float(state[D3DTSS_BUMPENVMAT10]);
		constants[21 + stage][3] = dword_to_float(state[D3DTSS_BUMPENVMAT11]);
		constants[25 + stage][0] = dword_to_float(state[D3DTSS_BUMPENVLSCALE]);
		constants[25 + stage][1] = dword_to_float(state[D3DTSS_BUMPENVLOFFSET]);
		memcpy(constants[29 + stage], cv->memo.scale[stage], 16);
	}
}

/* depth, stencil, culling, the channels kept and blending (as apply_raster_state). The Xbox's render states hold OpenGL's
numbers: comparisons from 0x200, blend factors from 0x300 and 0x8001, windings 0x900 and 0x901 */
static void xenon_make_state(struct xenon_cv *cv)
{
	struct xenon_gpu_draw *draw = &cv->draw;
	const DWORD *rs = D3D__RenderState;

	draw->depth_test = rs[D3DRS_ZENABLE] != 0;
	draw->depth_write = draw->depth_test && rs[D3DRS_ZWRITEENABLE];
	{
		unsigned long function = rs[D3DRS_ZFUNC] ? (rs[D3DRS_ZFUNC] - 0x200) & 7 : 0;

		/* (reversed depth: nearer is greater; less 1, less-equal 3, greater 4, greater-equal 6) */
		if (xgpu_reversed_depth)
			function = function == 1 ? 4 : function == 3 ? 6 : function == 4 ? 1 : function == 6 ? 3 : function;
		/* (experiment, HALO_XENON_EQUAL_DEPTH=0: "equal" drawn as "nearer or equal") */
		{
			static int relaxed = -1;

			if (relaxed < 0)
			{
				const char *setting = getenv("HALO_XENON_EQUAL_DEPTH");

				relaxed = setting && setting[0] == '0';
			}
			if (relaxed && function == 2)
				function = xgpu_reversed_depth ? 6 : 3;
		}
		draw->depth_function = (unsigned char)function;
	}
	/* (2026-12-03: without it the world was drawn over the first-person weapon, and the weapon's own
	see-through parts, its ammunition display among them, were drawn twice) */
	draw->stencil = rs[D3DRS_STENCILENABLE] != 0 && xenon_fix(4);
	draw->stencil_function = draw->stencil_fail = draw->stencil_depth_fail = draw->stencil_pass = 0;
	draw->stencil_reference = draw->stencil_mask = draw->stencil_write_mask = 0;
	if (draw->stencil)
	{
		static const struct { unsigned short gl; unsigned char xe; } operations[] = {
			{ 0x1E00, 0 }, { 0, 1 }, { 0x1E01, 2 }, { 0x1E02, 3 }, { 0x1E03, 4 }, { 0x150A, 5 }, { 0x8507, 6 }, { 0x8508, 7 } };
		unsigned long index;

		draw->stencil_function = (unsigned char)(rs[D3DRS_STENCILFUNC] ? (rs[D3DRS_STENCILFUNC] - 0x200) & 7 : 0);
		for (index = 0; index < sizeof(operations) / sizeof(operations[0]); index++)
		{
			if (operations[index].gl == rs[D3DRS_STENCILFAIL])
				draw->stencil_fail = operations[index].xe;
			if (operations[index].gl == rs[D3DRS_STENCILZFAIL])
				draw->stencil_depth_fail = operations[index].xe;
			if (operations[index].gl == rs[D3DRS_STENCILPASS])
				draw->stencil_pass = operations[index].xe;
		}
		draw->stencil_reference = (unsigned char)rs[D3DRS_STENCILREF];
		draw->stencil_mask = (unsigned char)rs[D3DRS_STENCILMASK];
		draw->stencil_write_mask = (unsigned char)rs[D3DRS_STENCILWRITEMASK];
	}
	/* (2026-12-03: a z bias's slope part, as apply_raster_state's glPolygonOffset; its constant part is the
	vertex shader's, xenon_make_extra. Without it decals on a steep surface lost the depth test in stripes) */
	draw->depth_slope = 0.0f;
	if (rs[D3DRS_SOLIDOFFSETENABLE] && xenon_fix(128))
	{
		const float across = cv->memo.place.across, down = cv->memo.place.down;

		/* (the screen's pixels to a game's pixel: a small picture has one) */
		draw->depth_slope = dword_to_float(rs[D3DRS_POLYGONOFFSETZSLOPESCALE]) *
			(xenon_into.target ? 1.0f : across > down ? across : down);
		if (xgpu_reversed_depth)
			draw->depth_slope = -draw->depth_slope;
	}
	/* (the winding the cull mode names is the one not drawn; libxenon: none 0, clockwise 2, counter-clockwise 6) */
	draw->cull = rs[D3DRS_CULLMODE] == D3DCULL_NONE ? 0 : rs[D3DRS_CULLMODE] == 0x900 ? 2 : 6;
	draw->blend = rs[D3DRS_ALPHABLENDENABLE] != 0;
	draw->blend_source = draw->blend_destination = draw->blend_operation = 0;
	draw->blend_color = 0;
	/* (the colour write mask, as apply_raster_state: the console keeps or writes red, green and blue together) */
	draw->keep_color = !(rs[D3DRS_COLORWRITEENABLE] &
		(D3DCOLORWRITEENABLE_RED | D3DCOLORWRITEENABLE_GREEN | D3DCOLORWRITEENABLE_BLUE));
	draw->keep_alpha = !(rs[D3DRS_COLORWRITEENABLE] & D3DCOLORWRITEENABLE_ALPHA);
	/* (experiment, HALO_XENON_BLEND=0: every draw opaque, its depth test "nearer or equal") */
	{
		static int opaque = -1;

		if (opaque < 0)
		{
			const char *setting = getenv("HALO_XENON_BLEND");

			opaque = setting && setting[0] == '0';
		}
		if (opaque)
		{
			draw->blend = 0;
			draw->depth_function = xgpu_reversed_depth ? 6 : 3;
			draw->depth_write = 1;
		}
	}
	if (draw->blend)
	{
		static const struct { unsigned short gl; unsigned char xe; } factors[] = {
			{ 0, 0 }, { 1, 1 }, { 0x300, 4 }, { 0x301, 5 }, { 0x302, 6 }, { 0x303, 7 }, { 0x304, 10 }, { 0x305, 11 },
			{ 0x306, 8 }, { 0x307, 9 }, { 0x308, 16 }, { 0x8001, 12 }, { 0x8002, 13 }, { 0x8003, 14 }, { 0x8004, 15 } };
		unsigned long index;
		GLenum equation = blend_equation(rs[D3DRS_BLENDOP]);

		draw->blend_source = 1;
		for (index = 0; index < sizeof(factors) / sizeof(factors[0]); index++)
		{
			if (factors[index].gl == rs[D3DRS_SRCBLEND])
				draw->blend_source = factors[index].xe;
			if (factors[index].gl == rs[D3DRS_DESTBLEND])
				draw->blend_destination = factors[index].xe;
		}
		/* (libxenon: add 0, subtract 1, min 2, max 3, reverse subtract 4) */
		draw->blend_operation = equation == GL_FUNC_SUBTRACT ? 1 : equation == GL_MIN ? 2 : equation == GL_MAX ? 3 :
			equation == GL_FUNC_REVERSE_SUBTRACT ? 4 : 0;
		/* (2026-12-04) min and max take the plain colours. OpenGL ignores the blend factors there
		(Khronos glBlendEquation, shown); the Xbox is inferred to do the same (its D3DBLENDOP_MIN and
		MAX are GL's values, xdk_pdb.h; nothing ran on an Xbox). This GPU multiplies by them first:
		a shield hit's screen flash ("max", source factor one minus the screen, destination factor
		one minus the flash's colour) turned the whole view green on the console and left it as it
		was on the Mac. Max is shown on the console; min is not tested there. */
		if (draw->blend_operation == 2 || draw->blend_operation == 3)
		{
			draw->blend_source = 1;
			draw->blend_destination = 1;
		}
		draw->blend_color = (unsigned int)rs[D3DRS_BLENDCOLOR];
	}
}

/* vertex constants 192 to 196: the step to the whole picture (xenon_view_place.h), the point size with the menus' shift, the
height fade, the z bias's constant part */
static void xenon_make_extra(struct xenon_cv *cv)
{
	float (*constants)[4] = cv->submit_constants;
	const struct xenon_view_place *const place = &cv->memo.place;

	memcpy(constants[0], recording.viewport_scale, 16);
	memcpy(constants[1], recording.viewport_offset, 16);
	constants[0][0] = place->scale[0];
	constants[0][1] = place->scale[1];
	constants[1][0] = place->offset[0];
	constants[1][1] = place->offset[1];
	/* (a 16x16 level is the top right quarter of a 32x32 picture: xbox360/graphics/xgpu.c) */
	if (xenon_into.target && xenon_into.level == 3)
	{
		int axis;

		for (axis = 0; axis < 2; axis++)
		{
			constants[1][axis] -= constants[0][axis];
			constants[0][axis] *= 2.0f;
		}
	}
	constants[2][0] = D3D__RenderState[D3DRS_POINTSIZE] ? dword_to_float(D3D__RenderState[D3DRS_POINTSIZE]) : 1.0f;
	constants[2][1] = (float)ui_offset;
	memcpy(constants[3], height_fade_value, 16);
	constants[4][0] = xgpu_reversed_depth && D3D__RenderState[D3DRS_SOLIDOFFSETENABLE] && recording.viewport_scale[2] != 0.0f ?
		-dword_to_float(D3D__RenderState[D3DRS_POLYGONOFFSETZOFFSET]) / recording.viewport_scale[2] : 0.0f;
}

/* ---------- a draw's state, brought up to date */

/* cv->draw as the game's state is now, for a draw with this vertex program; what of it changed since the last draw handed
over is in the memo's `owed` (xenon_hand_over) */
static void xenon_translate(struct xenon_cv *cv, const struct xenon_program *program)
{
	struct xenon_memo *m = &cv->memo;
	struct xenon_gpu_draw *draw = &cv->draw;
	unsigned int found = xenon_memo_look(m) | m->again;
	const int bump = mcc_environment_shader_active() != 0;
	int stage;

	m->again = 0;
	draw->copy_screen = 0;
	for (stage = 0; stage < D3DTSS_MAXSTAGES; stage++)
	{
		const struct xenon_binding *b = xenon_binding_get(cv, stage);

		draw->textures[stage] = b->handle;
		draw->stage_levels[stage] = b->levels;
		draw->address_u[stage] = b->address_u;
		draw->address_v[stage] = b->address_v;
		draw->filter[stage] = b->filter;
		draw->copy_screen |= b->reads_screen;
		if (m->key.sampler_type[stage] != b->sampler)
		{
			m->key.sampler_type[stage] = b->sampler;
			found |= XENON_FOR_KEY;
		}
		if (xenon_differ_four(m->scale[stage], b->scale))
		{
			/* (the shader's shortened variant looks at it too) */
			memcpy(m->scale[stage], b->scale, 16);
			found |= XENON_FOR_KEY | XENON_FOR_CONSTANTS;
		}
		if (!stage && m->hires != b->hires)
		{
			m->hires = b->hires;
			found |= XENON_FOR_KEY;
		}
	}
	/* (the HUD drawn with code: which code depends on where in the sheet the draw is. Never kept, nor what follows it. And
	the meter's blend is part of its shader's key) */
	if (m->hires >> 3 || draw->pixel_constant_count)
		found |= XENON_FOR_KEY | XENON_FOR_CONSTANTS;
	if ((m->hires & 2) && (found & XENON_FOR_STATE))
		found |= XENON_FOR_KEY;
	if (m->key.mcc_bump_attenuation != bump)
	{
		m->key.mcc_bump_attenuation = (unsigned char)bump;
		found |= XENON_FOR_KEY;
	}
	if (m->loading_screen != device.loading_screen)
	{
		m->loading_screen = device.loading_screen;
		found |= XENON_FOR_KEY;
	}
	if (program != m->program)
	{
		if (!m->program || program->writes_fourth != m->program->writes_fourth)
			found |= XENON_FOR_KEY;
		m->program = program;
	}
	if (xenon_differ_four(m->viewport[0], recording.viewport_scale) || xenon_differ_four(m->viewport[1], recording.viewport_offset) ||
		m->target != xenon_into.target || m->level != xenon_into.level || m->surface != xenon_into.surface)
	{
		xenon_view_now(&m->place);
		m->view_from = m->place.part ? view_corner(m->place.rectangle[0], m->place.rectangle[1]) : 0;
		m->view_to = m->place.part ? view_corner(m->place.rectangle[2], m->place.rectangle[3]) : 0;
		m->surface = xenon_into.surface;
		memcpy(m->viewport[0], recording.viewport_scale, 16);
		memcpy(m->viewport[1], recording.viewport_offset, 16);
		m->target = xenon_into.target;
		m->level = xenon_into.level;
		found |= XENON_FOR_STATE | XENON_FOR_EXTRA;
	}
	if (xenon_differ_four(m->fade, height_fade_value) || m->ui_offset != ui_offset)
	{
		memcpy(m->fade, height_fade_value, 16);
		m->ui_offset = ui_offset;
		found |= XENON_FOR_EXTRA;
	}
	if (found & XENON_FOR_KEY)
	{
		xenon_make_shader(cv, program);
		m->counts.shaders++;
	}
	if (found & XENON_FOR_CONSTANTS)
	{
		xenon_make_constants(cv);
		m->owed |= XENON_GPU_SAME_PIXEL_CONSTANTS;
		m->counts.constants++;
	}
	if (found & XENON_FOR_STATE)
	{
		xenon_make_state(cv);
		m->owed |= XENON_GPU_SAME_STATE;
		m->counts.states++;
	}
	if (found & XENON_FOR_EXTRA)
	{
		xenon_make_extra(cv);
		m->owed |= XENON_GPU_SAME_EXTRA;
	}
	draw->target = xenon_into.target;
	draw->target_level = (unsigned char)xenon_into.level;
	draw->shader = program->shader;
	draw->constants = &recording.constants[0][0];
	draw->constants_new = xenon_constants_new;
	draw->constants_changed = NULL;
	draw->constants_extra = &cv->submit_constants[0][0];
	draw->pixel_constants = &cv->pixel_constants[0][0];
	m->counts.draws++;
}

/* (no draw is made twice) */
#define xenon_stretch_open() 0
#define xenon_stretch_draw(begins, immediate, indexed) ((void)0)

/* ---------- the draw */

static BOOL xenon_checking(void)
{
	return FALSE;
}

/* the draws of one frame in the log (HALO_XENON_SHOT, D-pad down) */
static void xenon_trace_draw(const struct xenon_gpu_draw *draw, unsigned long program_id)
{
	int stage;
	char text[200];
	unsigned long at = 0;

	text[0] = 0;
	for (stage = 0; stage < 4; stage++)
	{
		D3DBaseTexture *texture = recording.textures[stage];
		DWORD first = 0;

		if (texture && texture->Data)
			memcpy(&first, PLATFORM_PHYSICAL_TO_VIRTUAL(texture->Data), 4);
		/* (stage: mode, format word, c if Direct3D created it, the console's handle, its first four bytes) */
		at += (unsigned long)snprintf(text + at, sizeof(text) - at, " %d:m%lx:%08lx%s:h%d:%08lx", stage, stage_texture_mode(stage),
			texture ? (unsigned long)texture->Format : 0, texture && (texture->Common & D3DCOMMON_D3DCREATED) ? "c" : "",
			draw->textures[stage], (unsigned long)first);
	}
	platform_log("xenon: draw: program %lu prim %d x%u verts %u%s ps %d z%d%d f%d cull %d blend %d %d>%d op%d mask %lx",
		program_id, draw->primitive, draw->primitive_count, draw->vertex_count, draw->vertices_kept ? "k" : "", draw->pixel_shader,
		draw->depth_test, draw->depth_write, draw->depth_function, draw->cull, draw->blend, draw->blend_source, draw->blend_destination,
		draw->blend_operation, (unsigned long)D3D__RenderState[D3DRS_COLORWRITEENABLE]);
	platform_log("xenon: draw:  textures%s", text);
	platform_log("xenon: draw:  pixel constants c0 %08lx %08lx %08lx c1 %08lx %08lx %08lx final %08lx %08lx; combiners %lx; alpha test %lx/%lx ref %lx",
		(unsigned long)D3D__RenderState[D3DRS_PSCONSTANT0_0], (unsigned long)D3D__RenderState[D3DRS_PSCONSTANT0_0 + 1],
		(unsigned long)D3D__RenderState[D3DRS_PSCONSTANT0_0 + 2], (unsigned long)D3D__RenderState[D3DRS_PSCONSTANT1_0],
		(unsigned long)D3D__RenderState[D3DRS_PSCONSTANT1_0 + 1], (unsigned long)D3D__RenderState[D3DRS_PSCONSTANT1_0 + 2],
		(unsigned long)D3D__RenderState[D3DRS_PSFINALCOMBINERCONSTANT0], (unsigned long)D3D__RenderState[D3DRS_PSFINALCOMBINERCONSTANT1],
		(unsigned long)D3D__RenderState[D3DRS_PSCOMBINERCOUNT], (unsigned long)D3D__RenderState[D3DRS_ALPHATESTENABLE],
		(unsigned long)D3D__RenderState[D3DRS_ALPHAFUNC], (unsigned long)D3D__RenderState[D3DRS_ALPHAREF]);
}

/* a draw whose vertices and indices are in place (in cv->draw): its state, and the draw to the console's GPU */
/* the part of the screen the draws of this thread are kept to (light_bounds.h; xenon_d3d_direct.inl), as the draw's
description has it. to 0: all of it */
static RECORDER_LOCAL struct { unsigned int from, to; } xenon_bounds;
/* the draws of this thread are the sky's, drawn after what hides it (sky_behind.h) */
static RECORDER_LOCAL int xenon_behind;
/* since the last line: a light's or its shine's passes, a shadow's laying on the level; how many of them were over the whole
picture, and the pixels of the rectangles in all */
static struct xenon_bounds_count { unsigned long passes, whole, screen; unsigned long long pixels; } xenon_light_count, xenon_shadow_count,
	xenon_rows_count;   /* (and parts of a film's picture kept between its bars) */

static void xenon_bounds_say(const char *what, struct xenon_bounds_count *count)
{
	if (count->passes)
		platform_log("xenon: %s: %lu passes kept to the part of the picture they reach, %.1f%% of it on average; %lu over the whole of it",
			what, count->passes, (double)count->pixels * 100.0 / count->screen / count->passes, count->whole);
	memset(count, 0, sizeof(*count));
}

static void xenon_submit(struct xenon_cv *cv, const struct xenon_program *entry, unsigned long program_id)
{
	struct xenon_memo *m = &cv->memo;
	struct xenon_gpu_draw *draw = &cv->draw;

	xenon_translate(cv, entry);
	if (xenon_trace)
		xenon_trace_draw(draw, program_id);
	if (draw->shader != m->shader || draw->pixel_shader != m->pixel_shader)
	{
		m->shader = draw->shader;
		m->pixel_shader = draw->pixel_shader;
		m->owed |= XENON_GPU_SAME_SHADERS;
	}
	draw->same = ~m->owed;
	m->owed = 0;
	/* (a light's rectangle lies within its view) */
	draw->scissor_from = xenon_bounds.to ? xenon_bounds.from : m->view_from;
	draw->scissor_to = xenon_bounds.to ? xenon_bounds.to : m->view_to;
	if (__builtin_expect(xenon_behind, 0))
	{
		/* (at the farthest depth, where nothing nearer has been drawn; its own tests are kept for the next draw) */
		const unsigned char test = draw->depth_test, write = draw->depth_write, function = draw->depth_function;

		draw->depth_test = 1;
		draw->depth_write = 0;
		draw->depth_function = 6;        /* (not nearer than what is there: depth is kept with 0 the farthest) */
		draw->behind = 1;
		draw->same &= ~(unsigned int)XENON_GPU_SAME_STATE;
		xenon_gpu_draw(cv->gpu, draw);
		draw->depth_test = test;
		draw->depth_write = write;
		draw->depth_function = function;
		draw->behind = 0;
		m->owed |= XENON_GPU_SAME_STATE;
		xenon_drawn++;
		return;
	}
	xenon_gpu_draw(cv->gpu, draw);
	xenon_drawn++;
}

/* every 600 frames (the game's thread, no part being recorded): how much was made anew, by every recorder */
static void xenon_memo_say(void)
{
	unsigned long all = 0, shaders = 0, constants = 0, states = 0, bindings = 0, others = 0, looked = 0;
	DWORD data = 0, format = 0;
	double draws;
	int one;

	for (one = 0; one < XENON_RECORDERS; one++)
		if (xenon_cvs[one])
		{
			struct xenon_memo *m = &xenon_cvs[one]->memo;

			all += m->counts.draws;
			others += one ? m->counts.draws : 0;
			shaders += m->counts.shaders;
			constants += m->counts.constants;
			states += m->counts.states;
			bindings += m->counts.bindings;
			looked += m->counts.looked;
			if (m->counts.looked)
				data = m->counts.looked_data, format = m->counts.looked_format;
			memset(&m->counts, 0, sizeof(m->counts));
		}
	draws = all ? (double)all : 1.0;
	platform_log("xenon: kept between draws: %lu draws (%.0f%% by the loops, in %lu parts, %lu pieces from the heap); made anew: the "
		"shader for %.0f%%, pixel constants %.0f%%, tests and blending %.0f%%, bindings %.2f a draw", all, 100.0 * others / draws,
		xenon_part_counts.parts, xenon_part_counts.spilled, 100.0 * shaders / draws, 100.0 * constants / draws,
		100.0 * states / draws, bindings / draws);
	xenon_bounds_say("moving lights, their light and their shine", &xenon_light_count);
	xenon_bounds_say("shadows laid on the level", &xenon_shadow_count);
	xenon_bounds_say("a film's see-through things, fog and flares", &xenon_rows_count);
	if (looked)
		platform_log("xenon: textures the game's cache does not hold, their pixels looked at again: %.3f a draw; one is at %08lx, format "
			"%08lx", looked / draws, (unsigned long)data, (unsigned long)format);
	xenon_part_counts.parts = xenon_part_counts.spilled = 0;
}
