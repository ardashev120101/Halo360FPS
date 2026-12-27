/*
HUD_UPSCALE.INL

A HUD sheet that has no redraw made four times its size: included by hud_hires.c, which makes it in the game, and by the tool that makes the known ones ahead with the same code.
*/

/* Catmull-Rom interpolation of the map's original texels. No font, sprite
 * rectangle, registration point or animation frame is substituted. Keeping
 * the input centres at (x + .5) also keeps the original HUD alignment. */
static void upscale_weights(float t, float *weights)
{
	float square = t * t, cube = square * t;

	weights[0] = -0.5f * t + square - 0.5f * cube;
	weights[1] = 1.0f - 2.5f * square + 1.5f * cube;
	weights[2] = 0.5f * t + 2.0f * square - 1.5f * cube;
	weights[3] = -0.5f * square + 0.5f * cube;
}

/* (Halo 360 FPS, stutter 2026-12-07) The same sums as before, term by term and in the same order, so the
same bytes: but each source byte is made a float once, not sixteen times for every texel it reaches,
and each column's and row's weights and clamped places are worked out once, not for every texel. On
the console a byte made a float goes through memory and stalls the processor:
a 128x128 sheet (a pick-up's weapon picture) took 400 ms there, one frame. */
static unsigned char *upscale_pixels(const unsigned char *bgra, unsigned long width, unsigned long height,
	unsigned long maximum)
{
	unsigned char *out;
	float *source, *weights_x, *weights_y;
	long *places_x, *places_y;
	unsigned long x, y, channel, at;

	if (!bgra || !width || !height || width > maximum || height > maximum)
		return NULL;
	out = malloc(width * height * 16 * 4);
	source = malloc(width * height * 4 * sizeof(float));
	weights_x = malloc(width * 4 * 4 * sizeof(float));
	weights_y = malloc(height * 4 * 4 * sizeof(float));
	places_x = malloc(width * 4 * 4 * sizeof(long));
	places_y = malloc(height * 4 * 4 * sizeof(long));
	if (!out || !source || !weights_x || !weights_y || !places_x || !places_y)
	{
		free(out);
		out = NULL;
		goto done;
	}
	for (at = 0; at < width * height * 4; at++)
		source[at] = bgra[at];
	for (x = 0; x < width * 4; x++)
	{
		float sx = (x + 0.5f) * 0.25f - 0.5f;
		long ix = (long)sx, column;

		if (sx < ix) ix--;
		upscale_weights(sx - ix, weights_x + x * 4);
		for (column = 0; column < 4; column++)
		{
			long px = ix + column - 1;

			if (px < 0) px = 0;
			if (px >= (long)width) px = width - 1;
			places_x[x * 4 + column] = px;
		}
	}
	for (y = 0; y < height * 4; y++)
	{
		float sy = (y + 0.5f) * 0.25f - 0.5f;
		long iy = (long)sy, row;

		if (sy < iy) iy--;
		upscale_weights(sy - iy, weights_y + y * 4);
		for (row = 0; row < 4; row++)
		{
			long py = iy + row - 1;

			if (py < 0) py = 0;
			if (py >= (long)height) py = height - 1;
			places_y[y * 4 + row] = py;
		}
	}
	for (y = 0; y < height * 4; y++)
	{
		const float *wy = weights_y + y * 4;
		const long *py = places_y + y * 4;

#ifdef HALO_XENON
		/* (Halo 360 FPS) a turn for the loader, which shares this hardware thread, every 4 rows (3 ms) */
		if (!(y & 3))
		{
			extern void xenon_thread_yield(void);
			extern volatile int xenon_threads_stopping;

			xenon_thread_yield();
			/* (the game quits: not made) */
			if (xenon_threads_stopping)
			{
				free(out);
				out = NULL;
				goto done;
			}
		}
#endif
		for (x = 0; x < width * 4; x++)
		{
			const float *wx = weights_x + x * 4;
			const long *px = places_x + x * 4;

			for (channel = 0; channel < 4; channel++)
			{
				float value = 0.0f;
				long row, column;
				unsigned long source_channel = channel == 0 ? 2 : channel == 2 ? 0 : channel;

				for (row = 0; row < 4; row++)
				{
					const float *line = source + py[row] * width * 4 + source_channel;

					for (column = 0; column < 4; column++)
						value += line[px[column] * 4] * wy[row] * wx[column];
				}
				out[(y * width * 4 + x) * 4 + channel] =
					(unsigned char)(value < 0 ? 0 : value > 255 ? 255 : value + 0.5f);
			}
		}
	}
done:
	free(source);
	free(weights_x);
	free(weights_y);
	free(places_x);
	free(places_y);
	return out;
}
