/*
DRAW_HAND_OVER.C: see draw_hand_over.h.
*/

#include "cseries.h"
#include "draw_hand_over.h"

void draw_hand_over_statics(
	void)
{
	if (!halo_draw_side_on() || halo_draw_side())
		return;
	observer_hand_over();
	scripted_camera_hand_over();
	antennas_hand_over();
	particles_hand_over();
	lights_hand_over();
	object_bounds_cache_hand_over();
	pal_tags_hand_over();
}
