/* xgpu_pass_times.inl: how long the GPU takes over each pass of a frame (HALO_XENON_PASS_TIMES=1, a measurement switch;
   2: also over each see-through group by its shader's name, OpenCE rasterizer_transparent_geometry.c; 3: over each pixel
   program in place of the passes, by its fingerprint in the shader file: which of them are worth writing anew).
   Part of xbox360/graphics/xgpu.c, which #includes it: not compiled on its own.

   The game names what it is about to draw (xenon_gpu_pass); the name travels in the frame's list like the draws, so the
   marks come in the frame's order whichever thread recorded them. A mark is a time stamp of the GPU's own: its clock
   (498.75 MHz) written into memory once every pixel before it is done (PM4_EVENT_WRITE_SHD, PS_DONE_TS, bit 31), and
   nothing waits for it. From one mark to the next is what the pass added to the frame: passes overlap as they do unmarked,
   and the sum is the frame's own time. The marks of a frame are read when their place is needed again, four frames later;
   every 300 frames a line in the log, the longest first, and one with the slowest frame's. All of it is the hand-off's
   thread's; the game's side only writes names into its lists.

   Until 2026-12-21 a mark had the GPU finish what it had (WAIT_UNTIL, the 3D pipe idle and clean) and copy a counter: the
   sum was more than the frame's time, and in 6 of 14 runs the GPU stood still for good (xgpu_stall.inl says where, should
   it come back). */

int xenon_gpu_pass_times(void) { return 0; }
static void pass_mark(const char *name) { (void)name; }
static void pass_frame_end(void) {}

