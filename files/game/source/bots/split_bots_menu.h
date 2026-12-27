/* split_bots_menu.h: bots in the matches of the Xbox menus' SPLIT SCREEN
(Halo 360 FPS; game/source/bots/split_bots_menu.c) */
#ifndef HALO_SPLIT_BOTS_MENU_H
#define HALO_SPLIT_BOTS_MENU_H

struct widget_instance;
struct event_record;

/* ui.map's tags are there, and go (after and before FIGHT BOTS's,
local_game_menu.c, which also hands on the functions) */
void split_bots_menu_loaded(void);
void split_bots_menu_unloaded(void);
boolean split_bots_menu_event(struct widget_instance *widget, struct event_record *event,
	unsigned short function_index, boolean *widget_deleted, boolean *result);

/* the bots that the lobby of this machine's own split screen game is to have
now, with so many people in it: in a gametype with teams the red team's and the
blue team's, else all of them as the blue team's; FALSE when nobody was asked
(network_server_manager.c, network_game_server_port_bots: then the settings
say it) */
boolean split_bots_menu_wanted(char const *map_name, long people, long *red, long *blue);
/* how good they are; NONE when nobody was asked (bots.c) */
short split_bots_menu_skill(void);

#endif
