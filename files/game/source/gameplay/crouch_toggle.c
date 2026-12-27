/*
CROUCH_TOGGLE.C

Halo 360 FPS: a press that crouches until the next (crouch_toggle.h).
*/

#include "crouch_toggle.h"

void crouch_toggle_forget(struct crouch_toggle *toggle)
{
	toggle->crouching = 0;
	toggle->held = 1;
}

int crouch_toggle_step(struct crouch_toggle *toggle, long unit_index, long time, int held, int press)
{
	if (toggle->unit_index != unit_index || time < toggle->time)
		crouch_toggle_forget(toggle);
	toggle->unit_index = unit_index;
	toggle->time = time;
	if (press == _crouch_press_lost)
		toggle->held = 1;
	else if (!held)
		toggle->held = 0;
	else if (!toggle->held && (press == _crouch_press_taken || toggle->crouching))
	{
		toggle->crouching = !toggle->crouching;
		toggle->held = 1;
	}
	return toggle->crouching;
}
