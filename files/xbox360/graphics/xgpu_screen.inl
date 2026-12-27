/* xgpu_screen.inl: another screen size, between two pictures (2026-12-24).
   Part of xbox360/graphics/xgpu.c, which #includes it at its end, as the others.

   The game's thread asks (xenon_gpu_tv_size) and looks each frame whether it is done. It is done here, at the end of a present, on the thread that has the
   display: that picture is finished and taken first, so that nothing is on its way to the display while its registers change. Then the display is measured
   anew: its refresh and the line at which it takes a new picture are others. The picture itself stays 1280x720: the display chip stretches it. */

/* the screen's library; weak: the benches that take in this layer have none of it */
extern int xv_screen_switch(int size) __attribute__((weak));
extern char xv_screen_problem[96] __attribute__((weak));

static volatile int screen_size_asked;
static int screen_size_new, screen_size_failed;

void xenon_gpu_tv_size(int size)
{
	screen_size_new = size;
	__sync_synchronize();
	screen_size_asked = 1;
}

/* 0: not done yet; 1: it is on; -1: it could not be put on, and what was on before is on */
int xenon_gpu_tv_size_done(void)
{
	return screen_size_asked ? 0 : screen_size_failed ? -1 : 1;
}

static void screen_size_now(void)
{
	uint64_t began;

	if (!screen_size_asked)
		return;
	gpu_finish_frame();
	lag_timed_screen_wait(1);
	began = mftb();
	screen_size_failed = !xv_screen_switch || xv_screen_switch(screen_size_new) != 0;
	if (double_buffer)
	{
		update_rest = display_read(GRPH_UPDATE) & ~(UPDATE_LOCK | UPDATE_PENDING);
		display_measure();
	}
	screen_taken_at = mftb();
	printf("xgpu: screen size %d: %s, %u ms\n", screen_size_new, !screen_size_failed ? "on" : xv_screen_problem ? xv_screen_problem : "no code for it",
		(unsigned int)tb_diff_msec(mftb(), began));
	__sync_synchronize();
	screen_size_asked = 0;
}
