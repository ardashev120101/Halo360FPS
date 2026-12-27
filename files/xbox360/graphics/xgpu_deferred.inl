/* xgpu_deferred.inl: the deferred draws: the jobs handed to another thread and the end-of-frame flush.
   Part of xbox360/graphics/xgpu.c, which #includes it at its end: not compiled on its own. One translation unit,
   so the layer's file-scope variables stay static and GCC addresses them as before;
   they, the types and the #defines are in xgpu.c. */

static void job_run(void)
{
	unsigned int index;

	if (job.vertex_to > job.vertex_from)
	{
		Xe_VB_Lock(xe, job.vertices, (int)job.vertex_from, (int)(job.vertex_to - job.vertex_from), XE_LOCK_WRITE);
		Xe_VB_Unlock(xe, job.vertices);
	}
	if (job.index_to > job.index_from)
	{
		Xe_IB_Lock(xe, job.indices, (int)(job.index_from * 2), (int)((job.index_to - job.index_from) * 2), XE_LOCK_WRITE);
		Xe_IB_Unlock(xe, job.indices);
	}
	emit_vertices = job.vertices;
	emit_indices = job.indices;
	emit_constants = job.constants;
	for (index = 0; index < job.draw_count; index++)
		draw_emit(&main_emitter, &job.draws[index].draw, &job.draws[index]);
	target_switch(0, 0);
	gpu_finish_frame();   /* (the frame before this one) */
	Xe_SetClearColor(xe, job.clear_color);
	screen_wait(job.refreshes);
	frame_resolve(job.draw_count != 0);
	/* (with tests to read: after the drawing has gone idle, as xenon_gpu_present) */
	if (job.visibility >= 0)
		Xe_pBlockUntilIdle(xe);
	Xe_pStep(xe, xe->frameidx);
	Xe_Execute(xe);
	visibility_pending = job.visibility;
	frame_pending = 1;
}

/* the posted job, if nobody has started it: done here and now, by whichever thread calls */
static void job_take(void)
{
	if (__sync_bool_compare_and_swap(&job_state, 1, 2))
	{
		job_run();
		__sync_synchronize();
		job_state = 0;
	}
}

/* from the borrowed thread's wait loop */
void xenon_gpu_idle_work(void)
{
	if (job_state == 1)
		job_take();
}

/* the game's thread: from here on no other thread is in libxenon or in a frame's noted draws */
static void job_wait(void)
{
	uint64_t started;
	static int said;

	if (!job_state)
		return;
	job_take();
	started = mftb();
	while (job_state)
		if (tb_diff_msec(mftb(), started) >= 10000)
		{
			if (!said)
				printf("xgpu: a frame handed to another thread was not finished within 10 seconds; going on\n");
			said = 1;
			break;
		}
}

/* (timed for the profiler's record of each frame; a flush inside a flush is counted once) */
static void flush_deferred(void)
{
	uint64_t before = mftb();

	frame_ticks_depth++;
	flush_deferred_body();
	if (!--frame_ticks_depth)
		frame_ticks[0] += (uint32_t)(mftb() - before);
}

static void flush_deferred_body(void)
{
	unsigned int index;

	job_wait();
	if (!deferred_count)
		return;
	frame_flushes++;
	emit_vertices = vertices;
	emit_indices = indices;
	emit_constants = deferred_constants;
	mark_put(MARK_FLUSH, deferred_count, 0, 0);
	if (vertex_used > vertex_synced)
	{
		Xe_VB_Lock(xe, vertices, (int)vertex_synced, (int)(vertex_used - vertex_synced), XE_LOCK_WRITE);
		Xe_VB_Unlock(xe, vertices);
	}
	if (index_used > index_synced)
	{
		Xe_IB_Lock(xe, indices, (int)(index_synced * 2), (int)((index_used - index_synced) * 2), XE_LOCK_WRITE);
		Xe_IB_Unlock(xe, indices);
	}
	/* (what is written after this starts 64 KB further on at least, so that
	   no piece of memory the GPU reads for these draws is one that later
	   draws of the frame will have written into after it was read) */
	if (((vertex_used + 65535u) & ~65535u) <= VERTEX_BYTES)
		vertex_used = (vertex_used + 65535u) & ~65535u;
	if (((index_used + 32767u) & ~32767u) <= INDEX_COUNT)
		index_used = (index_used + 32767u) & ~32767u;
	vertex_synced = vertex_used;
	index_synced = index_used;
	mark_put(MARK_UNLOCKED, 0, 0, 0);
	depth_first();
	for (index = 0; index < deferred_count; index++)
	{
		draw_emit(&main_emitter, &deferred[index].draw, &deferred[index]);
	}
	mark_put(MARK_DRAWS_DONE, deferred_count, 0, 0);
	/* (a small picture still being drawn into is copied, and the screen is what is drawn to again) */
	target_switch(0, 0);
	deferred_count = deferred_constant_count = 0;
	/* (HALO_XENON_LAYER's 8: the check mode's counts, every 600 flushes) */
	if (LEAN_CHECK() && ++lean_flushes % 600 == 0)
	{
		unsigned int one;

		printf("xgpu: check: %lu draws read back, %lu differ, %lu forgotten; by kind: draws with control %lu, texture fetch %lu, "
			"shader constants %lu differing\n", lean_check.checked, lean_check.differ, lean_check.forgotten,
			lean_check.differ_control, lean_check.differ_fetch, lean_check.differ_alu);
		/* (the first differences, once they are all there) */
		for (one = 0; one < lean_check.first_count && lean_check.first_count == 8 && !lean_said; one++)
			printf("xgpu: check: first differences %u: draw %lu register %04x the GPU %08x libxenon's array %08x\n", one,
				lean_check.first[one].draw, lean_check.first[one].reg, lean_check.first[one].gpu, lean_check.first[one].array);
		lean_said = lean_said || lean_check.first_count == 8;
	}
}
