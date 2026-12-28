/*
OPTIONS_MENU.C

Halo 360 FPS: the pause menu with its settings, in the game's own screens
(options_menu.h).

A pause screen of the map's keeps everything it does as a screen: what opens
and closes it, the clock it stops, the dimming behind it, its half or quarter
of a split screen, its place to come back to from a warning. Only what is in
it is ours. When a map's tags load, its definition is changed in memory: its
buttons all run one function, and of its children the first alone is left,
emptied, as the place our pages are drawn in (a widget's game data function
runs before its own background is drawn, so the screen's own would lie over
them). The next map brings its own definitions, so there is nothing to undo.
*/

#include "cseries.h"
#include "game/game.h"
#include "game/players.h"
#include "interface/event_manager.h"
#include "interface/hud_messaging.h"
#include "interface/player_ui.h"
#include "interface/ui_widget.h"
#include "interface/ui_widget_event_handler_functions.h"
#include "interface/virtual_keyboard.h"
#include "main/main.h"
#include "saved games/game_state.h"
#include "saved games/player_profile.h"
#include "saved games/saved_game_files.h"
#include "tag_files/tag_groups.h"
#include "options_menu.h"
#include "button_layouts.h"
#include "gameplay/crouch_toggle.h"
#include "options_art.h"
#include "options_click.h"
#include "options_draw.h"
#include "options_pages.h"
#include "options_store.h"
#include "drawing/screen_notes.h"
#include "video_setup_menu.h"

#include <stdio.h>
#include <string.h>

void platform_log(char const *format, ...);
/* ui_widget.c's (port): back to the screen before */
void ui_widget_port_go_back(struct widget_instance *widget);

/* ---------- constants */

#define UI_WIDGET_DEFINITION_TAG 'DeLa'
#define PROFILE_EDIT "ui\\shell\\main_menu\\settings_select\\player_setup\\player_profile_edit\\"
#define CREDITS_SCREEN "ui\\shell\\main_menu\\xdemo\\xbox_demo_wait_screen"

/* our functions' numbers: no tag of the game's uses them (FIGHT BOTS's
begin at 0x7E00) */
enum
{
	OPTIONS_FUNCTION_OPEN = 0x7E40,
	OPTIONS_FUNCTION_PRESS,
	OPTIONS_FUNCTION_CLOSED,
	OPTIONS_GAME_DATA_DRAW
};

/* (event_manager.c's types and ui_widget.c's events) */
enum { _event_type_left_stick = 1, _event_type_button = 3 };
enum
{
	_event_start = 12,
	_event_stick_up = 16, _event_stick_down, _event_stick_left, _event_stick_right,
	_event_created = 24, _event_deleted
};
enum { _handler_run_function_bit = 7 };
enum { _audio_cursor = 1, _audio_forward, _audio_back };
/* (ui_widget_event_handler_functions.c's table) */
enum { _function_restart_at_save = 11, _function_quit_netgame = 72 };

/* ---------- structures (the tags', as ui_widget.c has them) */

struct ui_widget_event_handler_reference
{
	long flags;
	short event_type;
	short function;
	struct tag_reference widget_tag;
	struct tag_reference sound_effect;
	char script[32];
};

struct ui_widget_child_reference
{
	struct tag_reference widget_tag;
	char name[32];
	long flags;
	short custom_controller_index;
	short vertical_offset;
	short horizontal_offset;
	byte unknown03A[0x50 - 0x3A];
};

struct ui_widget_game_data_input_reference
{
	short function;
	byte unknown002[0x24 - 0x02];
};

struct ui_widget_definition
{
	short type;
	short controller_index;
	char name[32];
	rectangle2d bounds;
	long flags;
	long milliseconds_to_auto_close;
	long auto_close_fade_time;
	struct tag_reference background_bitmap;
	struct tag_block game_data_inputs;
	struct tag_block event_handlers;
	byte unknown060[0x3E0 - 0x60];
	struct tag_block child_widgets;
};

typedef char verify_options_event_handler_size[sizeof(struct ui_widget_event_handler_reference) == 0x48 ? 1 : -1];
typedef char verify_options_child_size[sizeof(struct ui_widget_child_reference) == 0x50 ? 1 : -1];
typedef char verify_options_game_data_size[sizeof(struct ui_widget_game_data_input_reference) == 0x24 ? 1 : -1];
typedef char verify_options_definition_size[sizeof(struct ui_widget_definition) == 0x3EC ? 1 : -1];

/* (what is read of a widget) */
struct widget_instance
{
	long definition_tag_index;
	char const *name;
	short local_player_index;
	short horizontal_offset;
	short vertical_offset;
	short type;
	boolean flags[8];
	long creation_time;
	unsigned long milliseconds_to_auto_close;
	unsigned long auto_close_fade_time;
	real alpha_modifier;
	struct widget_instance *previous;
	struct widget_instance *next;
	struct widget_instance *parent;
	struct widget_instance *child;
};

typedef char verify_options_widget_offset[offsetof(struct widget_instance, parent) == 0x30 ? 1 : -1];

/* ---------- globals */

/* the screens our pages are in */
static struct { char const *tag; short host, view; } const screens[] =
{
	{ "ui\\shell\\solo_game\\pause_game\\pause_game", _options_host_campaign, _options_view_whole },
	{ "ui\\shell\\solo_game\\pause_game\\pause_game_split_screen", _options_host_cooperative, _options_view_half },
	{ "ui\\shell\\multiplayer_game\\pause_game\\1p_pause_game", _options_host_multiplayer, _options_view_whole },
	{ "ui\\shell\\multiplayer_game\\pause_game\\2p_pause_game", _options_host_multiplayer, _options_view_half },
	{ "ui\\shell\\multiplayer_game\\pause_game\\4p_pause_game", _options_host_multiplayer, _options_view_quarter },
	/* the main menu's pages of a profile being edited; the last is ours
	(video_setup_menu.c) */
	{ PROFILE_EDIT "controller_edit\\controller_options_screen", _options_host_profile_controller, _options_view_whole },
	{ PROFILE_EDIT "advanced_controls\\advanced_controls_screen", _options_host_profile_advanced, _options_view_whole },
	{ VIDEO_SETUP_SCREEN, _options_host_profile_video, _options_view_whole },
	/* the main menu's CREDITS: the screen its GAME DEMOS opened (credits_row_take) */
	{ CREDITS_SCREEN, _options_host_credits, _options_view_whole }
};

/* the buttons that do something, by their events */
static struct { short event, press; } const presses[] =
{
	/* (START is A on the main menu's pages, as the original has it; in a
	pause the game closes the menu with it: options_menu_start) */
	{ _event_start, _options_press_a },
	/* (only for a layout's page, which asks for a button) */
	{ 4, NONE }, { 5, NONE }, { 6, NONE }, { 7, NONE }, { 14, NONE }, { 15, NONE },
	{ 0, _options_press_a }, { 1, _options_press_b }, { 2, _options_press_x }, { 3, _options_press_y },
	{ 8, _options_press_up }, { 9, _options_press_down }, { 10, _options_press_left }, { 11, _options_press_right },
	/* (Back is B, as on the original's pause screens) */
	{ 13, _options_press_b },
	{ _event_stick_up, _options_press_up }, { _event_stick_down, _options_press_down },
	{ _event_stick_left, _options_press_left }, { _event_stick_right, _options_press_right }
};

/* (and as a screen opens and closes) */
static struct ui_widget_event_handler_reference event_handlers[NUMBEROF(presses) + 2];
static struct ui_widget_game_data_input_reference draw_input;
/* (credits_row_take) */
static struct ui_widget_event_handler_reference credits_row_handlers[4];

static struct options_state states[MAXIMUM_NUMBER_OF_LOCAL_PLAYERS];
/* each player's screen, of the table */
static short screen_of[MAXIMUM_NUMBER_OF_LOCAL_PLAYERS];
/* a warning opened from the pause menu's list: back from it, in the same
moment of the game, its row is chosen again */
static struct { short row; long time; } left_at[MAXIMUM_NUMBER_OF_LOCAL_PLAYERS];
/* the naming keyboard is open for this player's layout (NONE: it is not), and
the name it had */
static short naming = NONE;
static unsigned short name_before[OWN_BUTTON_LAYOUT_NAME_LENGTH];
/* the players who crouch by a press until the next (options_menu_crouch) */
static boolean crouch_toggles[MAXIMUM_NUMBER_OF_LOCAL_PLAYERS];

/* ---------- the values */

static boolean host_is_the_main_menu(short host)
{
	return host >= _options_host_profile_controller;
}

/* the profile the pages are about: the one being edited in the main menu, in
a game the player's */
static boolean profile_read(short local_player_index, short host, struct player_profile *profile)
{
	if (host_is_the_main_menu(host))
	{
		struct player_profile const *edited = player_ui_get_edit_player_profile();

		if (!edited)
			return FALSE;
		*profile = *edited;
		return TRUE;
	}
	player_ui_get_active_player_profile(player_ui_port_profile_place(local_player_index), profile);
	return TRUE;
}

static void values_read(short local_player_index, short host, struct options_values *values)
{
	struct player_profile profile;
	struct player_profile_controller_settings const *controls = &profile.controller_settings;

	csmemset(&profile, 0, sizeof(profile));
	profile_read(local_player_index, host, &profile);
	csmemset(values, 0, sizeof(*values));
	values->sticks = controls->joystick_preset;
	values->buttons = controls->button_preset;
	values->sensitivity = controls->look_sensitivity;
	values->invert = controls->invert_look;
	values->vibration = !controls->vibration_disabled;
	values->flight = controls->flight_stick_aircraft_controls;
	values->autocenter = controls->autocenter;
	values->crouch_toggles = TEST_FLAG(profile.flags, _player_profile_crouch_toggles_bit) != 0;
	options_store_read(values);
}

/* the player's profile given what was set: he plays with it at once
(player_ui_set_active_player_profile) and it is saved */
static void player_values_keep(short local_player_index, short host, struct options_values const *values)
{
	short place = player_ui_port_profile_place(local_player_index);
	long profile_index = player_ui_get_active_player_profile_index(place);
	struct player_profile profile, before;
	struct player_profile_controller_settings *controls = &profile.controller_settings;

	if (!profile_read(local_player_index, host, &profile))
		return;
	before = profile;
	controls->joystick_preset = values->sticks;
	controls->button_preset = values->buttons;
	controls->look_sensitivity = values->sensitivity;
	controls->invert_look = values->invert;
	controls->vibration_disabled = !values->vibration;
	controls->flight_stick_aircraft_controls = values->flight;
	controls->autocenter = values->autocenter;
	SET_FLAG(profile.flags, _player_profile_crouch_toggles_bit, values->crouch_toggles);
	if (!csmemcmp(&profile, &before, sizeof(profile)))
		return;
	/* (the main menu's SAVE CHANGES saves it, as whatever else was edited) */
	if (host_is_the_main_menu(host))
	{
		*player_ui_get_edit_player_profile() = profile;
		return;
	}
	player_ui_set_active_player_profile(place, profile_index, &profile);
	/* (a level started without a profile, from init.txt: for this game only.
	So with one of the game's own: Default stays what it is for the next) */
	if (profile_index != NONE && !TEST_FLAG(profile_index, _saved_game_file_index_read_only_bit))
		player_profile_save(profile_index, &profile);
	platform_log("options menu: player %d's controls kept: sticks %d, buttons %d, look %d%s%s%s%s%s", local_player_index + 1,
		values->sticks, values->buttons, values->sensitivity, values->invert ? ", inverted" : "", values->vibration ? "" : ", no vibration",
		values->flight ? ", flight inverted" : "", values->autocenter ? ", centering" : "", values->crouch_toggles ? ", crouch toggles" : "");
}

/* ---------- the screens */

static short screen_player(struct widget_instance const *widget)
{
	return PIN(widget->local_player_index, 0, MAXIMUM_NUMBER_OF_LOCAL_PLAYERS - 1);
}

/* its place in the table; NONE: not one of ours */
static short screen_find(long tag_index)
{
	short index;

	for (index = 0; index < (short)NUMBEROF(screens); index++)
		if (tag_index != NONE && tag_loaded(UI_WIDGET_DEFINITION_TAG, screens[index].tag) == tag_index)
			return index;
	return NONE;
}

/* whose menu a player's screen is. Two who see a film together have the campaign's whole one (ui_widget.c, ui_check_for_pause_game), but its rows are
those of two: QUIT, which asks first, for nothing is saved for two (game_state_save_to_persistent_storage) */
static short screen_host(short player)
{
	short const host = screens[screen_of[player]].host;

	return host == _options_host_campaign && local_player_count() > 1 ? _options_host_cooperative : host;
}

static void screen_opened(struct widget_instance *widget)
{
	short player = screen_player(widget);
	struct options_values values;
	unsigned char layouts[MAXIMUM_OPTIONS_LAYOUTS];
	short count = button_layouts_list(layouts, NUMBEROF(layouts));
	short screen = screen_find(widget->definition_tag_index);

	screen_of[player] = screen == NONE ? 0 : screen;
	values_read(player, screen_host(player), &values);
	options_open(&states[player], screen_host(player), &values, layouts, count);
	if (left_at[player].row && left_at[player].time == game_time_get())
		states[player].row = (unsigned char)left_at[player].row;
	left_at[player].row = 0;
}

/* a warning of the game's over the pause menu; back from it leads here */
static boolean warning_open(struct widget_instance *widget, char const *name, short view)
{
	short player = screen_player(widget);
	short row = states[player].row;
	struct widget_instance *warning = ui_widget_load_by_name_or_tag(name, NONE, NULL, widget->local_player_index, widget->definition_tag_index, NONE, NONE);

	if (!warning)
		return FALSE;
	/* (one made for half a screen: it darkens as much of the screen as there is behind it, and stands in the middle of that) */
	if (view == _options_view_half)
	{
		boolean const whole = screens[screen_of[player]].view == _options_view_whole;
		struct ui_widget_definition *definition = tag_get(UI_WIDGET_DEFINITION_TAG, warning->definition_tag_index);
		struct widget_instance *part;

		definition->bounds.y1 = (short)(definition->bounds.y0 + (whole ? 480 : 240));
		for (part = whole ? warning->child : NULL; part; part = part->next)
			part->vertical_offset += 120;
	}
	left_at[player].row = row;
	left_at[player].time = game_time_get();
	return TRUE;
}

/* LEAVE GAME: the original's own function, and the screen closed after it */
static boolean match_leave(struct widget_instance *widget, struct event_record *event)
{
	boolean deleted = FALSE;

	if (!ui_widget_event_handler_function_invoke(widget, event, _function_quit_netgame, &deleted))
		return deleted;
	if (!deleted)
		ui_widget_delete(widget);
	return TRUE;
}

/* the original's keyboard for a layout's name; options_menu_frame has the end
of it */
static void name_ask(short player)
{
	struct own_button_layout *layout = &states[player].layout;

	csmemcpy(name_before, layout->name, sizeof(name_before));
	if (virtual_keyboard_launch((wchar_t *)layout->name, sizeof(layout->name), VIRTUAL_KEYBOARD_BUTTON_LAYOUT_CAPTION))
		naming = player;
}

/* the volume the chosen row sets, 0 to 1; the master volume is that of every
sound, the louder of the others shows it */
static real volume_set(struct options_state const *state)
{
	unsigned char music = state->values.music, effects = state->values.effects;

	return (real)(state->row == _options_row_music ? music : state->row == _options_row_effects ? effects : MAX(music, effects)) / OPTIONS_VOLUME_MOST;
}

static boolean screen_press(struct widget_instance *widget, struct event_record *event, short press, short button)
{
	short player = screen_player(widget);
	struct options_state *state = &states[player];
	struct options_values before, were = state->values, now;
	short host = screen_host(player), view = screens[screen_of[player]].view, page = state->page;
	boolean deleted = FALSE;
	short sound = NONE;

	options_console_kept(state, options_store_kept());
	before = state->before;
	switch (state->waiting ? options_press_button(state, button) : press == NONE ? _options_do_nothing : options_press(state, press))
	{
	case _options_do_move:
		sound = _audio_cursor;
		break;
	case _options_do_change:
		options_store_try(&were, &state->values);
		if (page == _options_page_sound)
			options_click(volume_set(state));
		else
			sound = _audio_cursor;
		break;
	case _options_do_open:
		options_store_read(&now);
		options_console_now(state, &now);
		/* (in a pause of the campaign a sound waits until the game goes on, and
		those of every page opened would then be heard at once) */
		sound = game_time_get_paused() ? NONE : _audio_forward;
		break;
	case _options_do_back:
		options_store_try(&were, &state->values);
		sound = _audio_back;
		/* (the main menu's page itself is left, unless it was a layout's) */
		if (host_is_the_main_menu(host) && page != _options_page_layout)
		{
			ui_widget_port_go_back(widget);
			deleted = TRUE;
		}
		break;
	case _options_do_keep:
		player_values_keep(player, host, &state->values);
		options_store_keep(&before, &state->values);
		sound = _audio_back;
		if (host_is_the_main_menu(host))
		{
			ui_widget_port_go_back(widget);
			deleted = TRUE;
		}
		break;
	case _options_do_name:
		name_ask(player);
		break;
	case _options_do_layouts:
		options_store_layouts_keep();
		sound = _audio_back;
		break;
	case _options_do_resume:
		/* (a match's menu is one player's: the others' stay) */
		if (host == _options_host_multiplayer)
			ui_widgets_close_all_for_local_player(player);
		else
			ui_widgets_close_all();
		deleted = TRUE;
		break;
	case _options_do_revert:
		/* (what the original's own warning runs, and its menus closed after it) */
		ui_widget_event_handler_function_invoke(widget, event, _function_restart_at_save, &deleted);
		ui_widgets_close_all();
		deleted = TRUE;
		break;
	case _options_do_restart:
		deleted = warning_open(widget, view == _options_view_half ? "ui\\shell\\error\\confirm_restartlevel_modal_halfscreen" :
			"ui\\shell\\error\\confirm_restartlevel_modal_fullscreen", view);
		sound = _audio_forward;
		break;
	case _options_do_quit:
		if (host == _options_host_multiplayer)
			deleted = match_leave(widget, event);
		else
		{
			/* (the maps have the question of two for half a screen alone) */
			deleted = host == _options_host_cooperative ? warning_open(widget, "ui\\shell\\error\\confirm_quit_modal_halfscreen", _options_view_half) :
				warning_open(widget, "ui\\shell\\error\\warning_saving_file_screen_ingame", view);
			sound = _audio_forward;
		}
		break;
	}
	if (sound != NONE)
		ui_play_audio_feedback_sound(sound);
	return deleted;
}

/* the lines under the objectives: which level, how hard, how long since the
checkpoint. A level that is not the campaign's has none */
static void level_lines(wchar_t *level_line, wchar_t *checkpoint_line, short length)
{
	static char const *const levels[] =
	{
		"The Pillar of Autumn", "Halo", "The Truth and Reconciliation", "The Silent Cartographer", "Assault on the Control Room",
		"343 Guilty Spark", "The Library", "Two Betrayals", "Keyes", "The Maw"
	};
	static char const *const difficulties[] = { "Easy", "Normal", "Heroic", "Legendary" };
	short level = main_get_current_solo_level(), difficulty = game_difficulty_level_get(), index;
	long age = game_state_port_checkpoint_age();
	char text[2][64];

	text[0][0] = 0;
	if (level >= 0 && level < (short)NUMBEROF(levels) && difficulty >= 0 && difficulty < (short)NUMBEROF(difficulties))
		snprintf(text[0], sizeof(text[0]), "%s, %s", levels[level], difficulties[difficulty]);
	options_checkpoint_words(age == NONE ? -1 : age / TICKS_PER_SECOND, text[1], sizeof(text[1]));
	for (index = 0; index < length; index++)
	{
		level_line[index] = (wchar_t)(unsigned char)text[0][index];
		checkpoint_line[index] = (wchar_t)(unsigned char)text[1][index];
	}
}

/* a whole page of its own, not the pause menu's boxes or a question over the game */
static boolean page_is_whole(struct options_state const *state)
{
	return state->page != _options_page_pause && state->page != _options_page_revert;
}

/* whether a page's boxes in a player's part of a split screen lie over the
performance numbers, which stand beside the lower left one's radar: in a quarter
all do; in a half the wide ones, and the two of the campaign's pause menu */
static boolean numbers_covered(struct options_state const *state, short view)
{
	if (view != _options_view_half)
		return view == _options_view_quarter;
	if (state->page == _options_page_pause)
		return state->host == _options_host_cooperative;
	return state->page != _options_page_options && state->page != _options_page_revert;
}

static void screen_draw(struct widget_instance *widget)
{
	wchar_t level_line[64], checkpoint_line[64];
	short player = screen_player(widget);
	struct options_state const *state = &states[player];
	struct options_scene scene;
	struct player_profile profile;

	csmemset(&scene, 0, sizeof(scene));
	scene.alpha = widget->alpha_modifier * (widget->parent ? widget->parent->alpha_modifier : 1.0f);
	player_ui_get_active_player_profile(player_ui_port_profile_place(player), &profile);
	scene.profile_name = profile.player_name;
	scene.view = screens[screen_of[player]].view;
	scene.player = player;
	if ((state->page == _options_page_pause || state->page == _options_page_revert) && screen_host(player) != _options_host_multiplayer)
	{
		scene.objective_count = hud_messaging_port_objectives(scene.objectives, NUMBEROF(scene.objectives));
		level_lines(level_line, checkpoint_line, NUMBEROF(level_line));
		scene.level_line = level_line;
		scene.checkpoint_line = checkpoint_line;
	}
	/* (a whole page is one of the menus' for the performance numbers, as the
	main menu's are; beside the pause menu's boxes they stay where the game has
	them) */
	if (page_is_whole(state) && scene.view == _options_view_whole)
		screen_note_page();
	if (numbers_covered(state, scene.view))
		screen_note_covered();
	options_draw(state, &scene);
}

/* a pause screen of the map's made the place for our pages */
static void screen_take(char const *name, short host)
{
	long screen_index = tag_loaded(UI_WIDGET_DEFINITION_TAG, name);
	struct ui_widget_definition *screen, *place;
	struct ui_widget_child_reference *child;

	if (screen_index == NONE)
		return;
	screen = tag_get(UI_WIDGET_DEFINITION_TAG, screen_index);
	child = screen->child_widgets.count > 0 ? screen->child_widgets.address : NULL;
	if (!child && host == _options_host_credits)
	{
		/* (a picture and nothing in it: without the picture the screen itself is the place) */
		screen->background_bitmap.index = NONE;
		screen->game_data_inputs.count = 1;
		screen->game_data_inputs.address = &draw_input;
		screen->event_handlers.count = NUMBEROF(event_handlers);
		screen->event_handlers.address = event_handlers;
		options_draw_begin(host);
		return;
	}
	if (!child || child->widget_tag.index == NONE)
	{
		platform_log("options menu: %s has no place for the pages: it stays the map's", name);
		return;
	}
	place = tag_get(UI_WIDGET_DEFINITION_TAG, child->widget_tag.index);
	child->horizontal_offset = child->vertical_offset = 0;
	place->type = 0;   /* (a box, whatever it was) */
	place->bounds = screen->bounds;
	place->background_bitmap.index = NONE;
	place->child_widgets.count = 0;
	place->event_handlers.count = 0;
	place->game_data_inputs.count = 1;
	place->game_data_inputs.address = &draw_input;
	screen->child_widgets.count = 1;
	screen->event_handlers.count = NUMBEROF(event_handlers);
	screen->event_handlers.address = event_handlers;
	options_draw_begin(host);
}

/* the main menu's CREDITS (2026-12-24): the original has a fourth row there, GAME DEMOS, which took itself away as it was
made, for want of demos. Its picture says CREDITS (game/assets/titles), and it opens its screen as the
row above it, SETTINGS, opens its own */
static void credits_row_take(void)
{
	long row_index = tag_loaded(UI_WIDGET_DEFINITION_TAG, "ui\\shell\\main_menu\\main_menu_item_game_demos");
	long above_index = tag_loaded(UI_WIDGET_DEFINITION_TAG, "ui\\shell\\main_menu\\main_menu_item_settings");
	long screen_index = tag_loaded(UI_WIDGET_DEFINITION_TAG, CREDITS_SCREEN);
	struct ui_widget_definition *row, *above;
	short index;

	if (row_index == NONE || above_index == NONE || screen_index == NONE)
		return;
	row = tag_get(UI_WIDGET_DEFINITION_TAG, row_index);
	above = tag_get(UI_WIDGET_DEFINITION_TAG, above_index);
	if (above->event_handlers.count > (long)NUMBEROF(credits_row_handlers))
		return;
	for (index = 0; index < (short)above->event_handlers.count; index++)
	{
		credits_row_handlers[index] = ((struct ui_widget_event_handler_reference const *)above->event_handlers.address)[index];
		credits_row_handlers[index].widget_tag.index = screen_index;
	}
	row->event_handlers.count = above->event_handlers.count;
	row->event_handlers.address = credits_row_handlers;
}

/* ---------- public code */

void options_menu_tags_loaded(void)
{
	short index;

	csmemset(event_handlers, 0, sizeof(event_handlers));
	for (index = 0; index < (short)NUMBEROF(event_handlers); index++)
	{
		short left = (short)(NUMBEROF(event_handlers) - 1 - index);

		event_handlers[index].flags = FLAG(_handler_run_function_bit);
		event_handlers[index].event_type = left == 0 ? _event_deleted : left == 1 ? _event_created : presses[index].event;
		event_handlers[index].function = left == 0 ? OPTIONS_FUNCTION_CLOSED : left == 1 ? OPTIONS_FUNCTION_OPEN : OPTIONS_FUNCTION_PRESS;
		event_handlers[index].widget_tag.index = NONE;
		event_handlers[index].sound_effect.index = NONE;
	}
	csmemset(&draw_input, 0, sizeof(draw_input));
	draw_input.function = OPTIONS_GAME_DATA_DRAW;
	options_store_begin();
	button_layouts_begin(options_store_layouts());
	naming = NONE;
	for (index = 0; index < (short)NUMBEROF(screens); index++)
		screen_take(screens[index].tag, screens[index].host);
	credits_row_take();
	csmemset(left_at, 0, sizeof(left_at));
}

void options_menu_tags_unloaded(void)
{
	options_art_dispose();
}

boolean options_menu_event(struct widget_instance *widget, struct event_record *event,
	unsigned short function_index, boolean *widget_deleted, boolean *result)
{
	short event_type = NONE, index;

	if (function_index < OPTIONS_FUNCTION_OPEN || function_index > OPTIONS_FUNCTION_CLOSED)
		return FALSE;
	*result = TRUE;
	if (function_index == OPTIONS_FUNCTION_CLOSED)
	{
		struct options_state *state = &states[screen_player(widget)];

		options_console_kept(state, options_store_kept());
		options_store_try(&state->values, &state->before);
		return TRUE;
	}
	if (function_index == OPTIONS_FUNCTION_OPEN)
	{
		screen_opened(widget);
		return TRUE;
	}
	if (event->type == _event_type_button)
		event_type = event->data.button.index;
	else if (event->type == _event_type_left_stick)
	{
		event_type = event->data.stick.y == SHORT_MAX ? _event_stick_up : event->data.stick.y == SHORT_MIN ? _event_stick_down :
			event->data.stick.x == SHORT_MIN ? _event_stick_left : _event_stick_right;
	}
	for (index = 0; index < (short)NUMBEROF(presses); index++)
	{
		if (presses[index].event == event_type)
		{
			*widget_deleted = screen_press(widget, event, presses[index].press, event_type);
			break;
		}
	}
	return TRUE;
}

boolean options_menu_game_data(struct widget_instance *widget, unsigned short function_index)
{
	if (function_index != OPTIONS_GAME_DATA_DRAW)
		return video_setup_menu_game_data(widget, function_index);
	screen_draw(widget);
	return TRUE;
}

void options_menu_frame(void)
{
	short player = naming;
	struct own_button_layout *layout;
	boolean kept;

	options_art_frame();
	options_click_frame();
	if (player == NONE || virtual_keyboard_active())
		return;
	naming = NONE;
	layout = &states[player].layout;
	kept = virtual_keyboard_last_exit_saved_text();
	layout->name[NUMBEROF(layout->name) - 1] = 0;
	/* (no letters at all: the name it had) */
	if (!kept || !layout->name[0])
		csmemcpy(layout->name, name_before, sizeof(name_before));
	options_named(&states[player], kept);
}

boolean options_menu_crouch(short local_player_index, long unit_index, boolean seated, short press, byte *button)
{
	static struct crouch_toggle toggles[MAXIMUM_NUMBER_OF_LOCAL_PLAYERS];
	struct player_profile profile;

	if (local_player_index < 0 || local_player_index >= MAXIMUM_NUMBER_OF_LOCAL_PLAYERS)
		return FALSE;
	player_ui_get_active_player_profile(player_ui_port_profile_place(local_player_index), &profile);
	crouch_toggles[local_player_index] = !seated && TEST_FLAG(profile.flags, _player_profile_crouch_toggles_bit);
	if (!crouch_toggles[local_player_index])
	{
		crouch_toggle_forget(&toggles[local_player_index]);
		return FALSE;
	}
	*button = (byte)crouch_toggle_step(&toggles[local_player_index], unit_index, game_time_get(), *button, press);
	return TRUE;
}

boolean options_menu_crouch_toggles(short local_player_index)
{
	return local_player_index >= 0 && local_player_index < MAXIMUM_NUMBER_OF_LOCAL_PLAYERS && crouch_toggles[local_player_index];
}

boolean options_menu_start(struct widget_instance const *widget)
{
	short player = screen_player(widget);
	struct options_state *state = &states[player];
	struct options_values before;

	if (screen_find(widget->definition_tag_index) == NONE)
		return FALSE;
	if (!options_start(state))
		return FALSE;
	options_console_kept(state, options_store_kept());
	before = state->before;
	player_values_keep(player, screen_host(player), &state->values);
	options_store_keep(&before, &state->values);
	state->before = state->values;
	return FALSE;
}

void options_menu_where(struct widget_instance const *widget, char *place, long size)
{
	struct options_state const *state = &states[screen_player(widget)];

	if (screen_find(widget->definition_tag_index) != NONE)
		snprintf(place, size, "%s=%d %s", options_page_name(state), state->row, options_row_name(state, state->row));
}
