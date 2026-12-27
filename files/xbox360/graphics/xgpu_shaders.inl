/* xgpu_shaders.inl: the shader file, the shaders asked by hash, the shaders asked from the Mac.
   Part of xbox360/graphics/xgpu.c, which #includes it at its end: not compiled on its own. One translation unit,
   so the layer's file-scope variables stay static and GCC addresses them as before;
   they, the types and the #defines are in xgpu.c. */

static uint32_t be32(const unsigned char *p)
{
	return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | p[3];
}

/* a shader file's entries, after those there are */
static void shaders_add(const unsigned char *data, unsigned int count)
{
	unsigned int index;

	for (index = 0; index < count; index++)
	{
		const unsigned char *entry = data + 12 + index * 32;
		struct shader *shader = &shaders[shader_count];

		shader->hash = be32(entry);
		shader->stage = be32(entry + 4);
		shader->blob = data + be32(entry + 8);
		shader->blob_bytes = be32(entry + 12);
		shader->literals = data + be32(entry + 16);
		shader->literal_count = be32(entry + 20);
		shader->handed = be32(entry + 24);
		shader_index_add(&shader_index, shader_count++, shader->hash);
		if (shader->stage == 1 && shader->hash == PLAIN_PIXEL_SHADER)
			plain = shader;
	}
}

static int read_pack(const char *path)
{
	FILE *file = fopen(path, "rb");
	unsigned char *data, head[12];
	long size;

	if (!file)
	{
		printf("xgpu: cannot open %s\n", path);
		return 0;
	}
	fseek(file, 0, SEEK_END);
	size = ftell(file);
	fseek(file, 0, SEEK_SET);
	data = size > 12 ? memalign(256, (size_t)size) : NULL;
	if (!data || fread(data, 1, (size_t)size, file) != (size_t)size)
	{
		printf("xgpu: cannot read %s (%ld bytes)\n", path, size);
		fclose(file);
		return 0;
	}
	fclose(file);
	memcpy(head, data, 12);
	if (memcmp(head, "HXSH", 4) || be32(head + 4) != 1 || be32(head + 8) > MAXIMUM_SHADERS)
	{
		printf("xgpu: %s is not a shader file this build reads\n", path);
		return 0;
	}
	shader_count = 0;
	memset(&shader_index, 0, sizeof(shader_index));
	shaders_add(data, be32(head + 8));
	printf("xgpu: %u shaders from %s (%ld bytes)\n", shader_count, path, size);
	return 1;
}

/* The loading screen's two, which round where the chip would cut down (loading_trail.frag). Without room for them it is
drawn by the game's own two, a little darker */
static void loading_shaders_add(void)
{
	const unsigned int count = be32(loading_shaders + 8);

	if (shader_count + count <= MAXIMUM_SHADERS)
		shaders_add(loading_shaders, count);
}

static int load_held(struct shader *shader);

/* a shader's program in the GPU's memory, made at its first use. (Several threads draw: one at a time makes one) */
static int load(struct shader *shader)
{
	int is;

	direct_enter();
	is = load_held(shader);
	direct_leave();
	return is;
}

static int load_held(struct shader *shader)
{
	void *copy;

	if (shader->loaded || shader->failed)
		return shader->loaded != NULL;
	shader->failed = 1;
	copy = memalign(256, (shader->blob_bytes + 255) & ~255u);
	if (!copy)
		return 0;
	memcpy(copy, shader->blob, shader->blob_bytes);
	job_wait();
	shader->loaded = Xe_LoadShaderFromMemory(xe, copy);
	if (!shader->loaded)
		return 0;
	Xe_InstantiateShader(xe, shader->loaded, 0);
	/* xost writes SQ_CONTEXT_MISC 0x8 into every pixel shader: sc_sample_cntl 2, centroids and centres, which holds the GPU
	   to a quad a clock (libraries/xsdk/docs/HARDWARE.md, milestone 31). Centres only (1): with one sample a pixel the two are the
	   same place, and short shaders, smoke's above all, run up to 1.7 times faster (0.463 -> 0.269 ms a whole-screen layer on
	   the fill bench, 2026-12-04). An ordinary frame gains 0.1 ms, so it was a setting, off, until the thick smoke of c40's
	   fight was looked at (2026-12-21): 15.2 ms a frame there against 16.2 to 17.1 */
	if (shader->stage != 0)
		shader->loaded->context_misc = (shader->loaded->context_misc & ~0xCu) | 0x4u;
	if (shader->stage == 0)
	{
		struct XenosShaderHeader *header = shader->loaded->shader;
		struct XenosShaderData *data;
		struct XenosVBFFormat format;
		u32 *c;
		int skip, count, index, location;

		data = (void *)((char *)shader->loaded->shader + header->off_shader);
		c = &data->unk1[2];
		skip = (int)*c++;
		count = (int)*c++;
		c += skip * 2;
		for (index = 0; index < count; index++)
		{
			u32 patch = c[index];
			int usage = (patch >> 12) & 0xF, number = (patch >> 16) & 0xF;

			location = usage == XE_USAGE_POSITION ? 0 : usage == XE_USAGE_COLOR ? 1 : usage == XE_USAGE_TEXCOORD ? number + 2 : -1;
			if (location < 0 || location > 15)
			{
				printf("xgpu: vertex shader %08x reads an input this build does not know (usage %d, %d)\n",
					(unsigned int)shader->hash, usage, number);
				shader->loaded = NULL;
				return 0;
			}
			shader->inputs |= 1u << location;
		}
		/* (a trimmed vertex shader may read fewer inputs than the whole one: the vertices are
		   laid out for the whole one) */
		if (shader->base)
			shader->inputs = shader->base->inputs;
		format.num = 0;
		for (location = 0; location < 16; location++)
		{
			if (!(shader->inputs & (1u << location)))
				continue;
			format.e[format.num].usage = location == 0 ? XE_USAGE_POSITION : location == 1 ? XE_USAGE_COLOR : XE_USAGE_TEXCOORD;
			format.e[format.num].index = location < 2 ? 0 : location - 2;
			format.e[format.num].fmt = XE_TYPE_FLOAT4;
			format.num++;
		}
		shader->stride = (uint32_t)format.num * 16;
		if (format.num)
			Xe_ShaderApplyVFetchPatches(recorder_xe(), shader->loaded, 0, &format);
	}
	if (direct_on)
		direct_changed(shader->loaded->shader_instance[0], shader->loaded->shader_phys_size);
	shader->failed = 0;
	return 1;
}

int xenon_gpu_vertex_shader(unsigned int hash, unsigned int *inputs, unsigned int *stride)
{
	unsigned int at;

	if (!xenon_gpu_ready())
		return 0;
	for (at = shader_index_first(&shader_index, hash); at; at = shader_index.next[at - 1])
	{
		struct shader *shader = &shaders[at - 1];

		if (shader->stage != 0 || shader->hash != hash)
			continue;
		if (!load(shader))
			return 0;
		*inputs = shader->inputs;
		*stride = shader->stride;
		return (int)at;
	}
	return 0;
}

int xenon_gpu_pixel_shader(unsigned int hash)
{
	unsigned int at;

	if (!xenon_gpu_ready())
		return 0;
	for (at = shader_index_first(&shader_index, hash); at; at = shader_index.next[at - 1])
	{
		if (shaders[at - 1].stage == 1 && shaders[at - 1].hash == hash)
			return load(&shaders[at - 1]) ? (int)at : 0;
	}
	return 0;
}

int xenon_gpu_shader_from_source(unsigned int hash, int stage, const char *source, unsigned int variant, unsigned int kept_as)
{
	(void)hash, (void)stage, (void)source, (void)variant, (void)kept_as;
	return 0;
}
