/* xgpu_visibility.inl: visibility tests.
   Part of xbox360/graphics/xgpu.c, which #includes it at its end: not compiled on its own. One translation unit,
   so the layer's file-scope variables stay static and GCC addresses them as before;
   they, the types and the #defines are in xgpu.c. */

int xenon_gpu_visibility_start(void)
{
	int batch;

	if (visibility_started)
		return visibility_started > 0;
	if (!xenon_gpu_ready())
		return 0;
	visibility_started = -1;
	if (!small && screen->width == XVISIBLE_ACROSS && screen->height == XVISIBLE_DOWN)
	{
		for (batch = 0; batch < VISIBILITY_BATCHES; batch++)
			visibility[batch].copy = memalign(4096, XVISIBLE_BYTES);
		if (visibility[0].copy && visibility[1].copy)
		{
			/* (without it the shaders that would read depth give one of their own, as before) */
			depth_read_own = memalign(4096, XVISIBLE_BYTES);
			visibility_started = 1;
		}
		else
			for (batch = 0; batch < VISIBILITY_BATCHES; batch++)
			{
				free(visibility[batch].copy);
				visibility[batch].copy = NULL;
			}
	}
	printf("xgpu: visibility tests: %s\n", visibility_started > 0 ? "counted in a copy of depth" :
		"off (no memory, or not 1280x720)");
	return visibility_started > 0;
}

void xenon_gpu_visibility_test(int batch, unsigned int test, float left, float top, float right, float bottom, float z,
	unsigned int stencil_function, unsigned int stencil_reference, unsigned int stencil_mask, unsigned int from, unsigned int to)
{
	struct xenon_gpu_draw copy;

	if (visibility_started <= 0 || batch < 0 || batch >= VISIBILITY_BATCHES || test >= VISIBILITY_TESTS)
		return;
	xvisible_set(&visibility[batch].tests[test], left, top, right, bottom, z, stencil_function, stencil_reference, stencil_mask);
	visibility[batch].test_count = test + 1;
	if (!visibility_copy_stale && visibility[batch].copies && from == visibility_from && to == visibility_to)
		return;
	visibility_copy_stale = 0;
	visibility_from = from;
	visibility_to = to;
	visibility[batch].copies++;
	memset(&copy, 0, sizeof(copy));
	copy.end_frame = 4;
	copy.first_index = (unsigned int)batch;
	copy.scissor_from = from;
	copy.scissor_to = to;
	xenon_gpu_draw(NULL, &copy);
}

/* depth and stencil as they are now, into memory of XVISIBLE_BYTES: of this part of the screen (to 0: all of it). The screen is what is drawn into after it.
   (All players' tests of a picture are counted in one such memory, once it is finished, and each player's part of it has to stay as it was copied after his own
   view: until 2026-12-28 the next player's copy took the whole screen again, and with EDGE SMOOTHING, which gives up the depth of a view that is done, lights
   shone through guns or were gone for all players but the last) */
static void depth_copy_into(unsigned char *copy, unsigned int from, unsigned int to)
{
	struct XenosSurface surface;

	target_switch(0, 0);
	memset(&surface, 0, sizeof(surface));
	surface.width = 1280;
	surface.height = surface.hpitch = 720;
	surface.wpitch = 1280 * 4;
	surface.format = XE_FMT_8888 | XE_FMT_ARGB;
	surface.tiled = 1;
	surface.bypp = 4;
	surface.base = copy;
	surface.ptr = chip_address(copy);
	/* (source 4: depth and stencil, xsdk docs/HARDWARE.md, "Depth resolves") */
	if (to)
	{
		mark_put(MARK_RESOLVE_IDLE, 3, 1, 0);
		hiz_resolve_within(&surface, 4, 0, from, to);
		mark_put(MARK_RESOLVE_DONE, 3, 0, 0);
		MARK_COUNT(14);
	}
	else
		resolve_into(&surface, 4, 0, 3);
	Xe_InvalidateState(xe);
	depth_read_at = surface.ptr;
	depth_read_stale = 0;
}

static void depth_copy_make(int batch, unsigned int from, unsigned int to)
{
	depth_copy_into(visibility[batch].copy, from, to);
}

/* the frame the GPU was on is over (gpu_finish_frame); finished 0: given up, its tests count nothing */
static void visibility_finished(int finished)
{
	static uint32_t fresh[XVISIBLE_LINES / 32u], noted[XVISIBLE_NOTED];
	static struct xvisible_sum sums[VISIBILITY_TESTS];
	int batch = visibility_pending;
	uint64_t before = mftb();
	unsigned int test;

	visibility_pending = -1;
	if (batch < 0)
		return;
	if (finished && visibility[batch].copies)
	{
		memset(fresh, 0, sizeof(fresh));
		xvisible_count(visibility[batch].copy, visibility[batch].tests, visibility[batch].test_count,
			(xe->clear_stencil_z >> 8) < 0x800000, fresh, noted, sums, visibility[batch].counts);
		for (test = 0; test < visibility[batch].test_count; test++)
			visibility_pixels += sums[test].looked[0] + sums[test].looked[1] + sums[test].looked[2] + sums[test].looked[3];
	}
	visibility_us += (unsigned int)((mftb() - before) * 1000 / 49875);
	visibility_frames++;
	__sync_synchronize();
	visibility[batch].done = finished ? 1 : -1;
}

void xenon_gpu_visibility_frame(int batch)
{
	job_wait();   /* (a frame with the borrowed thread has its own in the job) */
	visibility_next = batch;
	visibility_copy_stale = 1;
}

/* 0 not yet, 1 counted, -1 given up */
int xenon_gpu_visibility_done(int batch)
{
	int done = visibility[batch].done;

	__sync_synchronize();
	return done;
}

unsigned int xenon_gpu_visibility_count(int batch, unsigned int test)
{
	return visibility[batch].counts[test];
}

void xenon_gpu_visibility_free(int batch)
{
	visibility[batch].test_count = visibility[batch].copies = 0;
	visibility[batch].done = 0;
}

void xenon_gpu_visibility_cost(unsigned int *microseconds, unsigned int *frames, unsigned int *pixels)
{
	*microseconds = visibility_us;
	*frames = visibility_frames;
	*pixels = visibility_pixels;
	visibility_us = visibility_frames = visibility_pixels = 0;
}
