/*
OPTIONS_PAGES.C

Halo 360 FPS: the pause menu's pages (options_pages.h says what for).

The rules are the original's setup pages': up and down go round the rows,
left and right round a row's values, A keeps and goes back, B goes back and
keeps nothing. A volume alone stops at its ends: one press more at the
loudest must not be silence.
*/

#include "options_pages.h"
#include "button_layouts.h"

#include <stddef.h>
#include <stdio.h>
#include <string.h>

/* ---------- constants */

static char const *const campaign_rows[] = { "RESUME GAME", "OPTIONS", "REVERT TO SAVED", "RESTART LEVEL", "SAVE AND QUIT" };
/* (in a split screen the original has QUIT for SAVE AND QUIT) */
static char const *const cooperative_rows[] = { "RESUME GAME", "OPTIONS", "REVERT TO SAVED", "RESTART LEVEL", "QUIT" };
static char const *const multiplayer_rows[] = { "RESUME GAME", "OPTIONS", "LEAVE GAME" };
static short const campaign_deeds[] = { _options_do_resume, _options_do_open, _options_do_revert, _options_do_restart, _options_do_quit };
static short const multiplayer_deeds[] = { _options_do_resume, _options_do_open, _options_do_quit };
enum { PAUSE_ROW_OPTIONS = 1 };

static char const *const options_rows[] = { "CONTROLLER SETUP", "ADVANCED SETUP", "SOUND SETUP", "VIDEO SETUP" };
static char const *const options_descriptions[] =
{
	"Change the button and thumb-\nstick functions for this profile.",
	"Change the controller behavior\nfor this profile.",
	"Change how loud the music and\nthe rest of the game are.",
	"Change what is shown on the\nscreen."
};

static char const *const controller_rows[] = { "THUMBSTICK SETTINGS:", "BUTTON SETTINGS:" };
static char const *const advanced_rows[] =
	{ "INVERT THUMBSTICK:", "LOOK SENSITIVITY:", "CONTROLLER VIBRATION:", "INVERT FLIGHT CONTROL:", "AUTO-CENTER:", "CROUCH:" };
static char const *const sound_rows[] = { "MASTER VOLUME:", "MUSIC VOLUME:", "EFFECTS VOLUME:" };
/* (the counter's second is there while the counter is shown: options_row_at) */
static char const *const video_rows[] =
{
	"FPS COUNTER:", "SHOW IN CUTSCENES / MENU:", "EDGE SMOOTHING:"
};
static char const *const layout_rows[OPTIONS_LAYOUT_ROWS] =
{
	"FIRE WEAPON:", "THROW GRENADE:", "MELEE ATTACK:", "JUMP:", "CROUCH:",
	"SWITCH WEAPON:", "SWITCH GRENADE:", "ACTION/RELOAD:", "FLASHLIGHT:", "SCOPE ZOOM:", "CHANGE NAME", "SAVE CHANGES"
};
static unsigned char const layout_actions[] =
{
	_layout_action_fire, _layout_action_throw_grenade, _layout_action_melee, _layout_action_jump, _layout_action_crouch,
	_layout_action_switch_weapon, _layout_action_switch_grenade, _layout_action_action, _layout_action_flashlight, _layout_action_zoom
};

static char const *const numbers[] = { "0", "1", "2", "3", "4", "5", "6", "7", "8", "9", "10" };
static char const *const stick_names[OPTIONS_STICKS] = { "DEFAULT", "SOUTHPAW", "LEGACY", "LEGACY SOUTHPAW" };
/* (the original's words for each) */
static char const *const sensitivity_helps[] =
{
	"Look sensitivity will be moderately sluggish.",
	"Look sensitivity will be a little sluggish.",
	"Look sensitivity will be just right - not too fast, not too slow.",
	"Look sensitivity will be just a tiny bit faster than average.",
	"Look sensitivity will be just a little faster than average.",
	"Look sensitivity will be faster than average.",
	"Look sensitivity will be moderately faster than average.",
	"Look sensitivity will be quite fast.",
	"Look sensitivity will be extremely fast.",
	"Look sensitivity will be ultra-sensitive."
};

/* (the numbers: hidden, and shown while one plays alone once they are not, as
when the game is started for the first time; the screen as the console was set) */
static struct options_values const defaults =
{
	0, 0, OPTIONS_SENSITIVITY_DEFAULT, 0, 1, 0, 0, 0,
	OPTIONS_VOLUME_MOST, OPTIONS_VOLUME_MOST, OPTIONS_VOLUME_MOST, 0, 0, 0,
};

#define COUNT(array) ((short)(sizeof(array) / sizeof((array)[0])))

/* ---------- private code */

static int host_is_a_pause(struct options_state const *state)
{
	return state->host <= _options_host_multiplayer;
}

static short wrapped(short value, short step, short count)
{
	return (short)((value + step + count) % count);
}

static int is_settings_page(short page)
{
	return page >= _options_page_controller && page <= _options_page_video;
}

/* the page's own values taken from another set */
static void page_values_copy(short page, struct options_values *to, struct options_values const *from)
{
	switch (page)
	{
	case _options_page_controller:
		to->sticks = from->sticks;
		to->buttons = from->buttons;
		break;
	case _options_page_advanced:
		to->invert = from->invert;
		to->sensitivity = from->sensitivity;
		to->vibration = from->vibration;
		to->flight = from->flight;
		to->autocenter = from->autocenter;
		to->crouch_toggles = from->crouch_toggles;
		break;
	case _options_page_sound:
		to->master = from->master;
		to->music = from->music;
		to->effects = from->effects;
		break;
	case _options_page_video:
		to->counter_shown = from->counter_shown;
		to->counter_everywhere = from->counter_everywhere;
		to->edges_smoothed = from->edges_smoothed;
		break;
	}
}

static short layout_place(struct options_state const *state)
{
	short index;

	for (index = 0; index < state->layout_count; index++)
		if (state->layouts[index] == state->values.buttons)
			return index;
	/* (a layout that is gone: the game plays the standard one) */
	return 0;
}

static unsigned char *volume(struct options_state *state, short row)
{
	return row == _options_row_master ? &state->values.master : row == _options_row_music ? &state->values.music : &state->values.effects;
}

static unsigned char *yes_or_no(struct options_state *state, short row)
{
	switch (row)
	{
	case _options_row_invert: return &state->values.invert;
	case _options_row_vibration: return &state->values.vibration;
	case _options_row_flight: return &state->values.flight;
	case _options_row_autocenter: return &state->values.autocenter;
	default: return &state->values.crouch_toggles;
	}
}

/* left (-1) or right (1) on the chosen row; whether its value is another */
static int value_step(struct options_state *state, short step)
{
	struct options_values *values = &state->values;

	switch (state->page)
	{
	case _options_page_controller:
		if (state->row == _options_row_sticks)
			values->sticks = (unsigned char)wrapped(values->sticks, step, OPTIONS_STICKS);
		else if (state->layout_count > 0)
			values->buttons = state->layouts[wrapped(layout_place(state), step, state->layout_count)];
		return 1;
	case _options_page_advanced:
		if (state->row == _options_row_sensitivity)
		{
			values->sensitivity = (unsigned char)(OPTIONS_SENSITIVITY_LEAST + wrapped((short)(values->sensitivity - OPTIONS_SENSITIVITY_LEAST),
				step, OPTIONS_SENSITIVITY_MOST - OPTIONS_SENSITIVITY_LEAST + 1));
		}
		else
		{
			unsigned char *value = yes_or_no(state, state->row);

			*value = !*value;
		}
		return 1;
	case _options_page_sound:
	{
		unsigned char *value = volume(state, state->row);

		if (step < 0 ? *value == 0 : *value >= OPTIONS_VOLUME_MOST)
			return 0;
		*value = (unsigned char)(*value + step);
		return 1;
	}
	case _options_page_video:
		switch (options_row_at(state, state->row))
		{
		case _options_row_counter_everywhere: values->counter_everywhere = !values->counter_everywhere; break;
		case _options_row_smoothing: values->edges_smoothed = !values->edges_smoothed; break;
		default: values->counter_shown = !values->counter_shown; break;
		}
		return 1;
	}
	return 0;
}

static short pause_press(struct options_state *state)
{
	short deed = state->host == _options_host_multiplayer ? multiplayer_deeds[state->row] : campaign_deeds[state->row];

	if (deed == _options_do_revert)
	{
		/* (asked first) */
		state->pause_row = state->row;
		state->page = _options_page_revert;
		state->row = 0;
		return _options_do_open;
	}

	if (deed == _options_do_open)
	{
		state->pause_row = state->row;
		state->page = _options_page_options;
		state->row = state->options_row = 0;
	}
	return deed;
}

/* a page of settings left: back to OPTIONS, on its own row; in the main menu
the page's screen itself is left (the host's, which has nothing behind it) */
static void settings_leave(struct options_state *state)
{
	memset(&state->changed, 0, sizeof(state->changed));
	if (host_is_a_pause(state))
	{
		state->page = _options_page_options;
		state->row = state->options_row;
	}
}

/* the page's values put back, or all of them the defaults: the counter's
second row may have gone or come with that, and the cursor stays on the row it
was on; on the counter's, when it was on the one that is gone */
static void page_values_put(struct options_state *state, struct options_values const *from)
{
	short row = options_row_at(state, state->row);

	page_values_copy(state->page, &state->values, from);
	if (state->page != _options_page_video)
		return;
	for (state->row = 0; options_row_at(state, state->row) != row; state->row++)
		if (state->row >= options_row_count(state))
		{
			state->row = _options_row_counter;
			return;
		}
}

/* a press has changed values: noted, which */
static short values_changed(struct options_state *state, struct options_values const *were)
{
	unsigned char const *now = (unsigned char const *)&state->values, *then = (unsigned char const *)were;
	unsigned char *changed = (unsigned char *)&state->changed;
	size_t at;

	for (at = 0; at < sizeof(*were); at++)
		changed[at] |= now[at] != then[at];
	return _options_do_change;
}

static unsigned char pinned(unsigned char value, unsigned char least, unsigned char most)
{
	return value < least ? least : value > most ? most : value;
}

/* the layouts as they are now, and the one the page's row then has */
static void layouts_read(struct options_state *state, unsigned char chosen)
{
	state->layout_count = (unsigned char)button_layouts_list(state->layouts, MAXIMUM_OPTIONS_LAYOUTS);
	state->values.buttons = chosen;
	state->values.buttons = state->layouts[layout_place(state)];
}

/* back from the layout's page to CONTROLLER SETUP */
static void layout_leave(struct options_state *state)
{
	state->page = _options_page_controller;
	state->row = _options_row_buttons;
	state->waiting = state->asked = 0;
}

/* Y and X on the main menu's CONTROLLER SETUP */
static short layout_begin(struct options_state *state, short press)
{
	struct own_button_layout const *own = button_layout_own(state->values.buttons);

	if (state->host != _options_host_profile_controller)
		return _options_do_nothing;
	if (press == _options_press_x && own)
	{
		state->layout = *own;
		state->page = _options_page_layout;
		state->row = 0;
		return _options_do_open;
	}
	if (press == _options_press_y && button_layouts_room())
	{
		/* (it begins as the layout that is chosen) */
		button_layout_copy(state->values.buttons, &state->layout);
		return _options_do_name;
	}
	return _options_do_nothing;
}

static short layout_press(struct options_state *state, short press)
{
	unsigned char asked = state->asked;
	short column = (short)(state->row >= _options_row_rename ? state->row - _options_row_rename : state->row / OPTIONS_LAYOUT_COLUMN);
	short line = (short)(state->row >= _options_row_rename ? OPTIONS_LAYOUT_COLUMN : state->row % OPTIONS_LAYOUT_COLUMN);

	state->asked = 0;
	switch (press)
	{
	case _options_press_up:
	case _options_press_down:
		line = wrapped(line, press == _options_press_up ? -1 : 1, OPTIONS_LAYOUT_COLUMN + 1);
		break;
	case _options_press_left:
	case _options_press_right:
		column = !column;
		break;
	case _options_press_a:
		if (state->row == _options_row_rename)
			return _options_do_name;
		if (state->row == _options_row_save)
		{
			unsigned char number = state->layout.number;

			if (number)
				button_layout_change(&state->layout);
			else
				number = button_layout_add(&state->layout);
			layout_leave(state);
			layouts_read(state, number);
			return _options_do_layouts;
		}
		state->waiting = 1;
		return _options_do_move;
	case _options_press_b:
		layout_leave(state);
		return _options_do_back;
	case _options_press_x:
		/* (a second time: gone) */
		if (!asked)
		{
			state->asked = 1;
			return _options_do_move;
		}
		if (state->layout.number)
			button_layout_remove(state->layout.number);
		layout_leave(state);
		layouts_read(state, state->values.buttons);
		return _options_do_layouts;
	default:
		return _options_do_nothing;
	}
	state->row = (unsigned char)(line == OPTIONS_LAYOUT_COLUMN ? _options_row_rename + column : column * OPTIONS_LAYOUT_COLUMN + line);
	return _options_do_move;
}

/* ---------- public code */

void options_console_now(struct options_state *state, struct options_values const *now)
{
	short page;

	for (page = _options_page_sound; page <= _options_page_video; page++)
	{
		page_values_copy(page, &state->values, now);
		page_values_copy(page, &state->before, now);
	}
}

void options_console_kept(struct options_state *state, struct options_values const *kept)
{
	unsigned char const *now = (unsigned char const *)&state->values, *changed = (unsigned char const *)&state->changed;
	unsigned char *before = (unsigned char *)&state->before;
	size_t at;

	for (at = offsetof(struct options_values, master); at < sizeof(*kept); at++)
		before[at] = changed[at] ? ((unsigned char const *)kept)[at] : now[at];
}

short options_layout_action(short row)
{
	return row >= 0 && row < _options_row_rename ? layout_actions[row] : -1;
}

short options_press_button(struct options_state *state, short button)
{
	if (button == _layout_button_back)
	{
		state->waiting = 0;
		return _options_do_back;
	}
	if (!button_layout_trade(&state->layout, options_layout_action(state->row), button))
		return _options_do_nothing;
	state->waiting = 0;
	return _options_do_change;
}

void options_named(struct options_state *state, int kept)
{
	/* (a new one whose name was not kept is not made; one that is there keeps
	its old name, which the host puts back) */
	if (kept && state->page == _options_page_controller)
	{
		state->page = _options_page_layout;
		state->row = 0;
	}
}

short options_first_page(short host)
{
	return host == _options_host_profile_controller ? _options_page_controller :
		host == _options_host_profile_advanced ? _options_page_advanced :
		host == _options_host_profile_video ? _options_page_video :
		host == _options_host_credits ? _options_page_credits : _options_page_pause;
}

void options_open(struct options_state *state, short host, struct options_values const *values,
	unsigned char const *layouts, short layout_count)
{
	memset(state, 0, sizeof(*state));
	state->host = (unsigned char)host;
	state->page = (unsigned char)options_first_page(host);
	state->values = *values;
	/* (a file of another build, or a changed one, may hold anything) */
	state->values.sticks = pinned(values->sticks, 0, OPTIONS_STICKS - 1);
	/* (0: never set, by a player without a profile: the game's own is the default) */
	state->values.sensitivity = values->sensitivity ? pinned(values->sensitivity, OPTIONS_SENSITIVITY_LEAST, OPTIONS_SENSITIVITY_MOST) : OPTIONS_SENSITIVITY_DEFAULT;
	state->values.invert = values->invert != 0;
	state->values.vibration = values->vibration != 0;
	state->values.flight = values->flight != 0;
	state->values.autocenter = values->autocenter != 0;
	state->values.crouch_toggles = values->crouch_toggles != 0;
	state->values.master = pinned(values->master, 0, OPTIONS_VOLUME_MOST);
	state->values.music = pinned(values->music, 0, OPTIONS_VOLUME_MOST);
	state->values.effects = pinned(values->effects, 0, OPTIONS_VOLUME_MOST);
	state->values.counter_shown = values->counter_shown != 0;
	state->values.counter_everywhere = values->counter_everywhere != 0;
	state->values.edges_smoothed = values->edges_smoothed != 0;
	if (layout_count > MAXIMUM_OPTIONS_LAYOUTS)
		layout_count = MAXIMUM_OPTIONS_LAYOUTS;
	if (layout_count > 0)
		memcpy(state->layouts, layouts, layout_count);
	state->layout_count = (unsigned char)(layout_count > 0 ? layout_count : 0);
	if (state->layout_count > 0)
		state->values.buttons = state->layouts[layout_place(state)];
	state->before = state->values;
}

short options_page_ahead(struct options_state const *state)
{
	struct options_state ahead = *state;

	/* (Y and X, there) */
	if (state->host == _options_host_profile_controller)
		return _options_page_layout;
	if (state->page == _options_page_pause || state->page == _options_page_options)
		options_press(&ahead, _options_press_a);
	return ahead.page;
}

char const *options_page_name(struct options_state const *state)
{
	static char const *const names[NUMBER_OF_OPTIONS_PAGES] =
	{
		"pause", "options", "controller", "advanced", "sound", "video", "layout", "revert", "credits",
	};

	return state->page < NUMBER_OF_OPTIONS_PAGES ? names[state->page] : "";
}

short options_row_count(struct options_state const *state)
{
	switch (state->page)
	{
	case _options_page_pause: return state->host == _options_host_multiplayer ? COUNT(multiplayer_rows) : COUNT(campaign_rows);
	case _options_page_options: return COUNT(options_rows);
	case _options_page_controller: return COUNT(controller_rows);
	case _options_page_advanced: return COUNT(advanced_rows);
	case _options_page_sound: return COUNT(sound_rows);
	case _options_page_layout: return OPTIONS_LAYOUT_ROWS;
	case _options_page_revert:
	case _options_page_credits: return 1;
	default: return state->values.counter_shown ? COUNT(video_rows) : COUNT(video_rows) - 1;
	}
}

short options_row_at(struct options_state const *state, short place)
{
	return state->page == _options_page_video && place > _options_row_counter && !state->values.counter_shown ? place + 1 : place;
}

int options_row_is_under(struct options_state const *state, short row)
{
	return state->page == _options_page_video && options_row_at(state, row) == _options_row_counter_everywhere;
}

short options_press(struct options_state *state, short press)
{
	short count = options_row_count(state);
	struct options_values were = state->values;

	if (state->page == _options_page_layout)
		return layout_press(state, press);
	/* (nothing to choose or to keep there: back, with either) */
	if (state->page == _options_page_credits)
		return press == _options_press_a || press == _options_press_b ? _options_do_back : _options_do_nothing;
	if (state->page == _options_page_controller && (press == _options_press_x || press == _options_press_y))
		return layout_begin(state, press);
	switch (press)
	{
	case _options_press_up:
	case _options_press_down:
		if (count < 2)
			return _options_do_nothing;
		state->row = (unsigned char)wrapped(state->row, press == _options_press_up ? -1 : 1, count);
		return _options_do_move;
	case _options_press_left:
	case _options_press_right:
		return is_settings_page(state->page) && value_step(state, press == _options_press_left ? -1 : 1) ?
			values_changed(state, &were) : _options_do_nothing;
	case _options_press_a:
		if (state->page == _options_page_pause)
			return pause_press(state);
		if (state->page == _options_page_revert)
			return _options_do_revert;
		if (state->page == _options_page_options)
		{
			state->options_row = state->row;
			state->page = (unsigned char)(_options_page_controller + state->row);
			state->row = 0;
			return _options_do_open;
		}
		/* (what is kept is what a later B goes back to) */
		page_values_copy(state->page, &state->before, &state->values);
		settings_leave(state);
		return _options_do_keep;
	case _options_press_b:
		if (state->page == _options_page_pause)
			return _options_do_resume;
		if (state->page == _options_page_options || state->page == _options_page_revert)
		{
			state->page = _options_page_pause;
			state->row = state->pause_row;
			return _options_do_back;
		}
		page_values_put(state, &state->before);
		settings_leave(state);
		return _options_do_back;
	case _options_press_y:
		if (!is_settings_page(state->page) || state->page == _options_page_controller || options_page_is_default(state))
			return _options_do_nothing;
		page_values_put(state, &defaults);
		return values_changed(state, &were);
	}
	return _options_do_nothing;
}

int options_start(struct options_state const *state)
{
	return host_is_a_pause(state) && is_settings_page(state->page);
}

int options_page_is_default(struct options_state const *state)
{
	struct options_values values = state->values;

	page_values_copy(state->page, &values, &defaults);
	return !memcmp(&values, &state->values, sizeof(values));
}

char const *options_row_name(struct options_state const *state, short row)
{
	if (row < 0 || row >= options_row_count(state))
		return "";
	switch (state->page)
	{
	case _options_page_pause:
		return state->host == _options_host_multiplayer ? multiplayer_rows[row] :
			state->host == _options_host_cooperative ? cooperative_rows[row] : campaign_rows[row];
	case _options_page_options: return options_rows[row];
	case _options_page_controller: return controller_rows[row];
	case _options_page_advanced: return advanced_rows[row];
	case _options_page_sound: return sound_rows[row];
	case _options_page_layout: return layout_rows[row];
	case _options_page_revert: return "ATTENTION";
	case _options_page_credits: return "CREDITS";
	default: return video_rows[options_row_at(state, row)];
	}
}

char const *options_row_short_name(struct options_state const *state, short row)
{
	if (state->page == _options_page_controller)
		return row == _options_row_sticks ? "THUMBSTICKS:" : "BUTTONS:";
	if (state->page == _options_page_advanced && row == _options_row_vibration)
		return "VIBRATION:";
	if (state->page == _options_page_advanced && row == _options_row_flight)
		return "INVERT FLIGHT:";
	if (options_row_is_under(state, row))
		return "CUTSCENES / MENU:";
	if (state->page == _options_page_video && options_row_at(state, row) == _options_row_smoothing)
		return "SMOOTHING:";
	return options_row_name(state, row);
}

char const *options_row_value(struct options_state const *state, short row)
{
	struct options_values const *values = &state->values;

	switch (state->page)
	{
	case _options_page_controller:
		return row == _options_row_sticks ? stick_names[values->sticks] : "";
	case _options_page_advanced:
		switch (row)
		{
		case _options_row_sensitivity: return numbers[values->sensitivity];
		case _options_row_crouch: return values->crouch_toggles ? "TOGGLE" : "HOLD";
		case _options_row_invert: return values->invert ? "YES" : "NO";
		case _options_row_vibration: return values->vibration ? "YES" : "NO";
		case _options_row_flight: return values->flight ? "YES" : "NO";
		case _options_row_autocenter: return values->autocenter ? "YES" : "NO";
		}
		break;
	case _options_page_sound:
		switch (row)
		{
		case _options_row_master: return numbers[values->master];
		case _options_row_music: return numbers[values->music];
		case _options_row_effects: return numbers[values->effects];
		}
		break;
	case _options_page_video:
		switch (options_row_at(state, row))
		{
		case _options_row_counter: return values->counter_shown ? "SHOW" : "HIDE";
		case _options_row_counter_everywhere: return values->counter_everywhere ? "ON" : "OFF";
		case _options_row_smoothing: return values->edges_smoothed ? "ON" : "OFF";
		}
		break;
	}
	return "";
}

int options_row_has_others(struct options_state const *state, short row)
{
	(void)state, (void)row;
	return 1;
}

void options_checkpoint_words(long seconds, char *words, long size)
{
	long minutes = seconds / 60;

	if (seconds < 0)
		snprintf(words, size, "No checkpoint yet in this level");
	else if (minutes == 0)
		snprintf(words, size, "Last checkpoint: just now");
	else if (minutes < 60)
		snprintf(words, size, "Last checkpoint: %ld minute%s ago", minutes, minutes == 1 ? "" : "s");
	else
		snprintf(words, size, "Last checkpoint: over an hour ago");
}

static char const *sound_help(struct options_values const *values, short row)
{
	short louder = (short)(values->music - values->effects);

	if (values->master == 0)
		return "There will be no sound at all.";
	switch (row)
	{
	case _options_row_master:
		return values->master == OPTIONS_VOLUME_MOST ? "Everything will be as loud as it was made to be." :
			"Everything will be quieter, the music and the rest alike.";
	case _options_row_music:
		if (values->music == 0)
			return "There will be no music.";
		return louder == 0 ? "The music will be as loud as everything else." :
			louder > 0 ? "The music will be louder than everything else." :
			louder >= -3 ? "The music will be a little quieter than everything else." :
			"The music will be much quieter than everything else.";
	default:
		if (values->effects == 0)
			return "There will be nothing to hear but the music.";
		return louder == 0 ? "Weapons, voices and the rest will be as loud as the music." :
			louder < 0 ? "Weapons, voices and the rest will be louder than the music." :
			"Weapons, voices and the rest will be quieter than the music.";
	}
}

char const *options_help(struct options_state const *state)
{
	struct options_values const *values = &state->values;

	switch (state->page)
	{
	case _options_page_options:
		return options_descriptions[state->row];
	case _options_page_advanced:
		switch (state->row)
		{
		case _options_row_invert:
			return values->invert ? "The Y-axis of your thumbstick will reverse, so that pushing up makes you look down, and vice versa." :
				"Your thumbstick will use the default settings: press up to look up and down to look down.";
		case _options_row_sensitivity:
			return sensitivity_helps[values->sensitivity - OPTIONS_SENSITIVITY_LEAST];
		case _options_row_vibration:
			return values->vibration ? "Every hit you take will be accompanied by a pleasant vibrating sensation in your hands." :
				"Your controller will remain inert, with none of that silly vibrating to distract you.";
		case _options_row_flight:
			return values->flight ? "Your controller will act as a flight control stick when piloting any flying vehicles you might find." :
				"Your controller will keep the default behavior when piloting any flying vehicles you might encounter.";
		case _options_row_autocenter:
			return values->autocenter ? "Your view will automatically center itself when you move." :
				"Your viewpoint will stay the same until you change it, even when you're moving.";
		default:
			return values->crouch_toggles ? "Press the button once to crouch, and once more to stand up again." :
				"You will be crouched for as long as you hold the button.";
		}
	case _options_page_sound:
		return sound_help(values, state->row);
	case _options_page_revert:
		return "All progress since the\nlast checkpoint will\nbe lost.";
	case _options_page_layout:
		return state->waiting ? "Press the button you want. The\ntwo actions trade places." :
			state->asked ? "Press X once more, and this\nlayout is gone." :
			state->row == _options_row_rename ? "Give this layout another name." :
			state->row == _options_row_save ? "Keep this layout. It joins the\nothers under BUTTON SETTINGS." :
			"Press A to choose another\nbutton for this action.";
	case _options_page_video:
		if (options_row_at(state, state->row) == _options_row_counter_everywhere)
			return values->counter_everywhere ? "The FPS counter will also be\nshown in cutscenes and menus." : "The FPS counter will only be\nshown while you play.";
		/* (what it costs is said where it is off, too: there it is decided) */
		if (options_row_at(state, state->row) == _options_row_smoothing)
			return values->edges_smoothed ? "Edges get smoothed.\nImpacts performance but\nlooks better." : "Edges will not be smoothed.\nImproves FPS.";
		return !values->counter_shown ? "The FPS counter will be hidden." :
			values->counter_everywhere ? "The FPS counter will be shown\nwhile you play, in cutscenes\nand in the menus." : "The FPS counter will be shown\nwhile you play.";
	}
	return "";
}
