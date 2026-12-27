/*
OBJECTIVES_DONE.H

Halo 360 FPS: the objectives a level has given so far, for the pause menu's
list (2026-12-23): the saved game knows only the one to do now. Kept
in six bytes that hud_messaging.c's saved state has spare, so a checkpoint, a
revert and a saved game take them along, the state is as large as before, and
an older save, which has zeroes there, has none.

Eight at most, six bits each: the text's number in the level's hud messages
and one (0: none). The original's levels have seven at most, numbered 0 to 27.
Knows nothing of the game.
*/
#ifndef HALO_OBJECTIVES_DONE_H
#define HALO_OBJECTIVES_DONE_H

enum
{
	OBJECTIVES_DONE_BYTES = 6,
	MAXIMUM_OBJECTIVES_NOTED = 8,
	OBJECTIVE_NUMBER_MOST = 62
};

/* an objective given: the last from now on. One given before is moved there
(a level reminds the player of it); of more than eight the first goes */
void objective_note(unsigned char *bytes, short number);
/* their numbers in the order they were given; how many */
short objectives_noted(unsigned char const *bytes, short *numbers);

#endif
