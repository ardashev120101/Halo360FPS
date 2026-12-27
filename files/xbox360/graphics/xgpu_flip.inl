/* xgpu_flip.inl: the early flip and the GPU's end of a frame.
   Part of xbox360/graphics/xgpu.c, which #includes it at its end: not compiled on its own. One translation unit,
   so the layer's file-scope variables stay static and GCC addresses them as before;
   they, the types and the #defines are in xgpu.c. */

/* before the frame's own buffers are written */
static void gpu_before_frame_write(void)
{
	if (!two_buffers)
		gpu_finish_frame();
}

static void gpu_peek(void)
{
	flip_poll();
	if (!overlay_on || !frame_pending || overlay_done)
		return;
	Xe_pSyncFromDevice(xe, xe->rb + 0x10100, 4);
	if (*(volatile uint32_t *)(xe->rb + 0x10100) == (uint32_t)xe->frameidx)
		overlay_done = mftb();
}

/* the frame kicked last is seen done by the GPU at `done`: its path on this thread and the GPU, for the game's thread's
gate (OpenCE xenon_present_gate.c), once a frame. (halo_overlap9 noted it only when the early flip gave the picture,
which at 60 frames a second it nearly never does: the next present comes 1.5 ms after the kick and waits for the GPU
itself. So the gate never had 64 paths and never acted: ov9_bg_s0, ov9_a10_s0, ov9_wiz_s0, every "present gate" line) */
static void frame_path_note(uint64_t done)
{
	if (frame_path_noted)
		return;
	frame_path_noted = 1;
	xenon_gpu_tail_ticks = (uint32_t)done - frame_batch_began - (uint32_t)frame_take_wait;
	xenon_gpu_tail_count++;
}

static void gpu_finish_frame(void)
{
	uint64_t before;
	static int said;
	int finished = 1;

	if (!frame_pending)
		return;
	frame_pending = 0;
	before = mftb();
	for (;;)
	{
		Xe_pSyncFromDevice(xe, xe->rb + 0x10100, 4);   /* (libxenon's SCRATCH_WRITEBACK) */
		if (*(volatile uint32_t *)(xe->rb + 0x10100) == (uint32_t)xe->frameidx)
			break;
		wait_turn();
		if (tb_diff_msec(mftb(), before) >= 5000)
		{
			if (!said)
				printf("xgpu: the GPU did not finish a frame within 5 seconds; going on without waiting\n");
			stall_say("a frame's end");
			said = 1;
			finished = 0;
			break;
		}
	}
	waited_since(before);
	if (finished)
		frame_path_note(mftb());
	xe->frameidx++;
	marks_finished((uint32_t)before, (uint32_t)mftb(), finished);
	counters_finished(finished);
	visibility_finished(finished);
	if (xenon_lag_frame)
		xenon_lag_frame(2);
	Xe_VBReclaim(xe);
	gpu_wait_ms += (unsigned int)tb_diff_msec(mftb(), before);
	/* (the GPU's time on the frame: to when it was first seen finished, gpu_peek, or to now. Direct draws hand the next
	frame over while this one may still be drawn: that one's time begins when this one is done) */
	{
		const uint64_t done = overlay_done ? overlay_done : mftb();

		frame_gpu_ticks = (uint32_t)(done - overlay_submitted);
		xenon_gpu_frame_before[0] = (uint32_t)overlay_submitted;
		xenon_gpu_frame_before[1] = (uint32_t)done;
		if (gpu_handed_at < done)
			gpu_handed_at = done;
	}
	overlay_done = 0;
	frame_ticks[1] += (uint32_t)(mftb() - before);
}

/* Halo 360 FPS (2026-12-14): the early flip (HALO_XENON_FLIP_OWN, on unless 0). Before, a finished picture was given to
the display by the next present, after that present's batch: one refresh more from the controller to the screen. Now
the drawing layer's thread gives it as soon as it sees the GPU done (from each draw, the present's start and its idle
wait: xenon_gpu_flip_poll), without waiting for the GPU or the blank; the display takes it at its next blank. The next
present only waits for that take, as before, before it resolves into the other buffer. It also sees the take, for the
game's thread (xenon_gpu_taken_frames, OpenCE xenon_present_gate.c), and the frame's path on this thread and the GPU
(xenon_gpu_tail_ticks: from the batch's start to the GPU done, less the present's wait for the take before).
Not with one screen buffer, 30 frames a second, a frame to be saved, HALO_XENON_EMIT_THREAD, or HALO_XENON_PACE=0.
Timeline and bad orders. */
static void flip_poll(void)
{
	uint64_t now;

	if (flip_early <= 0 || !double_buffer || emit_thread)
		return;
	now = mftb();
	if (now - flip_polled_at < FLIP_POLL_TICKS)
		return;
	flip_polled_at = now;
	/* (the take, seen before the next present: for the game's thread) */
	if (screen_asked && !screen_taken_seen && screen_taken())
	{
		screen_taken_seen = 1;
		screen_taken_at = take_time(screen_asked_at, screen_asked_line, now);
		if (screen_taken_at > now)
			screen_taken_at = now;
		take_seen(screen_taken_at);
	}
	if (!flip_early_frame || !frame_pending)
		return;
	Xe_pSyncFromDevice(xe, xe->rb + 0x10100, 4);
	if (!flip_may_ask(screen_ready, screen_asked, *(volatile uint32_t *)(xe->rb + 0x10100), (uint32_t)xe->frameidx))
		return;
	/* (the GPU is done: the frame's path, and the picture to the display; not in the blank that took the one before, but
	at the first look after it: flip_own.h) */
	frame_path_note(now);
	if (flip_same_blank(now, screen_taken_at, &measured_display))
		return;
	screen_show(screen->ptr);
	screen_asked = 1;
	screen_asked_at = mftb();
	screen_asked_line = display_read(DISPLAY_LINE) & 0xFFFF;
	flips_early++;
	flip_early_frame = 0;
}

static uint32_t hardware_thread_now(void)
{
	uint32_t id;

	__asm__ volatile("mfspr %0, 1023" : "=r"(id));
	return id;
}

void xenon_gpu_flip_poll(void)
{
	if (!emit_thread && hardware_thread_now() == present_thread)
	{
		/* (direct draws: no draw passes here to look whether the GPU has finished, for the numbers on the screen) */
		if (direct_on)
			gpu_peek();
		else
			flip_poll();
	}
}

static int flip_early_read(void)
{
	if (flip_early < 0)
	{
		const char *setting = getenv("HALO_XENON_FLIP_OWN");

		flip_early = !(setting && setting[0] == '0') && measured_display.refresh;
		printf("xgpu: a finished picture goes to the display as soon as the GPU is seen done (HALO_XENON_FLIP_OWN=%s)%s\n",
			setting ? setting : "unset, on", measured_display.refresh ? "" : ": NOT, the display was not measured");
	}
	return flip_early;
}
