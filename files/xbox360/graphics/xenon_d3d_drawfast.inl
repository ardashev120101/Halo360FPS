/*
XENON_D3D_DRAWFAST.INL

Halo 360 FPS experiment "drawfast" (2026-12-09), what is left of it on the recording side since direct draws
(2026-12-21): the parts of HALO_XENON_DRAWFAST (game/source/platform/graphics/xenon_drawfast.h) included by xenon_d3d.inl.

  1  index ranges: xenon_df_index_range_pick, for xenon_d3d_draw
  32 the visibility tests' counts logged by game step (xenon_df_visibility_counted), to compare two runs at the same steps

(8, the batch's lines, and 4, bare visibility items, went with the batch of written-down calls.)
*/

/* ---------- 1. an indexed draw's smallest and largest index */

static __inline__ void xenon_df_index_range_pick(const WORD *indices, unsigned long count, unsigned long *smallest,
	unsigned long *largest)
{
	if (xenon_drawfast_on(XENON_DF_INDEX))
		xenon_df_index_range_game(indices, count, smallest, largest);
	else
		xenon_df_index_range_plain(indices, count, smallest, largest);
}

/* ---------- 32. the visibility tests' counts by game step

The game's thread notes each frame's game step as it writes the frame's end down (xenon_df_visibility_frame);
the hooks, as each test's count comes back (xenon_visibility_collect), add it to the sums of the 30 steps it
belongs to, and log them when the next 30 begin: "steps a-b (start s): tests, tests with pixels, a sum of every
slot and count in order". With HALO_FIXED_STEP=1 the same steps draw the same pictures, so two runs' lines at the
same steps can be compared (with and without bit 4). */
static unsigned long xenon_df_frame_steps[256];   /* (start << 20 | step) + 1 by frame, 0 unknown */
static struct
{
	unsigned long key, tests, seen, sum;
} xenon_df_visibility_steps;

/* the game's thread: the frame being ended is at the game's current step */
static void xenon_df_visibility_frame(long frame)
{
	extern long xenon_state_tick_now(long *start);
	long start = 0, step;

	if (!xenon_drawfast_on(XENON_DF_CHECK))
		return;
	/* (the state check's last step, -1 without HALO_STATE_HASH: then nothing is summed) */
	step = xenon_state_tick_now(&start);
	xenon_df_frame_steps[(unsigned long)frame & 255] = step < 0 ? 0 :
		((unsigned long)start << 20 | ((unsigned long)step & 0xfffff)) + 1;
}

/* the hooks (or whichever thread collects): a test of that frame came back with pixels */
static void xenon_df_visibility_counted(unsigned long frame, unsigned long slot, unsigned int pixels)
{
	unsigned long key;

	if (!xenon_drawfast_on(XENON_DF_CHECK) || !xenon_df_frame_steps[frame & 255])
		return;
	key = xenon_df_frame_steps[frame & 255] - 1;
	key = (key >> 20) << 20 | (key & 0xfffff) / 30;
	if (key != xenon_df_visibility_steps.key)
	{
		if (xenon_df_visibility_steps.tests)
			platform_log("xenon: drawfast check: visibility steps %lu-%lu (start %lu): tests %lu, with pixels %lu, "
				"sum %08lx", (xenon_df_visibility_steps.key & 0xfffff) * 30, (xenon_df_visibility_steps.key & 0xfffff) * 30 + 29,
				xenon_df_visibility_steps.key >> 20, xenon_df_visibility_steps.tests, xenon_df_visibility_steps.seen,
				xenon_df_visibility_steps.sum);
		xenon_df_visibility_steps.key = key;
		xenon_df_visibility_steps.tests = xenon_df_visibility_steps.seen = 0;
		xenon_df_visibility_steps.sum = 2166136261UL;
	}
	xenon_df_visibility_steps.tests++;
	xenon_df_visibility_steps.seen += pixels != 0;
	xenon_df_visibility_steps.sum = (xenon_df_visibility_steps.sum ^ (slot << 20 ^ pixels)) * 16777619UL;
}
