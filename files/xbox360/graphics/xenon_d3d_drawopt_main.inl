/* xenon_d3d_drawopt_main.inl: Halo 360 FPS drawopt, the game's thread's side. Part of xenon_d3d.inl, #included after its
hooks' section (device is the game's device here). (Bit 8, immediate-mode written registers, was dropped 2026-12-16:
slower on the game's thread and a longer tail on the hooks'.) */

/* the memcpy census, only in a build that links it (BUILD_MEMCOUNT=1): its report
from the game's thread every 600 frames, never from inside a memcpy */

static void xenon_memcount_frame(void)
{
	static unsigned long frames;

	if (memcount_report && !(++frames % 600))
		memcount_report(frames);
}
