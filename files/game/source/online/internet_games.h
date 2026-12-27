/*
INTERNET_GAMES.H

Halo 360 FPS: whether this console looks for OpenCE's games on the internet
(2026-12-24: "ability to toggle / disable internet games, which is OFF
by default, but enabled for LAN"). Off until a player turns it on, on the page
that lists them (internet_games_menu.c); then kept with the console's other
settings (options_store.h). Off, nothing goes to an address outside the home
network, whoever in the program asks: the socket layer holds that
(xbox360/network/xenon_internet.c). A system link needs none of it.
*/
#ifndef HALO_INTERNET_GAMES_H
#define HALO_INTERNET_GAMES_H

/* what is kept, given to the network: once, when the settings are read */
void internet_games_begin(void);
boolean internet_games_on(void);
/* from now on, and kept */
void internet_games_switch(boolean on);

#endif
