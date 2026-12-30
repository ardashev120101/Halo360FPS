/*
HALO_VERSION.C

Halo 360 FPS: the build's version, so that a picture, crash report or profile
can be traced to the source it was built from.

The strings come from build/halo_version_generated.h, which is written before a build
(the file VERSION
there, a build number counted from both repositories' commits, and a + when
either had uncommitted changes). A build made without that script has no
header and says "0.0.0-unstamped".

Where it shows: the main menu's build number box (the port's main menu,
port/assets/menus/ce/main_menu.xml, main_menu/build_number, filled by
set_textbox_to_build_number in ui_widget_game_data_input_functions.c) and
the console's log at start-up.
*/

#include "halo_version.h"

/* (found beside this file's folder, whatever the compiler's include paths) */
#if defined(__has_include)
#if __has_include("halo_version_generated.h")
#include "halo_version_generated.h"
#endif
#endif

#ifndef HALO_VERSION_SHORT
#define HALO_VERSION_SHORT "0.0.0-unstamped"
#endif
#ifndef HALO_VERSION_LONG
#define HALO_VERSION_LONG "0.0.0-unstamped"
#endif

char const *halo_version_short(
	void)
{
	return HALO_VERSION_SHORT;
}

char const *halo_version_long(
	void)
{
	return HALO_VERSION_LONG;
}
