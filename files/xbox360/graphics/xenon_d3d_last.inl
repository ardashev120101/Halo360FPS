/* xenon_d3d_last.inl: the picture shown last, for the loading screen (Halo 360 FPS, 2026-12-22). Part of xenon_d3d.inl, which
includes it at its end; d3d8_gl.c, "the front buffer", has the same functions for OpenGL.

The loading screen (source/interface/progress_bar.c) draws the last picture again under each new one, softer, a little
larger and fainter: the trail of its light. On the Xbox it reads the front buffer for that (GetBackBuffer with -1). Here the
last picture is kept in the screen's copy (xenon_gpu_screen_copy), which nothing else wants while a level loads: made as the
loading screen ends a picture, at its BlockUntilVerticalBlank, and read by the next. It takes the place of the copy each of
its pictures made until then, of a screen just cleared, so it costs the graphics chip nothing more; and the light had no
trail. The first picture of a loading screen has none before it: progress_bar.c asks halo_front_buffer_kept and draws no
trail, over all of the screen. (Not "the screen as it is, just cleared": a clear inside a picture is done at that picture's
end here, and a loading screen straight after a level's picture begins on that level's fog; found by a reviewer, 2026-12-22) */

static BOOL front_buffer_ready(void)
{
	if (xenon_targets_wanted() < 4 || !xenon_gpu_screen_copy())
		return FALSE;
	if (!device.front_buffer.Data)
	{
		/* (a name, no memory of its own: a place inside the back buffer's, where no other picture begins) */
		device.front_buffer = device.back_buffer;
		device.front_buffer.Common = D3DCOMMON_TYPE_SURFACE | 1;
		device.front_buffer.Data += D3DTEXTURE_ALIGNMENT;
	}
	device.front_buffer_asked = device.frame + 1;
	return TRUE;
}

static void front_buffer_take(void)
{
	if (device.front_buffer.Data && device.front_buffer_asked == device.frame + 1 && xenon_recording() &&
		xenon_gpu_screen_keep(xenon_cv_own->gpu))
		device.front_buffer_taken = device.frame + 1;
}

int halo_front_buffer_kept(void)
{
	return device.front_buffer.Data && device.front_buffer_taken == device.frame;
}

/* The loading screen's two draws have programs of their own here (this chip's
blending cuts its product down where the Mac's rounds it, and the light lost its faint parts by that). The trail's is
the one that looks at four textures. 0: there is none, and the game's own does it */
static int loading_screen_shader(const struct nv2a_pixel_shader_key *key)
{
	return xenon_gpu_pixel_shader(key->texture_modes >> 15 ? XENON_GPU_LOADING_TRAIL : XENON_GPU_LOADING_LIGHT);
}

void halo_loading_screen_draws(int now)
{
	device.loading_screen = now != 0;
}

/* How soft the trail is comes from how much softer the last picture gets each time it is drawn again. A front buffer of 640 by
480 does most of that by itself. In the Mac's build, whose screen has twice the texels, it takes the mean of two as it is made
(a spread of 1/16 of a texel, squared), and it mixes two again as it is looked at between them (1/6 on average). The console's
has the screen's own finer texels and loses far less, so the four looks stand further apart to make up for it: 0.44 of a texel
across and 0.41 down on 1280 by 720, not 0.1. (Without that the trail is made of hard streaks, and is up to 55 of 255 away from the Mac's, 2026-12-22)
*/
float halo_front_buffer_spread(float offset, int down)
{
	unsigned int width = 0, height = 0;
	float texel;

	xenon_gpu_screen_size(&width, &height);
	if (!width || !height)
		return offset;
	texel = down ? 480.0f / (float)height : 640.0f / (float)width;
	return sqrtf(offset * offset + 1.0f / 16.0f + (1.0f - texel * texel) / 6.0f);
}
