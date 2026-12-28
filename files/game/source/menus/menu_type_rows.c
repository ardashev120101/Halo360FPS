/*
MENU_TYPE_ROWS.C

Halo 360 FPS: words and texts for the rows of the Xbox's EDIT GAMETYPES in SWAT,
Infection and Gun Game.

These gametypes came with the PC version's code (game_modes.c), and the Xbox's
pages do not know them. Some of their rows are not for a player to set: SWAT has
no shields, Gun Game hands out the weapons. And WEAPON SET can stand at number
10, for which the pages have no word. The table below has both.
*/

#include "cseries.h"
#include "game/game_engine.h"
#include "interface/player_ui.h"
#include "tag_files/tag_files.h"
#include "gameplay/game_modes.h"
#include "menu_made_tags.h"
#include "menu_type_rows.h"

#include <string.h>

/* ---------- constants */

/* in the place of an entry's number: the gametype decides the row */
#define FIXED NONE

/* a text box's number for the table's first text (ui_widget.c has some of its
own from 0x7000) */
#define FIRST_TEXT 0x7100

#define WEAPON_SET "item_options_weapon_set_spinner"
#define STARTING_EQUIPMENT "item_options_starting_equipment_spinner"

/* ---------- globals */

static struct
{
	byte mode;
	/* the spinner's tag, without its folders */
	char const *spinner;
	short entry;
	wchar_t const *word;
	/* two lines at most, each no wider than the box (482 units) */
	wchar_t const *text;
} const type_rows[] =
{
	{ _game_mode_none, WEAPON_SET, WEAPON_SET_NO_GRENADES, L"NO GRENADES",
		L"No grenades lie on the map." },

	{ _game_mode_swat, "shields_spinner", FIXED, L"NO",
		L"SWAT is always played without shields." },
	{ _game_mode_swat, WEAPON_SET, WEAPON_SET_NO_GRENADES, L"SWAT",
		L"Everyone starts with a pistol and an assault rifle.\r\nNo weapons and no grenades lie on the map." },
	/* (only while the weapon set is SWAT's: type_row_find) */
	{ _game_mode_swat, STARTING_EQUIPMENT, FIXED, L"SWAT",
		L"SWAT's own weapons: a pistol and an assault rifle.\r\nChoose another weapon set to change this." },

	{ _game_mode_infection, "number_of_lives_spinner", FIXED, L"INFINITE",
		L"In Infection everyone comes back. A human who dies\r\ncomes back as a zombie." },
	{ _game_mode_infection, "respawn_time_growth_spinner", FIXED, L"NONE",
		L"In Infection the respawn time stays the same." },
	{ _game_mode_infection, "odd_man_out_spinner", FIXED, L"NO",
		L"Infection has no Odd Man Out." },
	{ _game_mode_infection, "invisible_players_spinner", FIXED, L"NO",
		L"In Infection nobody starts out invisible." },
	{ _game_mode_infection, "suicide_penalty_spinner", FIXED, L"NONE",
		L"In Infection a suicide costs no extra time, but a\r\nhuman comes back as a zombie." },
	{ _game_mode_infection, "item_options_infinite_grenades_spinner", FIXED, L"NO",
		L"In Infection everyone's grenades run out." },
	{ _game_mode_infection, "indicator_options_radar display_spinner", FIXED, L"NONE",
		L"Infection has no objective to show." },
	{ _game_mode_infection, "death_bonus_spinner", FIXED, L"NO",
		L"Infection has no death bonus." },
	/* (the Xbox's names for the next two are the wrong way round) */
	{ _game_mode_infection, "kill_penalty_spinner", FIXED, L"NO",
		L"In Infection you may kill anyone on the other side." },
	{ _game_mode_infection, "kill_in_order_spinner", FIXED, L"NO",
		L"Infection has no kill penalty." },
	/* (the row has room for three digits) */
	{ _game_mode_infection, "kills_to_win_spinner", FIXED, L"-",
		L"The zombies win when no human is left, the humans\r\nwhen the time runs out." },
	{ _game_mode_infection, "team_play_spinner", FIXED, L"YES",
		L"Infection is always humans against zombies." },

	{ _game_mode_gun_game, WEAPON_SET, FIXED, L"GUN GAME",
		L"Gun Game hands out the weapons. Every kill\r\ngives you the next one of the list." },
	{ _game_mode_gun_game, STARTING_EQUIPMENT, FIXED, L"GUN GAME",
		L"Gun Game hands out the weapons. Everyone\r\nstarts with the first one of the list." },
	{ _game_mode_gun_game, "indicator_options_friends_on_screen_spinner", FIXED, L"NO",
		L"In Gun Game everyone is your enemy." },
	{ _game_mode_gun_game, "kills_to_win_spinner", FIXED, L"8",
		L"One kill with each of the eight weapons wins\r\nthe game." },
	{ _game_mode_gun_game, "team_play_spinner", FIXED, L"NO",
		L"Gun Game is always a free-for-all." },
};

/* ---------- private code */

/* the mode of the gametype that is being edited */
static short edited_mode(
	struct game_variant const *variant)
{
	return game_modes_variant_mode(variant, player_ui_get_edit_playlist_options());
}

static boolean spinner_is(
	struct widget_instance const *spinner,
	char const *name)
{
	char const *tag_name = tag_get_name(spinner->definition_tag_index);
	char const *last = strrchr(tag_name, '\\');

	/* (the PC version's pages, "pc\\...", have rows of the same names) */
	return last && !strcmp(last + 1, name) && !strncmp(tag_name, "ui\\", 3);
}

/* whether WEAPON SET, the row over STARTING EQUIPMENT, says SWAT */
static boolean weapon_set_is_own(
	struct widget_instance const *starting_equipment)
{
	struct widget_instance const *item = starting_equipment->parent ? starting_equipment->parent->previous : NULL;
	struct widget_instance const *spinner = item ? item->child : NULL;

	while (spinner && !spinner_is(spinner, WEAPON_SET))
		spinner = spinner->next;
	return spinner && spinner->parameters.list.selected_index == WEAPON_SET_NO_GRENADES;
}

/* the table's line for the row as it stands, NONE: the Xbox's words are right */
static short type_row_find(
	struct widget_instance const *spinner)
{
	struct game_variant const *variant = player_ui_get_edit_playlist_profile();
	short mode, index;

	if (!variant)
		return NONE;
	mode = edited_mode(variant);
	/* (with another weapon set SWAT's starting equipment is for the player) */
	if (mode == _game_mode_swat && spinner_is(spinner, STARTING_EQUIPMENT) && !weapon_set_is_own(spinner))
		return NONE;
	for (index = 0; index < NUMBEROF(type_rows); index++)
	{
		if (type_rows[index].mode == mode && spinner_is(spinner, type_rows[index].spinner) &&
			(type_rows[index].entry == FIXED ||
				type_rows[index].entry == spinner->parameters.list.selected_index))
		{
			return index;
		}
	}
	return NONE;
}

/* ---------- public code */

boolean menu_type_row_fixed(
	struct widget_instance const *spinner)
{
	short index = type_row_find(spinner);

	return index != NONE && type_rows[index].entry == FIXED;
}

short menu_type_row_extra_count(
	struct widget_instance const *spinner)
{
	struct game_variant const *variant = player_ui_get_edit_playlist_profile();

	/* (SWAT keeps the entry, to go back to its own weapons) */
	return variant && spinner_is(spinner, WEAPON_SET) &&
		(variant->universal_variant.weapon_set == WEAPON_SET_NO_GRENADES || edited_mode(variant) == _game_mode_swat) ? 1 : 0;
}

wchar_t const *menu_type_row_word(
	struct widget_instance const *spinner)
{
	short index = type_row_find(spinner);

	return index != NONE ? type_rows[index].word : NULL;
}

short menu_type_row_text_index(
	struct widget_instance const *spinner)
{
	short index = type_row_find(spinner);

	return index != NONE ? (short)(FIRST_TEXT + index) : NONE;
}

wchar_t const *menu_type_row_text(
	short text_index)
{
	return VALID_INDEX(text_index - FIRST_TEXT, NUMBEROF(type_rows)) ? type_rows[text_index - FIRST_TEXT].text : NULL;
}
