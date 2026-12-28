/*
OPTIONS_PAGES.H

Halo 360 FPS: the pages of the pause menu and the settings behind it
(2026-12-23): which page is shown,
its rows and their values, what a press does to them, and what is kept or put
back. It knows nothing of the game: options_menu.c hosts the pages in the
game's pause screens and carries out what options_press answers, and
options_draw.c draws them. (A test builds it alone.)
*/
#ifndef HALO_OPTIONS_PAGES_H
#define HALO_OPTIONS_PAGES_H

#include "options_file.h"

/* ---------- constants */

enum
{
	_options_page_pause,
	_options_page_options,
	_options_page_controller,
	_options_page_advanced,
	_options_page_sound,
	_options_page_video,
	/* a button layout of one's own, from the main menu's CONTROLLER SETUP */
	_options_page_layout,
	/* the warning before a revert */
	_options_page_revert,
	/* who made it, from the main menu's CREDITS */
	_options_page_credits,
	NUMBER_OF_OPTIONS_PAGES
};

/* the screen of the game's the pages are in */
enum
{
	_options_host_campaign,
	_options_host_cooperative,
	_options_host_multiplayer,
	/* the main menu's pages of a profile: each is alone there */
	_options_host_profile_controller,
	_options_host_profile_advanced,
	_options_host_profile_video,
	/* and its CREDITS */
	_options_host_credits,
	NUMBER_OF_OPTIONS_HOSTS
};

enum
{
	_options_press_a,
	_options_press_b,
	_options_press_x,
	_options_press_y,
	_options_press_up,
	_options_press_down,
	_options_press_left,
	_options_press_right,
	NUMBER_OF_OPTIONS_PRESSES
};

/* what a press asks of the host */
enum
{
	_options_do_nothing,
	/* another row */
	_options_do_move,
	/* a value is another: heard and seen at once, but not kept yet */
	_options_do_change,
	/* a page deeper, a page back */
	_options_do_open,
	_options_do_back,
	/* a page back, and its values kept */
	_options_do_keep,
	/* the pause menu's own rows */
	_options_do_resume,
	_options_do_revert,
	_options_do_restart,
	_options_do_quit,
	/* the layout's name is asked for (options_named says how that went) */
	_options_do_name,
	/* the layouts are others than before: to be kept */
	_options_do_layouts,
	NUMBER_OF_OPTIONS_DEEDS
};

/* the rows of the pages, in their order */
enum { _options_row_sticks, _options_row_buttons };
enum { _options_row_invert, _options_row_sensitivity, _options_row_vibration, _options_row_flight, _options_row_autocenter, _options_row_crouch };
enum { _options_row_master, _options_row_music, _options_row_effects };
enum
{
	_options_row_counter,
	/* (there while the counter is shown: the rows after it stand one higher without it, options_row_at) */
	_options_row_counter_everywhere,
	_options_row_smoothing
};
/* (the layout's: two columns of five actions, and under them) */
enum { OPTIONS_LAYOUT_COLUMN = 5, _options_row_rename = 10, _options_row_save, OPTIONS_LAYOUT_ROWS };

enum
{
	OPTIONS_VOLUME_MOST = 10,
	OPTIONS_SENSITIVITY_LEAST = 1,
	OPTIONS_SENSITIVITY_MOST = 10,
	OPTIONS_SENSITIVITY_DEFAULT = 3,
	OPTIONS_STICKS = 4,
	/* the original's layouts, the port's, and those of one's own */
	MAXIMUM_OPTIONS_LAYOUTS = 16
};

/* ---------- structures */

/* (bytes, all of them: options_pages.c goes through them) */
struct options_values
{
	/* the player's: his profile's controller settings */
	unsigned char sticks, buttons, sensitivity, invert, vibration, flight, autocenter, crouch_toggles;
	/* the console's, one for all players: from here to the end. The counter
	shown: while one plays, and with counter_everywhere in films and on the
	menus' pages too */
	unsigned char master, music, effects, counter_shown, counter_everywhere;
	/* the edges of the 3D picture smoothed (2026-12-27): not unless a player asks for it, it costs the graphics chip time */
	unsigned char edges_smoothed;
};

struct options_state
{
	unsigned char host, page, row;
	/* the rows to come back to */
	unsigned char pause_row, options_row;
	/* the button layouts there are to choose from, by their numbers
	(button_layouts.h), in the menu's order */
	unsigned char layout_count, layouts[MAXIMUM_OPTIONS_LAYOUTS];
	struct options_values values, before;
	/* 1 for each value that was changed on the page that is open. The others
	may be old meanwhile: another player's menu has the console's, too */
	struct options_values changed;
	/* the layout being made or changed (its number 0: a new one) */
	struct own_button_layout layout;
	/* the next button pressed is the chosen action's; X was pressed once */
	unsigned char waiting, asked;
};

/* ---------- prototypes */

/* the page a screen of the game's begins with */
short options_first_page(short host);
/* the pages opened in a screen of the game's, with what is set now */
void options_open(struct options_state *state, short host, struct options_values const *values,
	unsigned char const *layouts, short layout_count);
/* the console's values as they are now, for a page that has just been opened:
in a split screen another player may have changed them meanwhile */
void options_console_now(struct options_state *state, struct options_values const *now);
/* and before anything is kept or put back: state->before made so that of the
console's values only those changed on this page differ from it, and B takes
them back to what is kept now, by whichever player */
void options_console_kept(struct options_state *state, struct options_values const *kept);
/* a press: one of _options_do_... */
short options_press(struct options_state *state, short press);
/* while state->waiting: a button of the controller (button_layouts.h's) */
short options_press_button(struct options_state *state, short button);
/* the name typed, in state->layout.name; kept or not */
void options_named(struct options_state *state, int kept);
/* START, which goes back to the game from every page: whether the page's
values are to be kept (on a page of settings it is A too, as the original's
setup pages have it) */
int options_start(struct options_state const *state);

/* the page that is a press away (its pictures are made ready meanwhile), or the one that is shown */
short options_page_ahead(struct options_state const *state);
/* a page's name, for logs and tests */
char const *options_page_name(struct options_state const *state);
short options_row_count(struct options_state const *state);
/* whether a row belongs to the one over it: there only while that is on, and
standing in from it */
int options_row_is_under(struct options_state const *state, short row);
/* which row of VIDEO SETUP stands at that place of the page: the counter's second one is there only while the counter is shown */
short options_row_at(struct options_state const *state, short place);
/* a row's name; of the settings also its value ("" for a layout, whose name
button_layouts.c has) */
char const *options_row_name(struct options_state const *state, short row);
/* the same where there is little room, a quarter of the screen */
char const *options_row_short_name(struct options_state const *state, short row);
char const *options_row_value(struct options_state const *state, short row);
/* whether left and right have another value for it */
int options_row_has_others(struct options_state const *state, short row);
/* the action of a row of the layout's page (button_layouts.h's) */
short options_layout_action(short row);
/* what the chosen row, as it is set, is for; "\n" where a line must end */
char const *options_help(struct options_state const *state);
/* how long ago the last checkpoint was, in words; seconds below 0: there is none */
void options_checkpoint_words(long seconds, char *words, long size);
/* whether the page's values are its defaults: Y does nothing */
int options_page_is_default(struct options_state const *state);

#endif
