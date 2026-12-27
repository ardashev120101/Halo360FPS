/*
OPTIONS_MENU.H

Halo 360 FPS: the pause menu with its settings (options_pages.h), in the
game's own pause screens (2026-12-23).
*/
#ifndef HALO_OPTIONS_MENU_H
#define HALO_OPTIONS_MENU_H

struct widget_instance;
struct event_record;

/* virtual_keyboard.c: the caption that is ours, none of the map's */
#define VIRTUAL_KEYBOARD_BUTTON_LAYOUT_CAPTION 0x7000

/* a map's tags loaded with the Xbox's own menus (menu_tags.c), and going */
void options_menu_tags_loaded(void);
void options_menu_tags_unloaded(void);

/* the screens' event and game data functions (TRUE: one of ours, handled;
ui_widget_event_handler_functions.c, ui_widget_game_data_input_functions.c) */
boolean options_menu_event(struct widget_instance *widget, struct event_record *event,
	unsigned short function_index, boolean *widget_deleted, boolean *result);
boolean options_menu_game_data(struct widget_instance *widget, unsigned short function_index);

/* once a picture, before the menus' presses (ui_widget.c): a name that was
being typed is there, a screen size that nobody kept goes, and so do the pages'
pictures when none has been shown for a while */
void options_menu_frame(void);

/* a player whose profile has CROUCH: TOGGLE (else FALSE, and nothing is
changed): his crouch button as it is, to whether he crouches. press: what a
press is worth now (crouch_toggle.h). In a seat the button is what it always
was (player_control.c) */
boolean options_menu_crouch(short local_player_index, long unit_index, boolean seated, short press, byte *button);
/* whether it did so the last time: he stays crouched behind his open menu */
boolean options_menu_crouch_toggles(short local_player_index);

/* START is about to close a player's menu (ui_widget.c): on a page of
settings it is A too. TRUE: the menu asks something first, and stays open */
boolean options_menu_start(struct widget_instance const *widget);

/* a page and its row in words, if the screen is one of ours ("controller=1
BUTTON SETTINGS:"): for the test that walks the menus (ui_widget.c) */
void options_menu_where(struct widget_instance const *widget, char *place, long size);

#endif
