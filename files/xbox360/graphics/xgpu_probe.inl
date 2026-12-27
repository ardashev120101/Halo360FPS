/* xgpu_probe.inl: draw times and the pixel probe (looking tools, off unless set).
   Part of xbox360/graphics/xgpu.c, which #includes it at its end: not compiled on its own. One translation unit,
   so the layer's file-scope variables stay static and GCC addresses them as before;
   they, the types and the #defines are in xgpu.c. */

static unsigned int gpu_sync_us(void)
{
	uint64_t before;

	/* (the frame handed over before is finished first. Its end mark is xe->frameidx, not yet used up; the number written below
	would be the same one, and counting it here left the frame's own wait looking for the next number, which nobody had sent:
	five seconds, and again at every second frame after it. 2026-12-21: from direct_ring_room, in seven of fifteen runs that
	measure the passes and so put more into the ring) */
	gpu_finish_frame();
	before = mftb();

	/* (the GPU is told to wait until its drawing is idle BEFORE it writes the number back. Without
	   that the number came back as soon as the commands were read, with the pixels still being
	   drawn: a draw done a second time "took" 4 us, and the time turned up under later draws) */
	Xe_pBlockUntilIdle(xe);
	Xe_pStep(xe, xe->frameidx);
	gpu_execute();
	for (;;)
	{
		Xe_pSyncFromDevice(xe, xe->rb + 0x10100, 4);
		if (*(volatile uint32_t *)(xe->rb + 0x10100) == (uint32_t)xe->frameidx)
			break;
		wait_turn();
		if (tb_diff_msec(mftb(), before) >= 5000)
		{
			stall_say("a wait for all of it");
			break;
		}
	}
	xe->frameidx++;
	return (unsigned int)((mftb() - before) * 1000 / 49875);
}

