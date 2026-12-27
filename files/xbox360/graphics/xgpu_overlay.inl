/* xgpu_overlay.inl: the performance overlay on the screen: the frames a second, how busy each hardware thread and the GPU
   are (overlay_graph.h has its numbers and its picture). Shown or hidden as the game's pause menu has it, VIDEO SETUP
   (HALO_XENON_OVERLAY=1: from the start, everywhere; 2: from the start, in play only); never in a frame that is saved. Drawn with the system layer's shaders and
   letters (xbox360/overlay/sys_gpu.h, sys_over_*). Where it is, and in which form, goes by what the game says each frame shows
   (xenon_gpu_overlay_screen; overlay_place.h has the rules, also for how it comes and goes). Its picture is made again four
   times a second and when its form or its light changes; every other frame, also while it moves or fades, costs one draw, and
   while its ping uncovers it beside the radar two, with programs of their own (overlay_ping.h, ping/). While it is hidden its
   numbers are kept and what the frames show is followed, so that it comes in where it belongs.
   Part of xbox360/graphics/xgpu.c, which #includes it at its end: not compiled on its own. One translation unit,
   so the layer's file-scope variables stay static and GCC addresses them as before;
   they, the types and the #defines are in xgpu.c. */

/* xbox360/system/xenon_threads.c: the ticks each hardware thread has only waited so far, and whether a thread is there */
void xenon_threads_idle(uint64_t out[6], unsigned char on[6]) __attribute__((weak));

/* shown or hidden, as the game's setting is (its pause menu's VIDEO SETUP, and nothing else, 2026-12-23), in HALO_XENON_OVERLAY's numbers: 0 hidden,
   1 everywhere, 2 in play only (the second row there OFF, 2026-12-24; a game that does not have the row yet says 1) */
void xenon_gpu_overlay_show(int shown)
{
	overlay_hidden = !shown;
	overlay_everywhere = shown != 2;
}

/* what the frame about to be presented shows (the game's struct screen_notes, its bytes: the same as struct og_screen. What was added
   to it since its first day stands at its end and is nothing at 0: a game that does not say it yet is understood without it) */
void xenon_gpu_overlay_screen(const void *screen, unsigned int bytes)
{
	static int said;

	if (bytes >= offsetof(struct og_screen, dead) && bytes <= sizeof(overlay_screen))
	{
		memset(&overlay_screen, 0, sizeof(overlay_screen));
		memcpy(&overlay_screen, screen, bytes);
		if (!overlay_told)
			og_place_begin(&overlay_place);
		overlay_told = 1;
	}
	else if (!said++)
		printf("xgpu: the performance overlay: the game's words for what a frame shows are %u bytes, not %u: it stays beside the radar\n",
			bytes, (unsigned int)sizeof(overlay_screen));
}

/* ---------- the ping (overlay_ping.h) */

/* one of its two pixel programs in place of the system layer's, with the vertex program that both have */
static void overlay_ping_set(struct XenosDevice *device, struct XenosShader *pixel, const ping_constant_t *literals, unsigned int count)
{
	unsigned int index;

	for (index = 0; index < ping_vert_constant_count; index++)
		Xe_SetVertexShaderConstantF(device, (int)ping_vert_constants[index].index, ping_vert_constants[index].value, 1);
	for (index = 0; index < count; index++)
		Xe_SetPixelShaderConstantF(device, (int)literals[index].index, literals[index].value, 1);
	Xe_SetPixelShaderConstantF(device, 0, overlay_ping.radar, sizeof(overlay_ping) / (4 * sizeof(float)));
	Xe_SetShader(device, SHADER_TYPE_PIXEL, pixel, 0);
	Xe_SetShader(device, SHADER_TYPE_VERTEX, overlay_ping_vertex, 0);
}
static void overlay_ping_picture(struct XenosDevice *device)
{
	overlay_ping_set(device, overlay_ping_pixel[0], ping_picture_frag_constants, ping_picture_frag_constant_count);
}
static void overlay_ping_light(struct XenosDevice *device)
{
	overlay_ping_set(device, overlay_ping_pixel[1], ping_light_frag_constants, ping_light_frag_constant_count);
}

static void overlay_ping_start(void)
{
	static const uint8_t *const programs[2] = { ping_picture_frag_data, ping_light_frag_data };
	int index;

	overlay_ping_vertex = Xe_LoadShaderFromMemory(xe, (void *)ping_vert_data);
	for (index = 0; index < 2; index++)
		overlay_ping_pixel[index] = Xe_LoadShaderFromMemory(xe, (void *)programs[index]);
	if (!overlay_ping_vertex || !overlay_ping_pixel[0] || !overlay_ping_pixel[1] || sys_over_start(xe, &overlay_light, 6))
	{
		printf("xgpu: the performance overlay: no room for its ping: it fades in beside the radar\n");
		return;
	}
	for (index = 0; index < 2; index++)
		Xe_InstantiateShader(xe, overlay_ping_pixel[index], 0);
	Xe_InstantiateShader(xe, overlay_ping_vertex, 0);
	Xe_ShaderApplyVFetchPatches(xe, overlay_ping_vertex, 0, &sys_vertex_format);
	overlay_pings = 1;
}

/* the panel as far as its ping has uncovered it, and the ping's light over it */
static void overlay_ping_draw(const struct sys_motion *motion, float wide)
{
	static float made[3];            /* the place the light's rectangle is made for */
	const float place[3] = { overlay_place.middle, overlay_place.scale, overlay_place.across };

	if (!overlay_light.count || memcmp(made, place, sizeof(made)) != 0)
	{
		struct sys_list list;

		sys_over_begin(xe, &overlay_light, &list);
		og_ping_sheet(&list, &overlay_place, OG_MADE_LEFT);
		sys_over_end(xe, &overlay_light, &list);
		memcpy(made, place, sizeof(made));
	}
	og_ping_of(&overlay_ping, &overlay_place, wide);
	sys_over_draw_by(xe, &overlay_picture, motion, overlay_ping_picture);
	sys_over_draw_by(xe, &overlay_light, motion, overlay_ping_light);
}

static void overlay_start(void)
{
	const char *setting = getenv("HALO_XENON_OVERLAY");

	overlay_hidden = !(setting && (setting[0] == '1' || setting[0] == '2'));
	overlay_everywhere = !(setting && setting[0] == '2');
	overlay_on = !sys_over_start(xe, &overlay_picture, OG_VERTICES);
	if (overlay_on)
		overlay_ping_start();
	if (!overlay_told)   /* (until the game says what its frames show) */
		og_place_fixed(&overlay_place);
	printf("xgpu: %s\n", !overlay_on ? "the performance overlay: no memory, or the system layer cannot draw" : overlay_hidden ?
		"the performance overlay (frames a second, the threads, the GPU): when the pause menu's VIDEO SETUP says so" :
		"the performance overlay at the bottom of the screen (HALO_XENON_OVERLAY)");
}

/* a picture's time on the screen, from the display's takes (xgpu_display.inl, take_seen) */
static void overlay_take(uint64_t at)
{
	static uint64_t last;

	if (last && at > last && at - last < 49875000ull * 10u)
		og_picture(&overlay_state, (uint32_t)((at - last) * 1000u / 49875u));
	last = at;
}

/* ---------- how busy the GPU is: by its own counter of the clocks in which anything in it works (RBBM_PERFCOUNTER0 counting NRT_BUSY). A bench held that against known work:
   98 to 100 % of the clocks, and 480 of 5,850 with nothing to do. Until 2026-12-24 the bar was the time the GPU had a frame in hand, from its first piece to its last;
   the last, the copy to the screen, waits until the display has taken the picture before, so on a menu that was all the time there is, and in
   a film the bar stood at 90 % while the GPU's own time stamps had it wait for 55 (a player: "are they really that busy?").
   It is switched on when the counter is first shown: a game that never shows it leaves the GPU as it was. A measurement's marks and counters
   (xgpu_marks.inl) use the same one for the same, and have it running already */
#define CHIP_COUNTERS 0x1F5       /* CP_PERFMON_CNTL: 0 sets them all back, 1 counts */
#define CHIP_BUSY_SELECT 0x395
#define CHIP_BUSY 0x397
#define CHIP_NRT_BUSY 1u
static int chip_counts;           /* 1: it runs, and chip_before is where it was */
static uint32_t chip_before;

/* where the counter is. (A register's read can come back wrong while the GPU works: display_read. So two in a row that fit each other) */
static int chip_read(uint32_t *clocks)
{
	int tries;

	for (tries = 0; tries < 8; tries++)
	{
		const uint32_t first = xe->regs[CHIP_BUSY];

		*clocks = xe->regs[CHIP_BUSY];
		if (*clocks - first < 10000u)   /* (20 us between the two at most) */
			return 1;
	}
	return 0;
}

/* its share in percent since the last time, `before` when that is not known; every ten seconds a line in the log */
static uint8_t chip_busy(uint64_t span, uint8_t before)
{
	static uint64_t clocks_said, ticks_said;
	uint32_t clocks = 0;
	int percent;

	if (!chip_counts)
	{
		if (overlay_hidden)
			return 0;
			xe->regs[CHIP_COUNTERS] = 0;
		xe->regs[CHIP_BUSY_SELECT] = CHIP_NRT_BUSY;
		xe->regs[CHIP_COUNTERS] = 1;
		chip_counts = chip_read(&chip_before);
		return before;
	}
	if (!chip_read(&clocks))
		return before;
	percent = og_chip_busy(clocks - chip_before, span);
	if (percent >= 0)
		clocks_said += clocks - chip_before, ticks_said += span;
	chip_before = clocks;
	if (ticks_said >= 49875000ull * 10u)
	{
		printf("xgpu: the GPU at work %u %% of the last %u s, by its own counter\n", (unsigned int)(clocks_said * 10u / ticks_said),
			(unsigned int)(ticks_said / 49875000u));
		clocks_said = ticks_said = 0;
	}
	return percent < 0 ? before : (uint8_t)percent;
}

/* a sample every quarter of a second: 1 when there is a new one */
static int overlay_measure(uint64_t now)
{
	static uint64_t began, napped_before[OG_THREADS];
	static uint8_t chip;
	const uint64_t span = now - began;
	uint64_t napped[OG_THREADS] = { 0 };
	unsigned char there[OG_THREADS] = { 0 };
	uint8_t percent[OG_BARS];
	const int first = !began;
	unsigned int thread;

	if (!first && span < 49875000ull / OG_SAMPLES_A_SECOND)
		return 0;
	if (xenon_threads_idle)
		xenon_threads_idle(napped, there);
	for (thread = 0; thread < OG_THREADS; thread++)
	{
		percent[thread] = there[thread] ? og_busy(napped[thread] - napped_before[thread], span) : 0;
		napped_before[thread] = napped[thread];
	}
	chip = chip_busy(span, chip);
	percent[OG_THREADS] = chip;
	began = now;
	if (first)
		return 0;
	og_sample(&overlay_state, percent);
	return 1;
}

/* a frame the game drew nothing in, while a level loads, is black: nothing on it, and what comes after it comes in anew */
static void overlay_black_frame(void)
{
	if (overlay_told)
		og_place_black(&overlay_place);
}

/* at the frame's end, before the picture is copied to the screen */
static void overlay_draw(int saved)
{
	static struct og_look made;      /* what overlay_picture holds (no form: nothing yet) */
	static uint64_t last;
	/* (the screen's width in the layer's units, from the picture drawn into, as sys_over_begin has it) */
	const float wide = xe->rt ? SYS_UNITS_HIGH * (float)xe->rt->width / (float)xe->rt->height : 960.0f;
	const uint64_t now = mftb();
	struct og_look look;
	struct sys_motion motion = { 0.0f, 1.0f, { 0.0f, 0.0f } };
	int new_sample;

	if (!overlay_on)
		return;
	new_sample = overlay_measure(now);
	if (overlay_told)
		og_place_step(&overlay_place, &overlay_screen, last ? (float)(now - last) * (1.0f / 49875000.0f) : 0.0f, wide, overlay_hidden, overlay_everywhere);
	else   /* (a program that does not say what its frames show: it is there or it is not) */
		overlay_place.opacity = overlay_hidden ? 0.0f : 1.0f;
	last = now;
	/* (nothing of it on this frame, and by the time there is again its picture is old) */
	if (overlay_place.opacity <= 0.0f)
	{
		made.form = OG_NONE;
		return;
	}
	/* (a frame that is saved to a file is one a test compares: the overlay stays out of it. The Xbox button's menus are
	   drawn in frame_resolve: system_draw) */
	if (saved)
		return;
	look = og_look_of(&overlay_place);
	/* (sys_over_begin gives the other of two buffers, and gpu_finish_frame has seen the frame before to its end: never one the
	   GPU still reads, also when the picture is made in several frames running) */
	if (new_sample || !og_look_same(&look, &made))
	{
		struct sys_list list;

		sys_over_begin(xe, &overlay_picture, &list);
		og_draw(&list, &overlay_state, &look);
		sys_over_end(xe, &overlay_picture, &list);
		made = look;
	}
	motion.shift = og_shift(&overlay_place, wide);
	motion.opacity = overlay_place.opacity;
	if (overlay_place.form != OG_PANEL || overlay_place.ping >= 1.0f)
		sys_over_draw(xe, &overlay_picture, &motion);
	else if (overlay_pings)
		overlay_ping_draw(&motion, wide);
	else
	{
		motion.opacity *= overlay_place.ping;
		sys_over_draw(xe, &overlay_picture, &motion);
	}
	system_forget_constants();
	small_forget_constants();
}
