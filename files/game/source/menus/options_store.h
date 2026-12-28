/*
OPTIONS_STORE.H

Halo 360 FPS: the settings that are the console's and not one player's: the
volumes, the performance numbers and the smoothing of the picture's edges, as they are now and as they are kept on
the drive (options_file.h, z:\options.sav); and the screen's size, which is
kept until the game is left and in no file.
*/
#ifndef HALO_OPTIONS_STORE_H
#define HALO_OPTIONS_STORE_H

struct options_values;
struct options_file;

/* what is kept, given to the game: once, before the first sound */
void options_store_begin(void);
/* what is set now, and what is kept (of the console's settings; the player's
are not in it) */
void options_store_read(struct options_values *values);
struct options_values const *options_store_kept(void);
/* set, but not kept yet: those that a press has changed, by what they were and
are (in a split screen each player's page has its own idea of the others:
options_console_kept) */
void options_store_try(struct options_values const *were, struct options_values const *are);
/* set and kept, likewise */
void options_store_keep(struct options_values const *were, struct options_values const *are);

/* the layouts of one's own, to look at and to change; what was changed is
kept by options_store_layouts_keep */
struct options_file *options_store_layouts(void);
void options_store_layouts_keep(void);

/* the performance numbers: whether they are shown, and if so in films and on
the menus' pages too, not only while one plays (the console's drawing layer is
told both with each picture) */
boolean options_counter_shown(void);
boolean options_counter_everywhere(void);
/* the edges of the 3D picture smoothed (halo_screen_anti_alias; VIDEO SETUP) */
boolean options_edges_smoothed(void);

/* internet games, as kept (internet_games.h) */
boolean options_internet(void);
void options_internet_keep(boolean on);

#endif
