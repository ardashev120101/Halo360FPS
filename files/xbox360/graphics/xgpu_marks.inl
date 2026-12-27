/* xgpu_marks.inl: the GPU's marks and performance counters.
   Part of xbox360/graphics/xgpu.c, which #includes it at its end: not compiled on its own. One translation unit,
   so the layer's file-scope variables stay static and GCC addresses them as before;
   they, the types and the #defines are in xgpu.c. */

/* a colour as the GPU's fast memory keeps it, red in the low byte: until 2026-12-03 a clear's colour was
   given as it is, and the fog-coloured background of 343 Guilty Spark was (70, 45, 40) for (40, 45, 70) */
static uint32_t red_low(uint32_t argb)
{
	return (argb & 0xFF00FF00u) | ((argb >> 16) & 0xFFu) | ((argb & 0xFFu) << 16);
}

static void mark_put(unsigned int kind, unsigned int arg, int idle, int event) { (void)kind, (void)arg, (void)idle, (void)event; }
static void marks_start(void) {}
static void marks_handed_over(unsigned int frame, uint32_t present_begin, uint32_t kick_begin, uint32_t kick_end, uint32_t dwords)
{
	(void)frame, (void)present_begin, (void)kick_begin, (void)kick_end, (void)dwords;
}
static void marks_finished(uint32_t wait_begin, uint32_t wait_end, int finished) { (void)wait_begin, (void)wait_end, (void)finished; }
static void counters_start(void) {}
static void counters_frame_end(uint32_t frame) { (void)frame; }
static void counters_finished(int finished) { (void)finished; }

/* a copy out of the GPU's fast memory, between two marks */
static void resolve_into(struct XenosSurface *surface, int source, int clear, int why)
{
	mark_put(MARK_RESOLVE_IDLE, (unsigned int)why, 1, 0);
	Xe_ResolveInto(xe, surface, source, clear);
	mark_put(MARK_RESOLVE_DONE, (unsigned int)why, 0, 0);
	MARK_COUNT(14);
}
