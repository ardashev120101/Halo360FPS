/*
PLAYER_PROFILE_LAST_DIFFICULTY.C

port (Halo 360 FPS, 2026-12-14): the difficulty a profile last played;
see player_profile_last_difficulty.h.
*/

#include "player_profile_last_difficulty.h"

unsigned short player_profile_flags_with_last_difficulty(
	unsigned short flags,
	short difficulty)
{
	flags &= (unsigned short)~_player_profile_last_difficulty_mask;
	if (difficulty >= 0 && difficulty < PLAYER_PROFILE_LAST_DIFFICULTY_LEVELS)
		flags |= (unsigned short)((difficulty + 1) << _player_profile_last_difficulty_shift);
	return flags;
}

short player_profile_flags_last_difficulty(
	unsigned short flags)
{
	short kept = (short)((flags & _player_profile_last_difficulty_mask) >> _player_profile_last_difficulty_shift);

	return kept >= 1 && kept <= PLAYER_PROFILE_LAST_DIFFICULTY_LEVELS ? (short)(kept - 1) : -1;
}

short player_profile_difficulty_shown(
	unsigned short flags,
	short highest_completed_difficulty,
	int unlock_all_levels)
{
	short kept;

	if (!unlock_all_levels)
		return highest_completed_difficulty;
	kept = player_profile_flags_last_difficulty(flags);
	return kept != -1 ? kept : PLAYER_PROFILE_LAST_DIFFICULTY_NORMAL;
}
