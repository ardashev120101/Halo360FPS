/*
VIDEO_SETUP_MENU.H

Halo 360 FPS: VIDEO SETUP in the main menu, a row of the Xbox menus' EDIT
PROFILE SETTINGS (video_setup_menu.c).
*/
#ifndef HALO_VIDEO_SETUP_MENU_H
#define HALO_VIDEO_SETUP_MENU_H

struct widget_instance;

/* the screen its page is in (options_menu.c has it among the others) */
#define VIDEO_SETUP_SCREEN "pc\\video_setup\\video_setup_screen"

/* ui.map's tags loaded with the Xbox's own menus (menu_tags.c, before
options_menu_tags_loaded), and going */
void video_setup_menu_loaded(void);
void video_setup_menu_unloaded(void);

/* the widgets' game data functions (TRUE: one of ours, done; options_menu.c) */
boolean video_setup_menu_game_data(struct widget_instance *widget, unsigned short function_index);

#endif
