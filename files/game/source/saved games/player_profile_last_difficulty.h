/*
PLAYER_PROFILE_LAST_DIFFICULTY.H

port (Halo 360 FPS, 2026-12-14): the difficulty a profile last played,
kept in spare bits of the saved profile's flags word, and the difficulty the
profile list shows. With game.unlock_all_levels every level counts as finished
on Legendary, so the list's "highest finished" difficulty was always
Legendary.

Where it is kept: bits 1 to 3 of struct player_profile's flags (the difficulty
plus one; 0 is "none kept"). The Xbox game reads only bit 0 (a default
profile) and, for a default profile, bits 8 to 15 (its name); no build reads
bits 1 to 7, so the profile's size and layout are as before, older builds and
the Xbox's layout read it unchanged, and an older build that saves the profile
keeps the bits (it copies the whole word).

Depends on no game header, so that a test can build it alone.
*/

#ifndef __PLAYER_PROFILE_LAST_DIFFICULTY_H
#define __PLAYER_PROFILE_LAST_DIFFICULTY_H
#pragma once

enum
{
	_player_profile_last_difficulty_shift = 1,
	_player_profile_last_difficulty_mask = 7 << _player_profile_last_difficulty_shift,
	/* game.h's _game_difficulty_level_easy to _impossible */
	PLAYER_PROFILE_LAST_DIFFICULTY_LEVELS = 4,
	/* game.h's _game_difficulty_level_normal: what the Xbox shows for a
	profile with no level finished */
	PLAYER_PROFILE_LAST_DIFFICULTY_NORMAL = 1
};

/* the flags word with this difficulty kept (one out of range keeps none) */
unsigned short player_profile_flags_with_last_difficulty(
	unsigned short flags,
	short difficulty);

/* the difficulty kept in the flags word, or -1 (NONE) when none is */
short player_profile_flags_last_difficulty(
	unsigned short flags);

/* the profile list's difficulty: as the Xbox (the highest finished level's)
unless every level is unlocked; then the one last played, or Normal (the
Xbox's for a profile with nothing finished) when none is kept */
short player_profile_difficulty_shown(
	unsigned short flags,
	short highest_completed_difficulty,
	int unlock_all_levels);

#endif
