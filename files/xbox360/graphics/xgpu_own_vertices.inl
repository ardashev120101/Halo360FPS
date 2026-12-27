/* xgpu_own_vertices.inl: vertices drawn as the game has them (Halo 360 FPS, 2026-12-22; xgpu_vertex_place.h says why).
   Part of xbox360/graphics/xgpu.c, which #includes it at its end: not compiled on its own. One translation unit,
   so the layer's file-scope variables stay static and GCC addresses them as before;
   they, the types and the #defines are in xgpu.c.

   Two lots of vertices do not change while they are in memory: those of the part of the level the player is in, until the next
   part comes, and those of the map's models, until the next map. Each is copied once, as it is, into room of its own (4 and 5 MB
   at the most in the game's levels), and the draws of them point in there: nothing is converted, when a surface or a creature is
   first seen or ever. (A part that was prepared ahead is not copied either: xenon_gpu_own_kept.) The level's part has two rooms
   in turn, since pictures drawn from the last part may still be on their way
   to the screen when the next one is loaded. */

/* pictures handed over since a room was left before it may be written again: with direct draws the GPU is at most three behind */
#define OWN_FRAMES 4u
#define OWN_LAYOUTS 16
#define OWN_LOTS 2                   /* 0: the level's part; 1: the map's models */

static struct
{
	struct
	{
		void *room[2];
		unsigned int size[2];
		int now, used;               /* the room in use, or left last; whether one ever was */
		uint32_t frames_at;          /* the pictures handed over when it was taken */
	} lots[OWN_LOTS];
	struct xvp_layout layouts[OWN_LAYOUTS];
	int layout_count;
} own;

/* room for `bytes` of a lot's vertices, the ones before no longer drawn: the caller fills it, then xenon_gpu_own_done. NULL: no
   memory: these vertices are to be converted like others */
void *xenon_gpu_own_room(int lot, unsigned int bytes)
{
	__typeof__(own.lots[0]) *const l = &own.lots[lot];
	const int next = lot ? 0 : !l->now;

	if (state <= 0 || !direct_on || !bytes)
		return NULL;
	/* (one room only, or two parts one right after the other, a level entered at a saved point: every picture that may read
	the room is drawn first. The game's thread, between two pictures) */
	if (l->used && (lot || xenon_gpu_kicked_frames - l->frames_at < OWN_FRAMES))
		direct_drain(direct.recorders[0]);
	if (l->size[next] < bytes)
	{
		free(l->room[next]);
		l->size[next] = (bytes + 4095u) & ~4095u;
		l->room[next] = memalign(4096, l->size[next]);
		if (!l->room[next])
			l->size[next] = 0;
	}
	if (!l->room[next])
		return NULL;
	l->now = next;
	l->used = 1;
	l->frames_at = xenon_gpu_kicked_frames;
	return l->room[next];
}

/* the room is filled: where the GPU has it */
unsigned int xenon_gpu_own_done(int lot, unsigned int bytes)
{
	void *const room = own.lots[lot].room[own.lots[lot].now];

	direct_changed(room, bytes);
	return chip_address(room);
}

/* vertices in memory that stays as it is for as long as they are drawn, and some pictures more: read there, not copied. Where the
   GPU has them; 0: they are to be copied or converted */
unsigned int xenon_gpu_own_kept(const void *at, unsigned int bytes)
{
	if (state <= 0 || !direct_on || !bytes)
		return 0;
	direct_changed(at, bytes);
	return chip_address(at);
}

/* how a draw's vertices lie: for each of a program's 16 inputs whether a stream gives it, which (0 or 1), in which form
   (D3DVSDT_*) and how many bytes into the vertex; and the bytes a vertex of the two streams. What is returned stays; NULL:
   more kinds than there are places */
const struct xvp_layout *xenon_gpu_own_layout(const unsigned char input[16][4], unsigned int stride_0, unsigned int stride_1)
{
	struct xvp_layout layout;
	const struct xvp_layout *found = NULL;
	int index;

	memset(&layout, 0, sizeof(layout));
	for (index = 0; index < 16; index++)
		if (input[index][0])
			layout.input[index] = (struct xvp_input){ 1, input[index][1], input[index][2], input[index][3] };
	layout.stride[0] = stride_0;
	layout.stride[1] = stride_1;
	direct_enter();
	for (index = 0; index < own.layout_count && !found; index++)
		if (!memcmp(&own.layouts[index], &layout, sizeof(layout)))
			found = &own.layouts[index];
	if (!found && own.layout_count < OWN_LAYOUTS)
	{
		own.layouts[own.layout_count] = layout;
		found = &own.layouts[own.layout_count++];
	}
	direct_leave();
	return found;
}

/* a vertex program's second form, which reads vertices of this layout, made at its first use: where it is in the GPU's memory.
   0: there is none (no memory; or the program has one for another layout: each of the game's goes with one) */
static uint32_t own_form(struct shader *shader, const struct xvp_layout *layout)
{
	uint32_t at = 0;

	if (__builtin_expect(__atomic_load_n(&shader->own_layout, __ATOMIC_ACQUIRE) == layout, 1))
		return shader->loaded->shader_phys[1];
	direct_enter();
	if (shader->own_layout == layout)
		at = shader->loaded->shader_phys[1];
	else if (!shader->own_layout)
	{
		const struct XenosShaderHeader *header = shader->loaded->shader;
		const struct XenosShaderData *data = (const void *)((const char *)shader->loaded->shader + header->off_shader);
		const u32 *patches = &data->unk1[2];
		const unsigned int skip = *patches++, count = *patches++;
		unsigned int index;

		Xe_InstantiateShader(recorder_xe(), shader->loaded, 1);
		if (shader->loaded->shader_instance[1])
		{
			const uint32_t *plain = shader->loaded->shader_instance[0];
			uint32_t *form = shader->loaded->shader_instance[1];

			patches += skip * 2;
			for (index = 0; index < count; index++)
			{
				const unsigned int usage = patches[index] >> 12 & 0xF, number = patches[index] >> 16 & 0xF;
				const unsigned int location = usage == XE_USAGE_POSITION ? 0 : usage == XE_USAGE_COLOR ? 1 : number + 2;
				const unsigned int at_word = (patches[index] & 0xFFF) * 3;
				uint32_t word[3];

				memcpy(word, plain + at_word, sizeof(word));
				xvp_fetch(word, layout, location);
				memcpy(form + at_word, word, sizeof(word));
			}
			direct_changed(form, shader->loaded->shader_phys_size);
			at = shader->loaded->shader_phys[1];
			__atomic_store_n(&shader->own_layout, layout, __ATOMIC_RELEASE);
		}
	}
	direct_leave();
	return at;
}

/* whether this program (a handle of xenon_gpu_vertex_shader's) can draw vertices of this layout */
int xenon_gpu_own_program(int handle, const struct xvp_layout *layout)
{
	struct shader *shader = handle > 0 && handle <= (int)shader_count ? &shaders[handle - 1] : NULL;

	/* (the check mode compares with the way that knows no such vertices) */
	return shader && layout && direct_on &&
		load(shader) && xvp_can(layout, shader->inputs) && own_form(shader, layout);
}
