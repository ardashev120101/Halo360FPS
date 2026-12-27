/*
INSTALLED_MAPS.C

port (Halo 360 FPS, 2026-12-23): what the player sees when a level cannot be read from the console's hard drive, twice (source/game/game.c), and there is no other copy
of it, or that one cannot be read, either (source/cache/cache_files_windows.c): the main menu, with the reason. As mcc_main.c has it for a level of the Master Chief
Collection. Without this the game stood still with whatever was on the screen. And what he sees when his saves cannot be written there any more.
*/

#include "cseries/cseries.h"
#include "cseries/errors.h"
#include "cache/cache_files.h"
#include "interface/ui_widget.h"
#include "main/main.h"
#include "networking/network_game_globals.h"
#include "tag_files/tag_files.h"
#include "installed_maps.h"

static void menu_says_so(char const *map_name)
{
	error(_error_silent, "the level '%s' could not be read: back to the main menu", map_name);
	display_error_text_when_main_menu_loaded(L"This level could not be read. The drive it is on reported an error.");
	errors_clear();
}

boolean installed_home_trouble(char const *words)
{
	/* (the text is kept by its address: the one on the screen stays as it is, and the one after it has the other place) */
	static wchar_t texts[2][128];
	static short place;
	static boolean waits;
	short index;

	if (!waits)
		place = 1 - place;
	for (index = 0; index < NUMBEROF(texts[0]) - 1 && words[index]; index++)
		texts[place][index] = (wchar_t)(unsigned char)words[index];
	texts[place][index] = 0;
	waits = !display_error_text_until_shown(texts[place]);
	if (!waits)
		error(_error_silent, "the player is told: %s", words);
	return !waits;
}

boolean installed_map_load_failed(char const *map_name)
{
	if (!cache_files_installed_map_failed())
		return FALSE;
	/* (the menu's own map: there is nothing left to say it with. The game's frames go on, and the console's menu opens over them) */
	if (_stricmp(tag_name_strip_path(map_name), "ui") == 0)
		display_error_damaged_media();
	menu_says_so(map_name);
	main_goto_main_menu();
	main_menu_load();
	return TRUE;
}

boolean installed_map_part_failed(void)
{
	if (!cache_files_installed_map_failed())
		return FALSE;
	menu_says_so(main_get_map_name());
	main_goto_main_menu();
	return TRUE;
}

boolean installed_map_network_load_failed(char const *map_name)
{
	if (!cache_files_installed_map_failed())
		return FALSE;
	menu_says_so(map_name);
	/* (as mcc_main_network_load_failed: this may run inside the connection's own code, which is let go of with the next frame) */
	network_game_abort();
	main_goto_main_menu();
	return TRUE;
}
