/* xgpu_display.inl: the display: its registers, the screen's buffers, its measure, the wait for the screen.
   Part of xbox360/graphics/xgpu.c, which #includes it at its end: not compiled on its own. One translation unit,
   so the layer's file-scope variables stay static and GCC addresses them as before;
   they, the types and the #defines are in xgpu.c. */

/* a take seen: its time, then the count (the game's thread reads them the other way round) */
static void take_seen(uint64_t at)
{
	xenon_gpu_last_take_at = (uint32_t)at;
	xenon_gpu_takes_at[xenon_gpu_taken_frames % 8] = (uint32_t)at;
	__sync_synchronize();
	xenon_gpu_taken_frames++;
	overlay_take(at);
}

/* (who waits, for the log should the game stand still: xbox360/crash/xenon_stands.c; the launcher and the benches have none) */
extern void xenon_stand(const void *place, const void *frame) __attribute__((weak));

static void wait_turn(void)
{
	int turn;

	if (xenon_stand)
		xenon_stand(__builtin_return_address(0), *(const void *const *)__builtin_frame_address(0));
	if (wait_low < 0)
		wait_low = !(getenv("HALO_XENON_PLACE") && getenv("HALO_XENON_PLACE")[0] == '0');
	if (!wait_low)
		return;
	/* (low priority for the nap: or 31,31,31 alone only stalls and leaves the priority; back to normal,
	   T1's host's own, after. Review 1 of the coarse split, finding 2) */
	__asm__ volatile("or 1,1,1");
	for (turn = 0; turn < 32; turn++)
		__asm__ volatile("or 31,31,31");
	__asm__ volatile("or 2,2,2");
}

/* This hardware thread has done nothing but wait since `began` (xbox360/system/xenon_threads.c counts it; the launcher and the
   benches have none). Told at a wait's end, not nap by nap: a look at the display between two of wait_turn's naps takes longer than the
   nap. Until 2026-12-24 nobody told it, and the counter on the screen had the wait for the screen as work: 88 to 100 % of this hardware
   thread on the menus, where it works for a tenth of the time */
extern void xenon_threads_waited(uint32_t ticks) __attribute__((weak));

static void waited_since(uint64_t began)
{
	if (xenon_threads_waited)
		xenon_threads_waited((uint32_t)mftb() - (uint32_t)began);
}

static uint32_t display_read(unsigned int index)
{
	uint32_t value;
	int tries;

	for (tries = 0; tries < 1000; tries++)
	{
		uint32_t before = xe->regs[DISPLAY_LINE] & 0xFFFF;

		value = xe->regs[index];
		/* (2026-12-21) and twice the same: a read can come back wrong, and has more often since the direct draws; why is not
		   known. One wrong "not pending" ended the wait for the display, and the next picture was copied over the one on the
		   screen: up to 270 of 818 pictures in ten seconds (halo_dd16 to dd28, "not taken two refreshes after the blank", over
		   60 pictures a second made); 20 at the most in any run before the direct draws. Two reads can be wrong together (188
		   of 758, halo_dd29): screen_taken goes by the clock too */
		if (before <= 1124 && value != 0xFFFFFFFFu && xe->regs[index] == value && (xe->regs[DISPLAY_LINE] & 0xFFFF) <= 1124)
			return value;
		display_bad_reads++;
	}
	display_give_up("a display register read wrong 1000 times in a row; its last value is used");
	return value;
}

/* (0x6534 bit 12 is not a blank flag: it comes on at line 720, where the blank begins, and stays on
   to about line 302 of the next frame. Only its rising edge is used, by screen_wait) */
static int display_in_blank(void)
{
	return (display_read(DISPLAY_STATUS) & 0x1000) != 0;
}

/* (every give-up is said: the first 5, then counted in the 10-second line) */
static void display_give_up(const char *what)
{
	/* (raw reads here, not display_read, which gives up through this) */
	if (display_gave_up++ < 5)
		printf("xgpu: %s; going on (line %u, 0x6144 %08x, as read)\n", what, (unsigned int)(xe->regs[DISPLAY_LINE] & 0xFFFF),
			(unsigned int)xe->regs[GRPH_UPDATE]);
}

static void screen_setup(void)
{
	const char *setting = getenv("HALO_XENON_DOUBLE_BUFFER");
	uint32_t bytes = (uint32_t)screen->wpitch * (((uint32_t)screen->height + 31u) & ~31u);
	unsigned int control = xe->regs[FLIP_CONTROL];

	if (setting && setting[0] == '0')
	{
		printf("xgpu: one screen buffer (HALO_XENON_DOUBLE_BUFFER=0): frames may tear\n");
		return;
	}
	if (screen->ptr + bytes > SCREEN_SECOND || bytes > 0x400000u)
	{
		printf("xgpu: HALO_XENON_DOUBLE_BUFFER not used: the screen at %08x, %u bytes, does not fit below %08x\n",
			(unsigned int)screen->ptr, (unsigned int)bytes, SCREEN_SECOND);
		return;
	}
	screen_address[0] = screen->ptr;
	screen_address[1] = SCREEN_SECOND;
	screen->ptr = SCREEN_SECOND;
	screen->base = (void *)(long)SCREEN_SECOND;
	double_buffer = 1;
	xe->regs[FLIP_CONTROL] = 0;
	update_rest = display_read(GRPH_UPDATE) & ~(UPDATE_LOCK | UPDATE_PENDING);
	printf("xgpu: two screen buffers, %08x and %08x, taken by the display at its vertical blank (HALO_XENON_DOUBLE_BUFFER=0: one); "
		"flip control was %u, now %u\n", (unsigned int)screen_address[0], (unsigned int)screen_address[1], control,
		(unsigned int)xe->regs[FLIP_CONTROL]);
	display_measure();
}

/* until the blank behind the picture that is being sent begins, a refresh at the most: for a picture of another size alone. The Guide's,
which the system draws over ours, is 852 by 480. The display goes by a new width at once, but it takes a new address only in the blank:
in between it read one picture by the other's width, one scrambled picture each time the Guide opened or closed (up to 0.5.3656; filmed
2027-01-01). In the blank it takes the address at once, too (display_measure_blank) */
static void screen_blank_awaited(void)
{
	const uint64_t began = mftb();

	/* (the bit stays on into the next picture: only its coming on says where the blank begins) */
	while (display_in_blank() && mftb() - began < TIMEBASE_TICKS_A_SECOND / 1000 * 40)
		;
	while (!display_in_blank() && mftb() - began < TIMEBASE_TICKS_A_SECOND / 1000 * 40)
		;
}

/* the shown buffer's address to the display (screen_address_write: 1 if the display was seen to hold it for its take;
screen_show also counts it, or says it was not) */
static int screen_address_write(uint32_t address)
{
	uint64_t began;
	int held;

	if (over_size_changes())
		screen_blank_awaited();
	began = mftb();
	/* (rs600_page_flip: lock, address, wait for pending to go high, unlock. The register's other bits as they were at the
	start: read here they could be another register's) */
	xe->regs[GRPH_UPDATE] = update_rest | UPDATE_LOCK;
	address = over_address(address);      /* (the system's picture in the place of ours, while its Guide is open: over_xsdk.inl) */
	xe->regs[GRPH_ADDRESS] = address;
	while (!(display_read(GRPH_UPDATE) & UPDATE_PENDING) && mftb() - began < 49875u / 10)
		wait_turn();
	held = (display_read(GRPH_UPDATE) & UPDATE_PENDING) != 0;
	xe->regs[GRPH_UPDATE] = update_rest;
	return held;
}

/* the display has taken the picture given to it (flip_own.h: its word is believed once the take is due) */
static int screen_taken(void)
{
	return flip_take_due(mftb(), screen_asked_at, screen_asked_line, &measured_display) &&
		!(display_read(GRPH_UPDATE) & UPDATE_PENDING);
}

static void screen_show(uint32_t address)
{
	if (screen_address_write(address))
		flips_held++;
	else
		display_give_up("the display's pending bit did not go high within 0.1 ms of a new screen address");
}

/* Halo 360 FPS (2026-12-15, gate-dynamic): the display's refresh, lines and take line (display_timing.h), measured once
here with two buffers and flip control 0, for the early flip's take times and the game's present gate
(xenon_gpu_refresh_ticks). Without them (a measure refused or given up) the early flip stays off and the present
waits as before. About six refreshes, at the start-up picture. */
static uint64_t display_measure_limit(void)
{
	/* (each step's limit: five refreshes of the slowest mode libxenon sets, 50 Hz: xenos_videomodesdata.h, PAL50) */
	return 5ull * TIMEBASE_TICKS_A_SECOND / 50;
}

/* (tried up to three times: a read retried by display_read can leave more than a line between two reads, and the
measure is refused; a few such reads in a row are rare, and each try is about five refreshes) */
static int display_measure_wraps(void)
{
	int tries;

	for (tries = 0; tries < 3; tries++)
	{
		struct display_wraps wraps = { .wraps = 0 };
		uint64_t began = mftb();

		while (!display_wraps_note(&wraps, mftb(), display_read(DISPLAY_LINE) & 0xFFFF))
			if (mftb() - began > display_measure_limit() * DISPLAY_MEASURE_WRAPS)
				return 0;
		if (display_timing_from_wraps(&wraps, &measured_display))
			return 1;
	}
	return 0;
}

/* the buffer that is shown: the one that is not written next. At the start libxenon's, which screen_setup leaves shown */
static uint32_t screen_shown_address(void)
{
	return screen->ptr == screen_address[0] ? screen_address[1] : screen_address[0];
}

/* the address shown, written again (nothing on the screen changes) and its take seen: the line right after. The
address is the one we know (screen_shown_address), not the address register read back
(a crash report once read 0x6110 as 0xffffffff: the note at the display's size reads below). Not counted in the ten-second line. Up to
three writes if the display is not seen to hold one, as for the wraps */
static int display_measure_take(int first)
{
	uint64_t began;
	int tries = 0;

	while (!screen_address_write(screen_shown_address()))
		if (++tries == 3)
			return 0;
	began = mftb();
	while (display_read(GRPH_UPDATE) & UPDATE_PENDING)
		if (mftb() - began > display_measure_limit())
			return 0;
	return display_take_note(&measured_display, display_read(DISPLAY_LINE) & 0xFFFF, first);
}

/* the same address written in the blank, past the take line: taken at once, or at the next take line? Returns the time it
took (ticks), 0 if it was not seen (it is then taken to be at once) */
static uint64_t display_measure_blank(void)
{
	uint64_t began = mftb();
	uint32_t line;

	do
	{
		if (mftb() - began > display_measure_limit())
			return 0;
		line = display_read(DISPLAY_LINE) & 0xFFFF;
	}
	while (line < measured_display.take_line + 3 || line + 3 > measured_display.lines);
	began = mftb();
	screen_address_write(screen_shown_address());
	while (display_read(GRPH_UPDATE) & UPDATE_PENDING)
		if (mftb() - began > display_measure_limit())
			return 0;
	began = mftb() - began;
	measured_display.blank_waits = began > measured_display.refresh / 2;
	return began;
}

static void display_measure(void)
{
	int measured = display_measure_wraps() && display_measure_take(1) && display_measure_take(0);
	uint64_t blank = measured ? display_measure_blank() : 0;

	if (!measured)
		measured_display = (struct display_timing){ .refresh = 0 };
	xenon_gpu_refresh_ticks = (uint32_t)measured_display.refresh;
	if (measured)
		printf("xgpu: the display: a refresh %u us (%u.%02u a second), %u lines, a new address taken at line %u, and one written "
			"in the blank after %u us (measured)\n",
			(unsigned int)(measured_display.refresh * 1000000 / TIMEBASE_TICKS_A_SECOND),
			(unsigned int)(TIMEBASE_TICKS_A_SECOND / measured_display.refresh),
			(unsigned int)(TIMEBASE_TICKS_A_SECOND * 100 / measured_display.refresh % 100), measured_display.lines,
			measured_display.take_line, (unsigned int)(blank * 1000000 / TIMEBASE_TICKS_A_SECOND));
	else
		printf("xgpu: the display's refresh, lines or take line could not be measured: no early flip, no present gate\n");
}

/* the present's wait for the display to take the new address, at most: the take is due at the next blank, a refresh
away at most, and one more covers a blank missed; 40 ms if the display was not measured (the limit before 2026-12-15) */
static uint64_t take_wait_limit(void)
{
	return measured_display.refresh ? 2 * measured_display.refresh : TIMEBASE_TICKS_A_SECOND / 1000 * 40;
}

/* when the display took an address written at `asked_at` at line `line`: its take line after (flip_own.h), or `now`, as
seen, if the display was not measured */
static uint64_t take_time(uint64_t asked_at, uint32_t line, uint64_t now)
{
	return measured_display.refresh ? flip_taken_at(asked_at, line, &measured_display) : now;
}

/* the wait for the screen's refresh (HALO_XENON_PACE: refreshes, 0 for none), each at most 50 ms;
   with two buffers, the picture the GPU has finished (gpu_finish_frame has been called) is shown
   at the blank */
static void screen_wait(int refreshes)
{
	int refresh;

	if (double_buffer && screen_ready && !screen_asked)
	{
		uint64_t began = mftb();

		/* (not in the blank that took the picture before, which would never be seen: flip_own.h. A blank is about a 25th
		of a refresh) */
		while (refreshes > 0 && mftb() - began < measured_display.refresh / 8 &&
			flip_same_blank(mftb(), screen_taken_at, &measured_display))
			wait_turn();
		waited_since(began);
		screen_show(screen->ptr);
		screen_asked = 1;
		screen_asked_at = mftb();
		screen_asked_line = display_read(DISPLAY_LINE) & 0xFFFF;
	}
	/* (the early flip: the display takes the address at its next blank by itself, and the wait for the take below is
	the wait for that blank; with nothing to show, the blank is waited for as before) */
	for (refresh = flip_early > 0 && !emit_thread && double_buffer && screen_ready && refreshes == 1 ? refreshes : 0;
		refresh < refreshes;
		refresh++)
	{
		uint64_t began = mftb();

		while (display_in_blank() && mftb() - began < 49875u * 50)
		{
			wait_turn();
		}
		while (!display_in_blank() && mftb() - began < 49875u * 50)
		{
			wait_turn();
		}
		waited_since(began);
		if (mftb() - began >= 49875u * 50)
			display_give_up("the wait for the vertical blank took over 50 ms");
	}
	if (double_buffer && screen_ready)
	{
		uint64_t began = mftb(), waited;

		/* (the old picture is copied over next: only once the display has taken the new address,
		   at most two refreshes, take_wait_limit. Not waited for with HALO_XENON_PACE=0, which shows frames as they come,
		   torn, as with one buffer) */
		int taken = screen_taken_seen || screen_taken(), pending = !taken;

		while (refreshes > 0 && !taken && mftb() - began < take_wait_limit())
		{
			wait_turn();
			taken = screen_taken();
		}
		waited_since(began);
		waited = mftb() - began;
		/* (when the display took it: now, if it was waited for; else at the blank after the address was written, or
		as the poll saw it, flip_poll) */
		if (!screen_taken_seen)
			screen_taken_at = pending ? mftb() : take_time(screen_asked_at, screen_asked_line, mftb());
		if (screen_taken_at > mftb())
			screen_taken_at = mftb();
		if (refreshes > 0 && !taken)
		{
			flips_late++;
			display_give_up("the display had not taken the new screen address two refreshes after the blank (this frame may tear)");
		}
		/* (looked at once more: the display's word was wrong) */
		else if (refreshes > 0 && (display_read(GRPH_UPDATE) & UPDATE_PENDING))
		{
			flips_misread++;
			display_give_up("the display was believed to have taken the new screen address, and had not (this frame may tear)");
		}
		if (waited > flip_wait_ticks_max)
			flip_wait_ticks_max = (unsigned int)waited;
		flips++;
		/* (HALO_XENON_LAG bit 2: the display has taken the last finished frame's buffer) */
		{
			extern void (*xenon_lag_frame)(int stage);

			xenon_screen_taken_at = (uint32_t)screen_taken_at;
			if (xenon_lag_frame)
				xenon_lag_frame(3);
		}
		if (!screen_taken_seen)
			take_seen(screen_taken_at);
		screen->ptr = screen->ptr == screen_address[0] ? screen_address[1] : screen_address[0];
		screen->base = (void *)(long)screen->ptr;
		screen_ready = screen_asked = screen_taken_seen = 0;
	}
}
