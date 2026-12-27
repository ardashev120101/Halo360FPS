/* xgpu_present.inl: the present: the frame's resolve, saved frames, the lag experiments, the ticks.
   Part of xbox360/graphics/xgpu.c, which #includes it at its end: not compiled on its own. One translation unit,
   so the layer's file-scope variables stay static and GCC addresses them as before;
   they, the types and the #defines are in xgpu.c. */

static void frame_resolve(int drawn)
{
	ring_before_resolve(drawn);   /* (the launcher's ring held, or the game's fade in: xgpu_ring.inl) */
	mark_put(MARK_RESOLVE_IDLE, 6, 1, 0);
	MARK_COUNT(14);
	/* (drawn small: the layer draws on the screen after the picture is copied up, small_resolve) */
	if (!small)
		system_draw();
	if (small)
		small_resolve();
	else if (hiz_wanted > 0)
		hiz_resolve(xe->rt, XE_SOURCE_COLOR, XE_CLEAR_COLOR | XE_CLEAR_DS);
	else
		Xe_Resolve(xe);
	hiz_frame();
	mark_put(MARK_RESOLVE_DONE, 6, 0, 0);
	if (double_buffer)
	{
		screen_ready = ring_lets_show();
		/* (one that lacks a piece counts as taken at once too, as those held back for the ring do) */
		if (screen_ready && !direct_picture_whole())
		{
			take_seen(mftb());
			screen_ready = 0;
		}
	}
}

/* (HALO_XENON_SHOT_EVERY: the path "mac:" is a picture for the Mac, sent by the game's side; weak: a program without it saves none)
   */
extern void xenon_shots_take(const void *tiled, int width, int height, int pitch) __attribute__((weak));
static void shot_frame(void)
{
	struct XenosSurface *framebuffer = Xe_GetFramebufferSurface(xe);

	if (!framebuffer || !xenon_shots_take)
		return;
	/* (as save_frame: this frame's buffer, not yet shown) */
	if (double_buffer)
		Xe_pSyncFromDevice(xe, seen_address(framebuffer->ptr),
			(int)((size_t)framebuffer->wpitch * (((size_t)framebuffer->height + 31) & ~(size_t)31)));
	xenon_shots_take(seen_address(framebuffer->ptr), framebuffer->width, framebuffer->height,
		framebuffer->wpitch);
}

/* the framebuffer as it is shown, to a file: 1280x720 (or the mode's size)
   rows of 4 bytes, top row first, as the GPU keeps them (tiled: 32x32 pixel
   tiles) with a 16 byte header */
static void save_frame(const char *path)
{
	struct XenosSurface *framebuffer = Xe_GetFramebufferSurface(xe);
	/* (written over a file that is there already, of the same size, when there
	   is one. A file the game
	   made new came back unreadable twice, 2026-11-30: error 5 from the loader.) */
	FILE *file = fopen(path, "r+b");
	uint32_t head[4];
	size_t rows;

	if (!file)
		file = fopen(path, "wb");

	if (!file || !framebuffer)
	{
		printf("xgpu: cannot write %s\n", path);
		return;
	}
	rows = ((size_t)framebuffer->height + 31) & ~(size_t)31;
	head[0] = 0x48584652;   /* 'HXFR' */
	head[1] = (uint32_t)framebuffer->width;
	head[2] = (uint32_t)framebuffer->height;
	head[3] = (uint32_t)framebuffer->wpitch;
	fwrite(head, 1, sizeof(head), file);
	/* (with two buffers this frame's, not yet shown; the processor's cache may hold the same buffer as read
	   two frames before) */
	if (double_buffer)
		Xe_pSyncFromDevice(xe, seen_address(framebuffer->ptr), (int)((size_t)framebuffer->wpitch * rows));
	/* (the surface's address is the physical one) */
	fwrite(seen_address(framebuffer->ptr), 1, (size_t)framebuffer->wpitch * rows, file);
	fclose(file);
	printf("xgpu: frame saved to %s (%dx%d, %d bytes a row)\n", path, framebuffer->width, framebuffer->height,
		framebuffer->wpitch);
}

/* the blank wait, timed as the present's own (screen_wait) */
static void lag_timed_screen_wait(int refreshes)
{
	uint64_t paced = mftb();

	screen_wait(refreshes);
	frame_ticks[2] += (uint32_t)(mftb() - paced);
	frame_take_wait = mftb() - paced;
}

void xenon_gpu_present(int refreshes, const char *save_to)
{
	static struct xenon_gpu_draw end = { .end_frame = 1 };
	static unsigned int frame;
	static uint64_t last_report;
	static unsigned int frames_timed, last_frame;
	static int late_sync = -1;
	uint64_t present_begin = mftb();

	if (!xenon_gpu_ready())
		return;
	if (xenon_lag_frame)
		xenon_lag_frame(0);
	if (late_sync < 0)
	{
		const char *setting = getenv("HALO_XENON_LATE_SYNC");

		late_sync = !(setting && setting[0] == '0');
		if (!late_sync)
			printf("xgpu: waiting for the GPU at each frame's end (HALO_XENON_LATE_SYNC=0)\n");
	}
	job_wait();   /* (the frame before, if another thread has it) */
	if (direct_on)
		direct_present_begin();
	if (emit_thread && !save_to)
	{
		/* this frame to whichever thread comes first: the borrowed one from its wait, or
		   this one the next time it needs the GPU (job_wait) */
		job.draws = deferred;
		job.constants = deferred_constants;
		job.draw_count = deferred_count;
		job.vertices = vertices;
		job.indices = indices;
		job.vertex_from = vertex_synced;
		job.vertex_to = vertex_used;
		job.index_from = index_synced;
		job.index_to = index_used;
		job.refreshes = refreshes;
		job.clear_color = clear_color;
		job.visibility = visibility_next;
		visibility_next = -1;
		deferred = deferred == deferred_sets[0] ? deferred_sets[1] : deferred_sets[0];
		deferred_constants = deferred_constants == deferred_constant_sets[0] ? deferred_constant_sets[1] : deferred_constant_sets[0];
		deferred_count = deferred_constant_count = 0;
		__sync_synchronize();
		job_state = 1;
		frames_timed++;
	}
	else
	{
		if (two_buffers)
		{
			/* (this frame's draws are handed over while the GPU may still be on the frame before; then that one is waited for) */
			flush_deferred();
			gpu_finish_frame();
		}
		else
		{
			gpu_finish_frame();
			flush_deferred();
		}
		xenon_gpu_draw(NULL, &end);
		Xe_SetClearColor(xe, clear_color);
		/* (the early flip: what is known of this frame's path so far, flip_poll) */
		flip_early_read();
		xenon_gpu_flip_early_on = flip_early > 0 && double_buffer && !emit_thread;
		present_thread = hardware_thread_now();
		frame_batch_began = &xenon_batch_began_ticks && xenon_batch_began_ticks ? xenon_batch_began_ticks :
			(uint32_t)present_begin;
		lag_timed_screen_wait(refreshes);
		xenon_gpu_frame_before[2] = (uint32_t)screen_taken_at;
		if (direct_on)
			pass_mark("the present: the overlay, the picture to the screen, the clears");
		/* (a frame with no draw of the game's, while a level loads, is black, and has no numbers over it) */
		if (statistics.draws)
			overlay_draw(save_to != NULL);
		else
			overlay_black_frame();
		/* (the resolve copies the picture to the screen and clears colour and depth) */
		frame_resolve(statistics.draws != 0);
		over_frame();             /* (the Guide: over_xsdk.inl) */
		/* (handed to the GPU, as Xe_pDebugSync starts: the frame number it will write back.
		   2026-12-01: after its drawing has gone idle, not before. Timing single draws showed the
		   number coming back while pixels were still being drawn, so "the GPU has finished the
		   frame" was said early, to the wait, to the numbers on the screen and to a saved frame) */
		Xe_pBlockUntilIdle(xe);
		mark_put(MARK_FRAME_IDLE, 0, 0, 1);
		counters_frame_end((uint32_t)frame);
		if (direct_on)
			direct_present_mark();
		Xe_pStep(xe, xe->frameidx);
		{
			uint32_t kick_begin = (uint32_t)mftb(), words = (uint32_t)(xe->rb_secondary_wptr - xe->last_wptr);

			gpu_execute();
			marks_handed_over(frame, (uint32_t)present_begin, kick_begin, (uint32_t)mftb(), words);
		}
		visibility_pending = visibility_next;
		visibility_next = -1;
		frame_pending = 1;
		xenon_gpu_kicked_frames++;
		frame_path_noted = 0;
		flip_early_frame = flip_early > 0 && double_buffer && refreshes == 1 && !save_to;
		overlay_submitted = direct_on ? gpu_handed_at : mftb();
		if (xenon_lag_frame)
			xenon_lag_frame(1);
		/* (a frame to be saved is read back from the GPU's memory: finished first) */
		if (!late_sync || save_to)
			gpu_finish_frame();
		frames_timed++;
	}
	if (save_to && !strcmp(save_to, "mac:"))
		shot_frame();
	else if (save_to)
		save_frame(save_to);
	/* (the profiler's record of this frame) */
	if (xenon_profile_frame)
	{
		uint32_t values[10];

		memcpy(values, frame_ticks, sizeof(frame_ticks));
		values[6] = statistics.draws;
		values[7] = statistics.vertices;
		values[8] = frame_gpu_ticks;
		values[9] = kept_used >> 10;
		xenon_profile_frame(frame, present_begin, mftb(), values);
	}
	memset(frame_ticks, 0, sizeof(frame_ticks));
	frame++;
	if (!last_report)
		last_report = mftb();
	if (tb_diff_msec(mftb(), last_report) >= 10000)
	{
		last_report = mftb();
		printf("xgpu: frame %u: last frame %u draws, %u vertices, %u KB of vertices, %u indices; %u draws dropped (buffers full), "
			"%u skipped (no shader); %u textures, %u KB, %u uploads, %u turned down (no memory), %u given up; %u frames in 10 s, "
			"%u ms a frame waiting for the GPU, %u ms a frame in the driver's draw calls; kept vertices %u KB; "
			"%u runs of changed constants handed on last frame\n", frame, statistics.draws,
			statistics.vertices, vertex_used / 1024, index_used, statistics.dropped_full, statistics.skipped_no_shader,
			texture_count - free_handle_count, texture_bytes / 1024, statistics.texture_uploads, statistics.textures_refused,
			statistics.textures_freed,
			frame - last_frame, frames_timed ? gpu_wait_ms / frames_timed : 0,
			frames_timed ? (unsigned int)(draw_ticks / 49875 / frames_timed) : 0, kept_used / 1024, statistics.constant_groups);
		printf("xgpu: hooks, ms a frame: vertices %u, pixel state and textures %u, whole draw hook %u, present %u; "
			"experiment: copy to the GPU's buffer %u, index scan and copy %u\n",
			(unsigned int)(hook_ticks[0] / 49875 / (frames_timed ? frames_timed : 1)),
			(unsigned int)(hook_ticks[1] / 49875 / (frames_timed ? frames_timed : 1)),
			(unsigned int)(hook_ticks[2] / 49875 / (frames_timed ? frames_timed : 1)),
			(unsigned int)(hook_ticks[3] / 49875 / (frames_timed ? frames_timed : 1)),
			(unsigned int)(hook_ticks[4] / 49875 / (frames_timed ? frames_timed : 1)),
			(unsigned int)(hook_ticks[5] / 49875 / (frames_timed ? frames_timed : 1)));
		if (memory_log_on)
			printf("xgpu: memory: high points since the start: frame vertices %u KB of %u, indices %u of %u, %u batches a frame; "
				"kept vertices %u KB of %u; GPU textures %u KB; full: frame vertices %u times, indices %u, buffers drawn and "
				"used again %u, kept room emptied %u\n", peaks.vertex_bytes >> 10, vertex_bytes >> 10, peaks.indices, index_count,
				peaks.flushes, peaks.kept_bytes >> 10, kept_bytes >> 10, peaks.texture_bytes >> 10, peaks.vertex_full,
				peaks.index_full, peaks.wraps, peaks.kept_resets);
		if (double_buffer)
		{
			printf("xgpu: screen buffers: %u switched in 10 s, %u of them given to the display as soon as the GPU was done "
				"(HALO_XENON_FLIP_OWN); %u held for the blank by the display; %u not taken two refreshes "
				"after the blank and %u believed taken that were not (may tear); longest wait for the display after the refresh "
				"wait %u us\n", flips, flips_early, flips_held, flips_late, flips_misread, flip_wait_ticks_max / 50);
			flips_early = 0;
			flips = flips_held = flips_late = flips_misread = flip_wait_ticks_max = 0;
		}
		if (display_bad_reads || display_gave_up)
		{
			printf("xgpu: display reads: %u wrong ones read again, %u give-ups in 10 s (display_read)\n", display_bad_reads,
				display_gave_up);
			display_bad_reads = display_gave_up = 0;
		}
		memset(hook_ticks, 0, sizeof(hook_ticks));
		draw_ticks = 0;
		gpu_wait_ms = frames_timed = 0;
		last_frame = frame;
	}
	if ((pairs_found || pairs_missing) && frame % 600 == 1)
	{
		printf("xgpu: trimmed shader pairs: %u in use, %u pairs the shader file has none for; %u new ones in %u us, the longest %u\n",
			pairs_found, pairs_missing - pairs_own, pairs_new.count, (unsigned int)((uint64_t)pairs_new.ticks * 1000000u / PPC_TIMEBASE_FREQ),
			(unsigned int)((uint64_t)pairs_new.longest * 1000000u / PPC_TIMEBASE_FREQ));
		memset(&pairs_new, 0, sizeof(pairs_new));
	}
	if (statistics.depth_first && frame % 600 == 1)
		printf("xgpu: depth first: %u of the last frame's %u draws\n", statistics.depth_first, statistics.draws);
	statistics.draws = statistics.vertices = statistics.constant_groups = statistics.depth_first = 0;
	/* (the rooms' high points: a frame's buffers only fill until here, unless one wrapped) */
	if (vertex_used > peaks.vertex_bytes)
		peaks.vertex_bytes = vertex_used;
	if (index_used > peaks.indices)
		peaks.indices = index_used;
	if (frame_flushes > peaks.flushes)
		peaks.flushes = frame_flushes;
	if (kept_used > peaks.kept_bytes)
		peaks.kept_bytes = kept_used;
	if (texture_bytes > peaks.texture_bytes)
		peaks.texture_bytes = texture_bytes;
	frame_flushes = 0;
	vertex_used = index_used = 0;
	vertex_synced = index_synced = 0;
	if (two_buffers)
	{
		struct XenosVertexBuffer *vertex_swap = vertices;
		struct XenosIndexBuffer *index_swap = indices;

		vertices = vertices_other;
		vertices_other = vertex_swap;
		indices = indices_other;
		indices_other = index_swap;
	}
}

/* the time base's low word (49,875,000 ticks a second), for the hooks' own timing */
unsigned int xenon_gpu_ticks(void)
{
	return (unsigned int)mftb();
}

/* time the hooks spent since the last report, by part (ticks) */
void xenon_gpu_note_time(int part, unsigned int ticks)
{
	if (part >= 0 && part < 6)
		hook_ticks[part] += ticks;
	if (part >= 0 && part < 3)
		frame_ticks[3 + part] += ticks;
}

void xenon_gpu_note_skipped(void)
{
	statistics.skipped_no_shader++;
}
