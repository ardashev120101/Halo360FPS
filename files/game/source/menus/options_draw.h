/*
OPTIONS_DRAW.H

Halo 360 FPS: the pause menu's pages (options_pages.h) on the screen
(2026-12-23).
*/
#ifndef HALO_OPTIONS_DRAW_H
#define HALO_OPTIONS_DRAW_H

struct options_state;

enum
{
	MAXIMUM_OPTIONS_OBJECTIVES = 8
};

/* the view the pages are in: the whole screen, a half of it (640 by 240), a
quarter (320 by 240) */
enum { _options_view_whole, _options_view_half, _options_view_quarter };

/* what the pages show that is not a setting */
struct options_scene
{
	real alpha;
	short view;
	/* whose menu it is, in a split screen (0 on: PLAYER 1) */
	short player;
	/* the player's name */
	wchar_t const *profile_name;
	/* the campaign's objectives, the last the one to do now */
	wchar_t const *objectives[MAXIMUM_OPTIONS_OBJECTIVES];
	short objective_count;
	/* the two lines under them ("" for none) */
	wchar_t const *level_line, *checkpoint_line;
};

void options_draw(struct options_state const *state, struct options_scene const *scene);
/* a map's screen has our pages: the pictures of the first one are ready from
now on (one of _options_host_...) */
void options_draw_begin(short host);

/* VIDEO SETUP's television alone, in the panel beside the main menu's list of
a profile's settings (video_setup_menu.c) */
void options_draw_television(real alpha, boolean counter);
/* the headline of INTERNET GAMES, over a page of the game's (internet_games_menu.c) */
void options_draw_internet_title(real alpha);
/* the headline of SELECT BOTS (bots_page.c) */
void options_draw_bots_title(real alpha);
/* FIGHT BOTS's picture beside the rows of MULTIPLAYER (local_game_menu.c) */
void options_draw_fight_bots(real alpha);
/* both are ready from now on, as long as the menus' map is there */
void options_draw_bots_begin(void);
/* how many of the text's letters, from its first, stand in so many units (of 640 across) in the menus' large letters */
short options_draw_letters_in(char const *text, real width);

#endif
