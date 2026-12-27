/*
BOTS_PAGE.C

Halo 360 FPS: SELECT BOTS, the page of the Xbox menus on which the bots of a
match are chosen (bots_page.h; game/source/bots/bots.c has the bots). Rows in
the gametype editor's look: in a gametype with teams two rows of bots, in any
other one (BOTS), and under them BOT SKILL, one level for all of them
(2026-12-14; local_game_skill.c). Left and right change a row. Together the
rows take at most what the map takes beside its people (the way's own count):
raising a row past what is left lowers the other one, and a row past the count
goes round, as the game's spinners do at their ends.

Two ways lead here (struct bots_page_way), and the page is the one whose
gametype was chosen last: its rows' names, its help, what A does. Until
2026-12-26 it was a part of local_game_menu.c, for LOCAL GAME (DEMO) alone.

It is made when ui.map's tags load with the Xbox's own menus, from the map's
own widgets: the Slayer editor's screen, list, row, label, spinner and help
text, each copied, with our words and functions, added to the tag table after
the map's (which keeps every index). Nothing of the map's own is changed here.
*/

#include "cseries.h"
#include "game/game.h"
#include "game/game_engine.h"
#include "interface/player_ui.h"
#include "main/main.h"

#include "bots.h"
#include "bots_page.h"
#include "other_maps/custom_edition_maps.h"
#include "local_game_skill.h"
#include "menus/menu_made_tags.h"
#include "menus/options_draw.h"

#include <string.h>

/* the platform layer's */
void platform_log(char const *format, ...);

/* ---------- constants */

enum
{
	_widget_type_spinner_list = 2
};

/* the rows' numbers: 0 to 15 (16 players at most, the Xbox's) */
#define BOT_ROW_VALUES (BOTS_MAXIMUM + 1)
/* the rows made: the first team's (or BOTS), the second's, BOT SKILL; a
gametype without teams shows no second one */
#define NUMBER_OF_ROWS 3
/* the pixels the skill's spinner is wider than KILLS TO WIN's two digits,
to each side ("LEGENDARY") */
#define SKILL_SPINNER_WIDER 55
/* a map whose player count is not known: the game's 16 */
#define UNKNOWN_MAP_MAXIMUM_PLAYERS 16
/* the labels' strings */
enum
{
	_label_friendly = 0,
	_label_enemy,
	_label_red,
	_label_blue,
	_label_bots,
	_label_skill,
	NUMBER_OF_LABELS
};
/* the help's strings (the skill's: one a level from the last) */
enum
{
	_help_own_teams = 0,
	_help_own_alone,
	_help_colour_teams,
	_help_colour_alone,
	_help_skill,
	NUMBER_OF_HELP_TEXTS = _help_skill + NUMBER_OF_BOTS_SKILLS
};

#define EDITOR "ui\\shell\\main_menu\\settings_select\\multiplayer_setup\\playlist_edit\\"
#define SLAYER_EDIT EDITOR "slayer_edit\\"
static char const *const options_screen_name = SLAYER_EDIT "slayer_options_screen";
static char const *const options_title_name = EDITOR "game_type_select\\header_rules";
static char const *const options_menu_name = SLAYER_EDIT "slayer_options_menu";
static char const *const options_row_name = SLAYER_EDIT "op_kills_to_win";
static char const *const options_label_name = SLAYER_EDIT "kills_to_win_label";
static char const *const options_spinner_name = SLAYER_EDIT "kills_to_win_spinner";
static char const *const options_help_name = SLAYER_EDIT "slayer_options_help";
/* the screen's children there: its headline, its list, the keys at the foot */
enum { EDITOR_TITLE, EDITOR_LIST, EDITOR_KEYS, EDITOR_CHILDREN };

/* the tags made: their order in the tag table after the map's */
enum
{
	_tag_screen = 0,
	_tag_title,
	_tag_menu,
	_tag_first_row,
	_tag_second_row,
	_tag_skill_row,
	_tag_first_label,
	_tag_second_label,
	_tag_skill_label,
	_tag_spinner,
	_tag_skill_spinner,
	_tag_help,
	_tag_labels_text,
	_tag_numbers_text,
	_tag_skills_text,
	_tag_help_text,
	NUMBER_OF_TAGS
};

static char const *const tag_names[NUMBER_OF_TAGS] =
{
	"screen", "title", "menu", "op_first_team", "op_second_team", "op_bot_skill", "first_team_label", "second_team_label",
	"bot_skill_label", "spinner", "bot_skill_spinner", "help", "labels", "numbers", "bot_skills", "help_text",
};

/* the list's handlers */
enum { HANDLER_CREATED, HANDLER_A, HANDLER_START, NUMBER_OF_HANDLERS };

/* ---------- globals */

static struct
{
	struct made_tags made;
	boolean loaded;
} tags;

static struct
{
	/* the way whose page it is; the skill, kept from one visit to the next */
	struct bots_page_way *way;
	short skill;
	boolean skill_set;
	/* the page open now: its gametype has teams (two rows), the bots the map
	takes, and the rows as last seen (rows_update) */
	boolean rows_ready;
	boolean teams;
	long most;
	long last[2];
} page;

/* ---------- private code: the widgets */

/* the screen: the editor's with a headline of ours (its own is a picture that
says STEP 2: SET GAME RULES), our list, its keys, and our help */
static boolean screen_make(struct ui_widget_definition *screen, struct ui_widget_definition *title)
{
	struct ui_widget_child_reference const *model;
	struct ui_widget_child_reference *children;

	if (!screen || !title || screen->child_widgets.count != EDITOR_CHILDREN)
		return FALSE;
	children = made_tags_allocate(&tags.made, (EDITOR_CHILDREN + 1) * sizeof(*children));
	if (!children)
		return FALSE;
	model = screen->child_widgets.address;
	memcpy(children, model, EDITOR_CHILDREN * sizeof(*children));
	made_tags_reference(&children[EDITOR_TITLE].widget_tag, UI_WIDGET_DEFINITION_TAG, tags.made.tags[_tag_title]);
	children[EDITOR_TITLE].name[0] = 0;
	made_tags_reference(&children[EDITOR_LIST].widget_tag, UI_WIDGET_DEFINITION_TAG, tags.made.tags[_tag_menu]);
	children[EDITOR_LIST].name[0] = 0;
	children[EDITOR_CHILDREN] = model[EDITOR_LIST];
	children[EDITOR_CHILDREN].name[0] = 0;
	made_tags_reference(&children[EDITOR_CHILDREN].widget_tag, UI_WIDGET_DEFINITION_TAG, tags.made.tags[_tag_help]);
	screen->child_widgets.count = EDITOR_CHILDREN + 1;
	screen->child_widgets.address = children;
	screen->event_handlers.count = 0;
	screen->event_handlers.address = NULL;
	title->background_bitmap.index = NONE;
	made_tags_data_function_set(&tags.made, title, BOTS_PAGE_GAME_DATA_TITLE);
	return TRUE;
}

/* its list: made, it shows the rows' numbers; each frame it keeps them within
the map's count (rows_update); A and START are the way's (bots_page_set); no
help of the editor's (whose text it picks by row) */
static boolean list_make(struct ui_widget_definition *list)
{
	struct ui_widget_event_handler_reference *handlers = made_tags_allocate(&tags.made, NUMBER_OF_HANDLERS * sizeof(*handlers));
	struct ui_widget_event_handler_reference const *model;
	struct ui_widget_child_reference const *model_rows;
	short offsets[NUMBER_OF_ROWS];
	long index;

	if (!list || !handlers || list->event_handlers.count < 2 || list->child_widgets.count < NUMBER_OF_ROWS)
		return FALSE;
	model = list->event_handlers.address;
	model_rows = list->child_widgets.address;
	/* (created, then A and START: the editor's own, which save its rows and
	go back) */
	handlers[HANDLER_CREATED] = model[0];
	handlers[HANDLER_CREATED].flags = FLAG(_menu_handler_run_function_bit);
	handlers[HANDLER_CREATED].function = BOTS_PAGE_FUNCTION_OPENED;
	for (index = HANDLER_A; index <= HANDLER_START; index++)
	{
		handlers[index] = model[1];
		handlers[index].event_type = index == HANDLER_A ? _menu_event_a : _menu_event_start;
	}
	list->event_handlers.count = NUMBER_OF_HANDLERS;
	list->event_handlers.address = handlers;
	made_tags_data_function_set(&tags.made, list, BOTS_PAGE_GAME_DATA_ROWS);
	made_tags_reference(&list->extended_description_widget, UI_WIDGET_DEFINITION_TAG, NONE);
	/* (the editor's first rows' places) */
	for (index = 0; index < NUMBER_OF_ROWS; index++)
		offsets[index] = model_rows[index].vertical_offset;
	return made_tags_children_set(&tags.made, list, &tags.made.tags[_tag_first_row], offsets, NUMBER_OF_ROWS);
}

/* a row: KILLS TO WIN's, a label and a spinner */
static boolean row_make(struct ui_widget_definition *row, struct ui_widget_definition *label, long index)
{
	boolean skill = _tag_first_row + index == _tag_skill_row;
	struct ui_widget_child_reference *children = made_tags_allocate(&tags.made, 2 * sizeof(*children));

	if (!row || !label || !children || row->child_widgets.count != 2)
		return FALSE;
	memcpy(children, row->child_widgets.address, 2 * sizeof(*children));
	children[0].name[0] = 0;
	children[1].name[0] = 0;
	made_tags_reference(&children[0].widget_tag, UI_WIDGET_DEFINITION_TAG, tags.made.tags[_tag_first_label + index]);
	made_tags_reference(&children[1].widget_tag, UI_WIDGET_DEFINITION_TAG, tags.made.tags[skill ? _tag_skill_spinner : _tag_spinner]);
	/* (its middle under the numbers') */
	if (skill)
		children[1].horizontal_offset -= SKILL_SPINNER_WIDER;
	row->child_widgets.address = children;
	made_tags_reference(&label->text_label_string_list, UNICODE_STRING_LIST_TAG, tags.made.tags[_tag_labels_text]);
	label->string_list_index = skill ? _label_skill : _label_bots;
	return TRUE;
}

/* a widget of text or numbers with a list of ours */
static boolean text_make(struct ui_widget_definition *widget, long text)
{
	if (!widget)
		return FALSE;
	made_tags_reference(&widget->text_label_string_list, UNICODE_STRING_LIST_TAG, tags.made.tags[text]);
	widget->string_list_index = 0;
	made_tags_data_function_set(&tags.made, widget, NONE);
	return TRUE;
}

/* the page's widgets, each a copy of the map's (NULL where one failed) */
static void widgets_make(void **definitions)
{
	static char const *const *const models[_tag_labels_text] =
	{
		&options_screen_name, &options_title_name, &options_menu_name, &options_row_name, &options_row_name, &options_row_name,
		&options_label_name, &options_label_name, &options_label_name, &options_spinner_name, &options_spinner_name, &options_help_name
	};
	struct ui_widget_definition *widgets[_tag_labels_text];
	boolean made = TRUE;
	long index;

	for (index = 0; index < _tag_labels_text; index++)
		widgets[index] = made_tags_widget_copy(&tags.made, made_tags_widget_named(&tags.made, *models[index]));
	if (tags.made.failed)
		return;
	made = screen_make(widgets[_tag_screen], widgets[_tag_title]) && list_make(widgets[_tag_menu]);
	for (index = 0; made && index < NUMBER_OF_ROWS; index++)
		made = row_make(widgets[_tag_first_row + index], widgets[_tag_first_label + index], index);
	/* (the numbers' spinner, 0 to 15; the skill's: the levels' names, wider to
	the right, for the row's child is that much further left; the help) */
	made = made && text_make(widgets[_tag_spinner], _tag_numbers_text) && text_make(widgets[_tag_skill_spinner], _tag_skills_text) &&
		text_make(widgets[_tag_help], _tag_help_text);
	if (!made)
		return;
	widgets[_tag_skill_spinner]->bounds.x1 += 2 * SKILL_SPINNER_WIDER;
	widgets[_tag_skill_spinner]->list_footer_bounds.x0 += 2 * SKILL_SPINNER_WIDER;
	widgets[_tag_skill_spinner]->list_footer_bounds.x1 += 2 * SKILL_SPINNER_WIDER;
	for (index = 0; index < _tag_labels_text; index++)
		definitions[index] = widgets[index];
}

static void texts_make(void **definitions)
{
	static char const *const numbers[BOT_ROW_VALUES] =
	{
		"0", "1", "2", "3", "4", "5", "6", "7", "8", "9", "10", "11", "12", "13", "14", "15",
	};
	/* (in the order of the _label numbers) */
	static char const *const labels[NUMBER_OF_LABELS] =
	{
		"FRIENDLY BOTS:", "ENEMY BOTS:", "RED BOTS:", "BLUE BOTS:", "BOTS:", "BOT SKILL:"
	};
	/* (in the order of the _help numbers; three lines at most: the box shows
	no fourth) */
	char const *help[NUMBER_OF_HELP_TEXTS] =
	{
		"Computer players on your team and the other one,\r\n"
		"as many as the map's players allow, less you.\r\n"
		"One row past that lowers the other. A starts.",
		"Computer players, each against everyone.\r\n"
		"As many as the map's players allow, less you.\r\n"
		"A starts the game.",
		"Computer players for each team, beside those\r\n"
		"of you who have joined. You choose your own\r\n"
		"teams next. 0 and 0 plays without them.",
		"Computer players, each against everyone,\r\n"
		"beside those of you who have joined.\r\n"
		"0 plays without them.",
	};

	memcpy(&help[_help_skill], local_game_skill_help, sizeof(local_game_skill_help));
	definitions[_tag_labels_text] = made_tags_strings(&tags.made, labels, NUMBEROF(labels));
	definitions[_tag_numbers_text] = made_tags_strings(&tags.made, numbers, NUMBEROF(numbers));
	definitions[_tag_skills_text] = made_tags_strings(&tags.made, local_game_skill_names, NUMBER_OF_BOTS_SKILLS);
	definitions[_tag_help_text] = made_tags_strings(&tags.made, help, NUMBEROF(help));
}

static boolean our_widget(struct widget_instance const *widget, long tag)
{
	return widget && tags.loaded && widget->definition_tag_index == tags.made.tags[tag];
}

/* ---------- private code: the maps */

/* the Xbox's multiplayer maps' players, as their descriptions in ui.map
(ui\shell\strings\mp_map_ui_descriptions's last lines, "2-8 players") say:
the most */
static struct
{
	char const *name;
	long maximum_players;
} const map_players[] =
{
	{ "beavercreek", 8 }, /* Battle Creek, 2-8 */
	{ "sidewinder", 16 }, /* 4-16 */
	{ "damnation", 8 }, /* 4-8 */
	{ "ratrace", 6 }, /* Rat Race, 2-6 */
	{ "prisoner", 8 }, /* 2-8 */
	{ "hangemhigh", 16 }, /* Hang 'Em High, 4-16 */
	{ "chillout", 8 }, /* Chill Out, 2-8 */
	{ "carousel", 8 }, /* Derelict, 4-8 */
	{ "boardingaction", 16 }, /* Boarding Action, 4-16 */
	{ "bloodgulch", 16 }, /* Blood Gulch, 4-16 */
	{ "wizard", 8 }, /* 2-8 */
	{ "putput", 6 }, /* Chiron TL34, 2-6 */
	{ "longest", 8 }, /* 2-8 */
};

/* the most of "N-M players" in a description (a Custom Edition map's
<name>.txt, written as the Xbox's are), else NONE */
static long description_maximum_players(wchar_t const *text)
{
	static char const players[] = " players";
	long index;

	/* (a digit, '-', the most's digits, " players") */
	for (index = 1; text && text[index]; index++)
	{
		long most = 0;
		long end = index + 1;
		long letter;

		if (text[index] != '-' || text[index - 1] < '0' || text[index - 1] > '9' ||
			text[end] < '0' || text[end] > '9')
		{
			continue;
		}
		while (text[end] >= '0' && text[end] <= '9' && most < 1000)
			most = most * 10 + (text[end++] - '0');
		for (letter = 0; players[letter] && text[end + letter] == (wchar_t)players[letter]; letter++)
			;
		if (!players[letter])
			return most;
	}
	return NONE;
}

/* ---------- private code: the rows */

/* the spinner of a row of the list (NULL: none) */
static struct widget_instance *row_spinner(struct widget_instance *list, long row)
{
	struct widget_instance *item = list->child;
	struct widget_instance *spinner;

	while (item && row--)
		item = item->next;
	for (spinner = item ? item->child : NULL; spinner; spinner = spinner->next)
	{
		if (spinner->type == _widget_type_spinner_list)
			return spinner;
	}
	return NULL;
}

/* the rows of bots the page shows: the skill's comes after them */
static long bot_rows(void)
{
	return page.teams ? 2 : 1;
}

static long row_value(struct widget_instance *list, long row, long fallback)
{
	struct widget_instance *spinner = row_spinner(list, row);
	long value = spinner ? spinner->parameters.list.selected_index : fallback;

	return PIN(value, 0, BOTS_MAXIMUM);
}

/* the skill's row, the last: its level */
static short skill_row_value(struct widget_instance *list)
{
	struct widget_instance *spinner = row_spinner(list, bot_rows());
	short value = spinner ? spinner->parameters.list.selected_index : page.skill;

	return value < 0 || value >= NUMBER_OF_BOTS_SKILLS ? _bots_skill_normal : value;
}

static short help_text(void)
{
	return page.way->by_colour ? (page.teams ? _help_colour_teams : _help_colour_alone) : (page.teams ? _help_own_teams : _help_own_alone);
}

/* the help text: the chosen level's while the skill's row has the focus,
else the bots' */
static void help_update(struct widget_instance *list)
{
	struct widget_instance *row = list->child;
	struct widget_instance *help = list->parent ? list->parent->child : NULL;
	long index = bot_rows();

	while (row && index--)
		row = row->next;
	while (help && help->definition_tag_index != tags.made.tags[_tag_help])
		help = help->next;
	if (help)
		help->parameters.text_box.string_list_index = row && list->focused_child == row ? (short)(_help_skill + page.skill) : help_text();
}

/* the rows' numbers into the map's count: a row past the count wrapped
round (from the count, right: 0; from 0, left: the count), as the game's
spinners do at their ends; with two rows, the one that did not change
lowered to what the other leaves (the first one when both changed) */
static void rows_fit(long *values, long const *last, long count, long most)
{
	long row;

	for (row = 0; row < count; row++)
	{
		if (values[row] > most)
			values[row] = last[row] == 0 ? most : 0;
		if (values[row] < 0)
			values[row] = 0;
	}
	if (count == 2 && values[0] + values[1] > most)
	{
		if (values[1] != last[1] && values[0] == last[0])
			values[0] = most - values[1];
		else
			values[1] = most - values[0];
	}
}

static void rows_remember(long const *values)
{
	if (page.teams)
	{
		page.way->first = values[0];
		page.way->second = values[1];
	}
	else
	{
		page.way->alone = values[0];
	}
}

/* whether the chosen gametype has teams (FALSE: none chosen) */
static boolean variant_teams(void)
{
	struct game_variant variant;

	return player_ui_game_variant_specified(&variant) && variant.universal_variant.teams;
}

/* the bots that the chosen map takes, by the way's count: 0 to 15 */
static long most_bots(void)
{
	long most = page.way->most(main_get_multiplayer_map_name());

	return PIN(most, 0, BOTS_MAXIMUM);
}

/* the page's list is made: the rows as they were left, as far as the map
takes them */
static boolean page_opened(struct widget_instance *list)
{
	struct widget_instance *skill_spinner;
	long values[2];
	long count;
	long row;

	if (!page.way)
		return FALSE;
	page.most = most_bots();
	if (!page.skill_set)
	{
		page.skill = local_game_skill_kept();
		page.skill_set = TRUE;
	}
	page.teams = variant_teams();
	count = bot_rows();
	values[0] = page.teams ? page.way->first : page.way->alone;
	values[1] = page.way->second;
	for (row = 0; row < count; row++)
	{
		if (values[row] > page.most)
			values[row] = page.most;
	}
	/* (rows kept from a bigger map: split evenly, the extra one in the second) */
	if (count == 2 && values[0] + values[1] > page.most)
	{
		values[1] = (page.most + 1) / 2;
		values[0] = page.most - values[1];
	}
	for (row = 0; row < count; row++)
	{
		struct widget_instance *spinner = row_spinner(list, row);

		if (spinner)
			spinner->parameters.list.selected_index = (short)values[row];
		page.last[row] = values[row];
	}
	rows_remember(values);
	skill_spinner = row_spinner(list, count);
	if (skill_spinner)
		skill_spinner->parameters.list.selected_index = page.skill;
	page.rows_ready = TRUE;
	platform_log("bots page: %s, %s, %s, at most %ld bots (the map's %ld players): %ld and %ld, skill %s", page.way->name,
		main_get_multiplayer_map_name(), page.teams ? "teams" : "free for all", page.most, bots_page_map_players(main_get_multiplayer_map_name()),
		values[0], count == 2 ? values[1] : 0, local_game_skill_names[page.skill]);
	return TRUE;
}

/* the skill's row as it is now */
static void skill_update(struct widget_instance *list)
{
	short skill = skill_row_value(list);

	if (skill != page.skill)
	{
		page.skill = skill;
		platform_log("bots page: bot skill %s", local_game_skill_names[skill]);
	}
}

/* the bots' rows kept within the map's count, the other row lowered when
one goes past what is left */
static void rows_update(struct widget_instance *list)
{
	long count = bot_rows();
	long values[2];
	long row;
	boolean changed = FALSE;

	for (row = 0; row < count; row++)
	{
		struct widget_instance *spinner = row_spinner(list, row);

		if (!spinner)
			return;
		values[row] = spinner->parameters.list.selected_index;
	}
	rows_fit(values, page.last, count, page.most);
	for (row = 0; row < count; row++)
	{
		struct widget_instance *spinner = row_spinner(list, row);

		if (spinner->parameters.list.selected_index != values[row])
			spinner->parameters.list.selected_index = (short)values[row];
		if (values[row] != page.last[row])
			changed = TRUE;
		page.last[row] = values[row];
	}
	if (!changed)
		return;
	rows_remember(values);
	if (count == 2)
		platform_log("bots page: rows %ld %s, %ld %s (at most %ld)", values[0], page.way->by_colour ? "red" : "friendly", values[1],
			page.way->by_colour ? "blue" : "enemy", page.most);
	else
		platform_log("bots page: row %ld (at most %ld)", values[0], page.most);
}

/* ---------- public code */

long bots_page_map_players(char const *map_name)
{
	char const *name = map_name ? strrchr(map_name, '\\') : NULL;
	long maximum = NONE;
	long index;

	/* (the table's for the Xbox's maps, by the last part of the level's name;
	a Custom Edition map's description's) */
	name = name ? name + 1 : map_name;
	for (index = 0; name && index < (long)NUMBEROF(map_players); index++)
	{
		if (!strcmp(name, map_players[index].name))
			maximum = map_players[index].maximum_players;
	}
	if (maximum == NONE && map_name && map_name[0])
	{
		short display_index = custom_edition_maps_display_index(map_name);

		if (display_index != NONE)
			maximum = description_maximum_players(custom_edition_maps_description(display_index));
	}
	return maximum < 1 || maximum > UNKNOWN_MAP_MAXIMUM_PLAYERS ? UNKNOWN_MAP_MAXIMUM_PLAYERS : maximum;
}

boolean bots_page_loaded(void)
{
	void *definitions[NUMBER_OF_TAGS];
	long index;

	page.way = NULL;
	page.rows_ready = FALSE;
	if (made_tags_begin(&tags.made, "bots page", "pc\\bots_page\\", tag_names, NUMBER_OF_TAGS, _tag_labels_text))
	{
		memset(definitions, 0, sizeof(definitions));
		texts_make(definitions);
		/* (the texts first: the widgets made look at the lists that they name) */
		for (index = _tag_labels_text; index < NUMBER_OF_TAGS; index++)
			made_tags_define(&tags.made, index, definitions[index]);
		widgets_make(definitions);
		for (index = 0; index < _tag_labels_text; index++)
			made_tags_define(&tags.made, index, definitions[index]);
	}
	tags.loaded = made_tags_complete(&tags.made);
	if (!tags.loaded)
		bots_page_unloaded();
	return tags.loaded;
}

void bots_page_unloaded(void)
{
	made_tags_release(&tags.made);
	memset(&tags, 0, sizeof(tags));
}

long bots_page_widget(void)
{
	return tags.loaded ? tags.made.tags[_tag_screen] : NONE;
}

/* (the page's own definitions, which no widget uses while a gametype screen is
open) */
void bots_page_set(struct bots_page_way *way)
{
	struct ui_widget_definition *menu, *first, *second, *help;
	struct ui_widget_event_handler_reference *handlers;
	struct ui_widget_child_reference *rows;
	long index, count;

	if (!tags.loaded)
		return;
	/* (the rows are looked at again when the page's list is made) */
	page.rows_ready = FALSE;
	page.way = way;
	page.teams = variant_teams();
	count = bot_rows();
	menu = made_tags_widget_get(tags.made.tags[_tag_menu]);
	first = made_tags_widget_get(tags.made.tags[_tag_first_label]);
	second = made_tags_widget_get(tags.made.tags[_tag_second_label]);
	help = made_tags_widget_get(tags.made.tags[_tag_help]);
	rows = menu->child_widgets.address;
	made_tags_reference(&rows[1].widget_tag, UI_WIDGET_DEFINITION_TAG, tags.made.tags[_tag_second_row]);
	made_tags_reference(&rows[count].widget_tag, UI_WIDGET_DEFINITION_TAG, tags.made.tags[_tag_skill_row]);
	menu->child_widgets.count = count + 1;
	first->string_list_index = page.teams ? (way->by_colour ? _label_red : _label_friendly) : _label_bots;
	second->string_list_index = way->by_colour ? _label_blue : _label_enemy;
	help->string_list_index = help_text();
	handlers = menu->event_handlers.address;
	for (index = HANDLER_A; index <= HANDLER_START; index++)
	{
		handlers[index].flags = FLAG(_menu_handler_run_function_bit) | (way->opens != NONE ? FLAG(_menu_handler_open_widget_bit) : 0);
		handlers[index].function = way->chosen;
		made_tags_reference(&handlers[index].widget_tag, UI_WIDGET_DEFINITION_TAG, way->opens);
	}
}

void bots_page_answer(struct widget_instance *list, long *first, long *second, short *skill)
{
	long most = most_bots();

	page.teams = variant_teams();
	*first = page.teams ? row_value(list, 0, page.way->first) : 0;
	*second = page.teams ? row_value(list, 1, page.way->second) : row_value(list, 0, page.way->alone);
	/* (the rows never ask for more, rows_update; if they did, the first has
	fewer) */
	*second = MIN(*second, most);
	*first = MIN(*first, most - *second);
	if (page.teams)
	{
		page.way->first = *first;
		page.way->second = *second;
	}
	else
	{
		page.way->alone = *second;
	}
	page.skill = *skill = skill_row_value(list);
	local_game_skill_keep(page.skill);
	page.rows_ready = FALSE;
}

boolean bots_page_event(struct widget_instance *widget, struct event_record *event,
	unsigned short function_index, boolean *widget_deleted, boolean *result)
{
	if (function_index != BOTS_PAGE_FUNCTION_OPENED)
		return FALSE;
	*result = our_widget(widget, _tag_menu) && page_opened(widget);
	return TRUE;
}

boolean bots_page_game_data(struct widget_instance *widget, unsigned short function_index)
{
	if (function_index == BOTS_PAGE_GAME_DATA_TITLE)
	{
		if (our_widget(widget, _tag_title))
			options_draw_bots_title(widget->alpha_modifier * (widget->parent ? widget->parent->alpha_modifier : 1.0f));
		return TRUE;
	}
	if (function_index != BOTS_PAGE_GAME_DATA_ROWS)
		return FALSE;
	if (our_widget(widget, _tag_menu) && page.rows_ready)
	{
		rows_update(widget);
		skill_update(widget);
		help_update(widget);
	}
	return TRUE;
}
