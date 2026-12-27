/* local_game_menu.h: the Xbox menus' FIGHT BOTS, a game against bots
on one console (Halo 360 FPS; game/source/bots/local_game_menu.c) */
#ifndef HALO_LOCAL_GAME_MENU_H
#define HALO_LOCAL_GAME_MENU_H

struct widget_instance;
struct event_record;

/* ui.map's tags loaded with the Xbox's own menus (menu_tags.c), and going */
void local_game_menu_loaded(void);
void local_game_menu_unloaded(void);

/* the widgets' event and game data functions (TRUE: one of ours, handled;
ui_widget_event_handler_functions.c, ui_widget_game_data_input_functions.c) */
boolean local_game_menu_event(struct widget_instance *widget, struct event_record *event,
	unsigned short function_index, boolean *widget_deleted, boolean *result);
boolean local_game_menu_game_data(struct widget_instance *widget, unsigned short function_index);

/* the game the menu started: TRUE with the bots it asked for, on the
player's team and on the other (enemy alone in a game without teams); FALSE
when no game was started from it since the main menu last loaded
(main.c's create_local_players) */
boolean local_game_menu_bots(long *friendly, long *enemy);
/* the skill of that game's bots (bots_combat.h's _bots_skill_recruit up);
NONE when no game was started from the menu (bots.c: the setting's then) */
short local_game_menu_bot_skill(void);
/* in that game, whether the player of this machine is a friendly bot (1) or
an enemy one (0); NONE for any other player or game (game_engine.c's
game_engine_player_added gives the team) */
long local_game_menu_bot_friendly(long machine_index);

#endif
