/* xgpu_state.inl: a draw's state: constants, literals, its shaders.
   Part of xbox360/graphics/xgpu.c, which #includes it at its end: not compiled on its own. One translation unit,
   so the layer's file-scope variables stay static and GCC addresses them as before;
   they, the types and the #defines are in xgpu.c. */

/* (the stretch rectangle's vertex shader has put its own numbers in some registers: not what was given any more) */
static void small_forget_constants(void)
{
	unsigned int index;

	all_given = 0;
	memset(constants_given[1][0], 0xFF, 16);   /* (and the flat pixel shader's one register) */
	for (index = 0; index < blit_frag_constant_count; index++)
		memset(constants_given[1][blit_frag_constants[index].index], 0xFF, 16);
	for (index = 0; index < blit_vert_constant_count; index++)
		memset(constants_given[0][blit_vert_constants[index].index], 0xFF, 16);
}

static void set_constants(int pixel, unsigned int first, const float *values, unsigned int count)
{
	unsigned int index, run = 0;

	if (first + count > 256)
		return;
	for (index = 0; index <= count; index++)
	{
		int changed = index < count && (!constants_known[pixel][first + index] ||
			memcmp(constants_given[pixel][first + index], values + index * 4, 16));

		if (changed)
		{
			memcpy(constants_given[pixel][first + index], values + index * 4, 16);
			constants_known[pixel][first + index] = 1;
			run++;
			continue;
		}
		if (run)
		{
			if (recording)
			{
				unsigned int one;

				for (one = index - run; one < index && deferred_constant_count < DEFERRED_CONSTANTS; one++)
				{
					deferred_constants[deferred_constant_count].pixel = (unsigned char)pixel;
					deferred_constants[deferred_constant_count].reg = (unsigned char)(first + one);
					memcpy(deferred_constants[deferred_constant_count].value, values + one * 4, 16);
					deferred_constant_count++;
				}
			}
			else if (pixel)
				Xe_SetPixelShaderConstantF(xe, (int)(first + index - run), values + (index - run) * 4, (int)run);
			else
				Xe_SetVertexShaderConstantF(xe, (int)(first + index - run), values + (index - run) * 4, (int)run);
			statistics.constant_groups++;
			run = 0;
		}
	}
}

static void set_literals(const struct shader *shader, int pixel)
{
	unsigned int index;

	for (index = 0; index < shader->literal_count && index < MAXIMUM_LITERALS; index++)
	{
		const unsigned char *literal = shader->literals + index * 20;
		float value[4];

		memcpy(value, literal + 4, 16);   /* (the file is in the console's byte order) */
		set_constants(pixel, be32(literal), value, 1);
	}
}

/* the pixel shader a draw uses: its own, or the plain one */
static struct shader *draw_pixel_shader(const struct xenon_gpu_draw *draw)
{
	struct shader *pixel = draw->pixel_shader >= 1 && draw->pixel_shader <= (int)shader_count ?
		&shaders[draw->pixel_shader - 1] : plain;

	return !pixel->loaded || pixel->stage != 1 ? plain : pixel;
}

/* whether a pixel shader sets its pixels' depth itself (the game's z-sprites: game/source/platform/graphics/nv2a_psh.c,
   replaces_depth): bit 27 of SQ_PROGRAM_CNTL in its own header, ps_export_mode 3, which the GPU needs to take
   that depth at all. The stand-in and the trimmed shaders answer for themselves */
static int sets_depth(const struct shader *pixel)
{
	return pixel->loaded->program_control >> 27 & 1;
}

/* (HALO_XENON_TRIM, read once by the drawing layer's thread) */
static int trim_wanted = -1;

static void trim_read(void)
{
	if (trim_wanted < 0)
	{
		const char *setting = getenv("HALO_XENON_TRIM");

		trim_wanted = !(setting && setting[0] == '0');
		printf("xgpu: shader pairs that hand on only what the pixel shader reads are %s\n",
			trim_wanted ? "used where the shader file has them (HALO_XENON_TRIM=0 turns that off)" : "off (HALO_XENON_TRIM=0)");
	}
}

/* the pair's place in the table: its own, or the empty one it would take */
static unsigned int pair_slot(const struct shader *v, const struct shader *p)
{
	unsigned int slot = ((unsigned int)(v - shaders) * 131u + (unsigned int)(p - shaders)) & (PAIR_PLACES - 1);

	while (pairs[slot].vertex && (pairs[slot].vertex != (unsigned short)(v - shaders + 1) || pairs[slot].pixel != (unsigned short)(p - shaders + 1)))
		slot = (slot + 1) & (PAIR_PLACES - 1);
	return slot;
}

static void draw_shaders(const struct xenon_gpu_draw *draw, struct shader **vertex, struct shader **pixel)
{
	struct shader *v = &shaders[draw->shader - 1], *p = draw_pixel_shader(draw);
	unsigned int slot, at;

	*vertex = v;
	*pixel = p;
	trim_read();
	/* (the plain stand-in has no trimmed one and needs none: a draw has it whose own is not known, or one in a piece of the picture
	that met a texture for the first time and is recorded again; counted here, it looked as if the shader file lacked a pair) */
	if (!trim_wanted || p == plain)
		return;
	slot = pair_slot(v, p);
	/* (several threads draw: a pair is found without the lock, `vertex` written last; made with it) */
	if (!__atomic_load_n(&pairs[slot].vertex, __ATOMIC_ACQUIRE))
	{
		struct shader *pixel_trimmed = NULL, *vertex_trimmed = NULL;
		unsigned int took, from;

		direct_enter();
		from = (unsigned int)mftb();
		slot = pair_slot(v, p);
		if (pairs[slot].vertex)
		{
			direct_leave();
			goto known;
		}
		/* (the table three quarters full: no more pairs are noted, and this one is drawn whole) */
		if (pairs_found + pairs_missing >= PAIR_PLACES * 3 / 4)
		{
			direct_leave();
			return;
		}
		pairs[slot].pixel = (unsigned short)(p - shaders + 1);
		pairs[slot].vertex_trimmed = pairs[slot].pixel_trimmed = 0;
		if (!v->base && !p->handed)
		{
			uint32_t hash = p->hash ^ TRIM_MIX;

			for (at = shader_index_first(&shader_index, hash); at && !pixel_trimmed; at = shader_index.next[at - 1])
				if (shaders[at - 1].stage == 1 && shaders[at - 1].handed && shaders[at - 1].hash == hash)
					pixel_trimmed = &shaders[at - 1];
		}
		if (pixel_trimmed)
		{
			uint32_t hash = v->hash ^ (((pixel_trimmed->handed & 0x1FFu) + 1u) * VERTEX_TRIM_MIX);

			for (at = shader_index_first(&shader_index, hash); at && !vertex_trimmed; at = shader_index.next[at - 1])
				if (shaders[at - 1].stage == 0 && shaders[at - 1].handed == pixel_trimmed->handed && shaders[at - 1].hash == hash)
					vertex_trimmed = &shaders[at - 1];
		}
		if (vertex_trimmed)
			vertex_trimmed->base = v;
		if (pixel_trimmed && vertex_trimmed && load(pixel_trimmed) && load(vertex_trimmed))
		{
			/* (its twin that tests the depth itself, TESTED_MIX in xgpu.c) */
			if (sets_depth(pixel_trimmed) && !pixel_trimmed->tested)
			{
				uint32_t hash = pixel_trimmed->hash ^ TESTED_MIX;

				for (at = shader_index_first(&shader_index, hash); at && !pixel_trimmed->tested; at = shader_index.next[at - 1])
					if (shaders[at - 1].stage == 1 && shaders[at - 1].hash == hash && shaders[at - 1].handed == pixel_trimmed->handed &&
						load(&shaders[at - 1]))
					{
						shaders[at - 1].reads_depth = 1;
						pixel_trimmed->tested = (unsigned short)at;
					}
			}
			pairs[slot].vertex_trimmed = (unsigned short)(vertex_trimmed - shaders + 1);
			pairs[slot].pixel_trimmed = (unsigned short)(pixel_trimmed - shaders + 1);
			pairs_found++;
		}
		else
		{
			/* (the loading screen's own two, numbered by hand in loading_shaders.h, have no trimmed ones and need none) */
			const int own = p->hash == 0x20u || p->hash == 0x21u;

			pairs_missing++;
			pairs_own += own;
			/* (each once, the first sixteen: a pair that the shader file does not know is a drawing nobody expected, so which it is
			is said) */
			if (!own && pairs_missing - pairs_own <= 16)
				printf("xgpu: a pair the shader file has none for: vertex %08x, pixel %08x (%s; it reads %03x); %u vertices, primitive %d, "
					"blend %u %u %u, depth %u %u %u, cull %u, discards %u, textures %d %d %d %d, target %d\n", v->hash, p->hash,
					p->handed || v->base ? "trimmed already" : !pixel_trimmed ? "the pixel shader has no trimmed one" : "the vertex shader has none for it",
					pixel_trimmed ? pixel_trimmed->handed & 0x1FFu : 0, draw->vertex_count, draw->primitive, draw->blend, draw->blend_source,
					draw->blend_destination, draw->depth_test, draw->depth_write, draw->depth_function, draw->cull, draw->discards,
					draw->textures[0], draw->textures[1], draw->textures[2], draw->textures[3], draw->target);
		}
		__atomic_store_n(&pairs[slot].vertex, (unsigned short)(v - shaders + 1), __ATOMIC_RELEASE);
		took = (unsigned int)mftb() - from;
		pairs_new.count++;
		pairs_new.ticks += took;
		if (took > pairs_new.longest)
			pairs_new.longest = took;
		direct_leave();
	}
known:
	if (pairs[slot].vertex_trimmed)
	{
		*vertex = &shaders[pairs[slot].vertex_trimmed - 1];
		*pixel = &shaders[pairs[slot].pixel_trimmed - 1];
	}
}

/* a draw's constants, in the order they have always been set: the pixel
   shader's from the game, its literals, the vertex shader's from the game
   (only the groups written since the last draw), the hooks' five, the vertex
   shader's literals. Through set_constants: handed on, or noted. */
static void draw_constants(const struct xenon_gpu_draw *draw, const struct shader *shader, const struct shader *pixel)
{
	unsigned int group, changed = draw->constants_changed ? *draw->constants_changed : 0xFFFFFFFFu;
	if (pixel != plain && draw->pixel_constants)
		set_constants(1, 0, draw->pixel_constants, draw->pixel_constant_count ? draw->pixel_constant_count :
			XENON_GPU_PIXEL_CONSTANTS);
	set_literals(pixel, 1);
	if (!all_given)
		changed = 0xFFFFFFFFu;
	all_given = 1;
	for (group = 0; group < 12; group++)
		if (changed & (1u << group))
			set_constants(0, group * 16, draw->constants + group * 64, 16);
	if (draw->constants_changed)
		*draw->constants_changed = 0;
	if (draw->constants_extra)
		set_constants(0, 192, draw->constants_extra, XENON_GPU_VERTEX_CONSTANTS - 192);
	set_literals(shader, 0);
}
