/*
CROUCH_TOGGLE.H

Halo 360 FPS: CROUCH: TOGGLE of ADVANCED CONTROLS (2026-12-23): a press
of the crouch button crouches, and the next stands up. Kept in a spare bit of
the profile's flags (player_profile_last_difficulty.h says which are used), so
the profile's size and older builds' reading of it stay.
*/
#ifndef HALO_CROUCH_TOGGLE_H
#define HALO_CROUCH_TOGGLE_H

enum
{
	_player_profile_crouch_toggles_bit = 4
};

/* what a press is worth at a moment */
enum
{
	/* nothing: a menu has the controller, or a film runs */
	_crouch_press_lost,
	/* the stick is all the way to its side: the original takes no crouch there,
	as the button is under it. A press can stand him up, and one that is still
	held as the stick comes back counts then */
	_crouch_press_running,
	_crouch_press_taken
};

struct crouch_toggle
{
	/* whose body, and the game's time when it was last asked */
	long unit_index, time;
	unsigned char held, crouching;
};

/* the button as it is now; whether he crouches. Another body (a new life), or
the game gone back to a checkpoint: standing */
int crouch_toggle_step(struct crouch_toggle *toggle, long unit_index, long time, int held, int press);
/* standing, and a button that is down is no press */
void crouch_toggle_forget(struct crouch_toggle *toggle);

#endif
