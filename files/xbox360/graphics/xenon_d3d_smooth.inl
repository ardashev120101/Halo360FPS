/* xenon_d3d_smooth.inl: the edges of a window's 3D view smoothed, before the HUD and the menus are drawn over it (Halo 360 FPS, 2026-12-27): EDGE SMOOTHING
in VIDEO SETUP. Part of xenon_d3d.inl, which includes it at its end; d3d8_gl.c has the same function for OpenGL (display.anti_aliasing).

The work is the console layer's (xbox360/graphics/xgpu_smooth.inl), in the draws' order: this thread's order among the parts of the picture that other threads record
(draw_parts_place). Off, the setting costs nothing here: a player asks for it. */

void halo_screen_anti_alias(short x0, short y0, short x1, short y1)
{
	extern unsigned char options_edges_smoothed(void);
	const unsigned long view[4] = { (unsigned long)x0, (unsigned long)y0, (unsigned long)(x1 - x0), (unsigned long)(y1 - y0) };
	struct xenon_view_place place;
	unsigned int width, height;

	if (!options_edges_smoothed() || !xenon_recording())
		return;
	/* (a player's half or quarter of the screen: only that) */
	xenon_gpu_screen_size(&width, &height);
	view_place_set(&place, view, (unsigned long)halo_screen_width(), SCREEN_HEIGHT, (int)width, (int)height);
	xenon_gpu_smooth(xenon_cv_own->gpu, place.part ? view_corner(place.rectangle[0], place.rectangle[1]) : 0,
		place.part ? view_corner(place.rectangle[2], place.rectangle[3]) : 0);
}
