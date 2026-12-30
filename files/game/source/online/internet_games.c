/*
INTERNET_GAMES.C

Halo 360 FPS: OpenCE's games on the internet, on or off (internet_games.h).
*/

#include "cseries.h"

#include "internet_games.h"
#include "menus/options_store.h"

void platform_log(char const *format, ...);

/* (xbox360/network/xenon_internet.c) */
void xenon_internet_set(int on);
int xenon_internet_is_on(void);

/* ---------- private code */

/* (on a PC the setting is network.online, which the tunnel's start looks at:
a change counts from the next start of the game) */
static void network_set(boolean on)
{
	xenon_internet_set(on);
}

/* ---------- public code */

void internet_games_begin(void)
{
	/* (a run whose settings turn it on, a test's, stays on) */
	if (options_internet())
		network_set(TRUE);
}

boolean internet_games_on(void)
{
	return xenon_internet_is_on() != 0;
}

void internet_games_switch(boolean on)
{
	platform_log("internet games: %s", on ? "on" : "off");
	network_set(on);
	options_internet_keep(on);
}
