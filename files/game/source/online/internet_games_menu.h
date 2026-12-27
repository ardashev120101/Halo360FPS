/*
INTERNET_GAMES_MENU.H

Halo 360 FPS: INTERNET GAMES on the Xbox menus' MULTIPLAYER screen
(internet_games_menu.c).
*/
#ifndef HALO_INTERNET_GAMES_MENU_H
#define HALO_INTERNET_GAMES_MENU_H

struct widget_instance;
struct event_record;

/* the menus' tags are there (after FIGHT BOTS's, local_game_menu.h),
and go again (before them) */
void internet_games_menu_loaded(void);
void internet_games_menu_unloaded(void);

/* one of its widgets' event functions: TRUE if it was, with what it gave */
boolean internet_games_menu_event(struct widget_instance *widget, struct event_record *event,
	unsigned short function_index, boolean *widget_deleted, boolean *result);
/* its page's data function, each frame */
boolean internet_games_menu_game_data(struct widget_instance *widget, unsigned short function_index);

/* the MULTIPLAYER list's: whether this is INTERNET GAMES's item, and its
description's picture and words when it has the focus */
boolean internet_games_menu_item(struct widget_instance const *item);
void internet_games_menu_describe(struct widget_instance *description);

/* the games the page shows in its nine rows, in the place of those found on
the home network (ui_widget_game_data_input_functions.c's list, which it
fills through); NULL: it is not filling now */
void *internet_games_menu_rows(void);

#endif
