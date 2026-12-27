/*
FILM_BOUNDS.C: see film_bounds.h.
*/

#include <stdlib.h>

#include "cseries.h"
#include "cutscene/cinematics.h"
#include "main/main.h"
#include "rasterizer/rasterizer.h"
#include "rasterizer/rasterizer_cinematics.h"
#include "rasterizer/rasterizer_lights.h"
#include "render/render.h"
#include "film_bounds.h"
#include "light_bounds.h"

/* of the window's picture; 0, 0: all of them */
static short rows_from, rows_to;

void film_bounds_window(void)
{
	rectangle2d const *view = &render.camera.viewport_bounds;
	real amount = 0.0f;

	rows_from = rows_to = 0;
	if (!render.camera.mirrored && main_get_window_count() == 1 && !rasterizer_screen_effect_is_on())
		amount = cinematic_bars_over_picture();
	if (amount > 0.0f)
	{
		cinematic_bars_rows(amount, view, &rows_from, &rows_to);
	}
}

void film_bounds_begin(void)
{
	if (rows_to > rows_from)
		picture_rows_begin(rows_from, rows_to);
}

void film_bounds_begin_fog(void)
{
	if (rows_to > rows_from && !rasterizer_sun_in_window())
		film_bounds_begin();
}

void film_bounds_end(void)
{
	light_bounds_end();
}
