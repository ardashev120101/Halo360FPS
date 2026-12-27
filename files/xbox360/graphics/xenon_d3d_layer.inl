/* xenon_d3d_layer.inl: Halo 360 FPS drawing-layer changes (2026-12-16),
behind the setting HALO_XENON_LAYER (1 by default on the console since 2026-12-17; 0 turns change 1 off). Part of xenon_d3d.inl (#included just before xenon_d3d_immediate):
not compiled on its own.

  1  change 1: immediate-mode vertices packed in the GPU's layout on the game's thread as they are given
     (xenon_immediate_packed.h): the batch item carries count x stride bytes instead of count x 256, and the hooks'
     thread copies them into the GPU's vertex space in one piece instead of gathering 16 bytes a register a vertex
  2  change 4, in xbox360/graphics: the GPU's registers written only where they changed (read there)
  8  check: with 1, every packed primitive also made the old way (whole vertices) and compared, on the game's thread
     (the packed vertices against the gathered whole ones) and on the hooks' thread (the bytes put in the GPU's vertex
     space against a gather of the whole vertices); differences counted and logged every 10,000 primitives (300,000 without the check) */

enum
{
	XENON_LAYER_PACKED = 1,
	XENON_LAYER_LEAN = 2,
	XENON_LAYER_CHECK = 8
};

static long xenon_layer_on(long bit)
{
	static long bits = -1;

	if (bits < 0)
	{
		const char *setting = getenv("HALO_XENON_LAYER");

		/* (unset: 1, change 1 on, the default since 2026-12-17: a30 cliff 20.2 to 22.7 fps, T1 17.2 to 14.0 ms, DELAY
		84.8 to 83.4 ms; Blood Gulch, b40_16650, c40_14580 DELAY unchanged; checks 0 differ. 0 turns it off) */
		bits = setting ? strtol(setting, NULL, 0) : XENON_LAYER_PACKED;
		if (bits < 0)
			bits = 0;
		if (bits)
			platform_log("xenon: drawing layer changes HALO_XENON_LAYER=%ld (1 immediate-mode vertices packed on the game's thread, "
				"2 GPU registers only where changed, 8 check)", bits);
	}
	return (bits & bit) != 0;
}

/* the packed primitive being made, and the check's counts: each recorder's own */
static RECORDER_LOCAL struct xenon_ip xenon_ip_state;
static RECORDER_LOCAL unsigned long xenon_ip_primitives, xenon_ip_vertices, xenon_ip_fallbacks, xenon_ip_shader_changes, xenon_ip_differ;

/* at D3DDevice_Begin: packed or the old way for this primitive. Packed only where nothing at End can want the whole
vertices: drawing on the console, a vertex program the hooks have made an entry for, position (register 0) among its
inputs (the visibility tests read it), and register 4 among them when the HUD is drawn with code (the hooks read its
middle) */
static void xenon_ip_on_begin(void)
{
	struct vertex_shader_object *program;
	const struct xenon_program *entry;

	xenon_ip_state.active = 0;
	if (!xenon_layer_on(XENON_LAYER_PACKED) || !xenon_drawing() ||
		 recording.fixed_function)
		return;
	program = current_program();
	entry = program && program->instructions ? xenon_main_program(program, 0) : NULL;
	if (!entry || !entry->shader || !(entry->inputs & 1u) || (xenon_hud_code() && !(entry->inputs & 16u)) ||
		!xenon_ip_begin(&xenon_ip_state, entry->inputs, entry->stride, (const float (*)[4])recording.attributes, program))
	{
		xenon_ip_fallbacks++;
		return;
	}
}

/* the game's thread, D3DDevice_SetVertexShader: a program change inside Begin and End is counted (D3D8 is taken not to
allow it; not checked). The vertices stay packed for the program at Begin; the hooks draw with the program current at
End, as before, and drop the draw if its inputs differ from the packed ones (the old way would have drawn it, reviewer 2026-12-16) */
static void xenon_ip_on_shader_set(void)
{
	if (xenon_ip_state.active && (recording.fixed_function || current_program() != xenon_ip_state.program))
		xenon_ip_shader_changes++;
}

/* register reg of immediate vertex v as End sees it: packed or whole */
static const float *xenon_immediate_register(unsigned long v, int reg)
{
	if (xenon_ip_state.active)
		return xenon_ip_value(xenon_ip_state.vertices, xenon_ip_state.slot_of, xenon_ip_state.slots, v, reg);
	return recording.immediate_vertices + (v * XGPU_VERTEX_ATTRIBUTE_COUNT + (unsigned long)reg) * 4;
}

static void xenon_ip_say(void)
{
	/* (about once a minute in a30's fight; every 10,000 in check mode. 10,000 always was a line a second there.
	Two short lines: the log cuts a line at about 240 characters, and the check's counts were cut off, review 2026-12-17) */
	if (xenon_ip_primitives % (xenon_layer_on(XENON_LAYER_CHECK) ? 10000 : 300000) == 0)
	{
		platform_log("xenon: packed immediate mode: %lu primitives, %lu vertices, %lu begun the old way, %lu shader changes "
			"inside Begin/End", xenon_ip_primitives, xenon_ip_vertices, xenon_ip_fallbacks, xenon_ip_shader_changes);
		if (xenon_layer_on(XENON_LAYER_CHECK))
			platform_log("xenon: packed check: %lu differ", xenon_ip_differ);
	}
}

/* D3DDevice_End: the primitive as it was packed, or NULL when it was not */
static const struct xenon_ip *xenon_ip_taken(unsigned long count)
{
	if (!xenon_ip_state.active)
		return NULL;
	xenon_ip_state.active = 0;
	xenon_ip_primitives++;
	xenon_ip_vertices += count;
	if (xenon_layer_on(XENON_LAYER_CHECK))
	{
		static unsigned char *gathered;
		static unsigned long gathered_bytes;
		unsigned long packed_bytes = count * xenon_ip_state.stride;

		if (packed_bytes > gathered_bytes)
		{
			free(gathered);
			gathered_bytes = packed_bytes * 2;
			gathered = malloc(gathered_bytes);
		}
		if (gathered)
		{
			xenon_ip_gather_whole(gathered, recording.immediate_vertices, count, xenon_ip_state.inputs, xenon_ip_state.stride);
			if (memcmp(gathered, xenon_ip_state.vertices, packed_bytes))
				xenon_ip_differ++;
		}
	}
	xenon_ip_say();
	return &xenon_ip_state;
}
