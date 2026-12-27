/*
LOCAL_GAME_MENU.C

Halo 360 FPS: FIGHT BOTS, the first item of the Xbox menus' MULTIPLAYER screen
(above COOPERATIVE PLAY): a multiplayer game on one console, one player
against computer players (bots, game/source/bots/bots.c), with no network game.
It leads, as SPLIT SCREEN does, to the game's own map screen and gametype
screen, then to SELECT BOTS (bots_page.c), where A starts the game. Until
2026-12-26 its name was LOCAL GAME (DEMO), and its picture SPLIT SCREEN's.

It is made when ui.map's tags load with the Xbox's own menus (the console's;
menu_tags.c calls local_game_menu_loaded), from the map's own widgets: the
item is a copy of SPLIT SCREEN's, the map and the gametype screen are copies
of the split screen's wrappers, with our words and functions, added to the tag
table after the map's (which keeps every index). The MULTIPLAYER list gets the
item at the top, where the Xbox's QUICK START was (the map lifts its four items
by a row for its absence: they go back down, EDIT GAMETYPES and the blue line
above it with them), and its description, which the list's game data function
(the Xbox's picks by the focused row) now picks with the new row counted: the
item shows a picture and words of its own. Nothing else of the map changes but
what SPLIT SCREEN's own step needs (split_bots_menu.c). Everything made is let
go, and the table put back, when the map's tags go.

A game: the map and gametype are chosen by the game's own functions ("mp
level select", "mp profile set for game": the latter run by our function on
the gametype screen, which then gives the bots' page its rows, bots_page_set),
which keep them in player_ui; A on the bots' page sets the gametype, names the
map and starts it as the campaign's levels start (a local game, no network:
main.c's create_local_players then adds the bots, local_game_menu_bots, the
friendly ones first, and game_engine.c's game_engine_player_added gives their
teams, local_game_menu_bot_friendly). In a team game the friendly bots join the
player's team and the enemy bots the other one; in a game without teams (free
for all) the one row's bots play, each against everyone (as enemy bots). A game
has 16 players at most (the Xbox's), so at most 15 bots.

Not when the PC version's menus are used (they have no SPLIT SCREEN): those
build their own tags (menu_tags.c).
*/

#include "cseries.h"
#include "game/game.h"
#include "game/game_engine.h"
#include "input/input.h"
#include "interface/player_ui.h"
#include "main/main.h"

#include "interface/ui_widget_event_handler_functions.h"

#include "bots.h"
#include "bots_page.h"
#include "gameplay/game_modes.h"
#include "online/internet_games_menu.h"
#include "local_game_menu.h"
#include "local_game_skill.h"
#include "menus/menu_made_tags.h"
#include "menus/options_draw.h"
#include "split_bots_menu.h"

#include <string.h>

/* the platform layer's */
void platform_log(char const *format, ...);

/* ---------- constants */

/* the rows at first (2026-12-06: five with the player against six;
without teams the same eleven) */
#define DEFAULT_FRIENDLY_BOTS 5
#define DEFAULT_ENEMY_BOTS 6
#define DEFAULT_BOTS (DEFAULT_FRIENDLY_BOTS + DEFAULT_ENEMY_BOTS)
/* the players of such a game who are not bots: the one player (the menu
sets controller 0's) */
#define LOCAL_GAME_HUMANS 1
/* the MULTIPLAYER list's rows: the Xbox's lift (its items' offsets, for the
QUICK START it has not got) */
#define MULTIPLAYER_ROW 33
/* SPLIT SCREEN among the Xbox's own descriptions */
#define SPLIT_SCREEN_DESCRIPTION 1

#define MULTIPLAYER "ui\\shell\\main_menu\\multiplayer_type_select\\"
static char const *const multiplayer_screen_name = MULTIPLAYER "multiplayer_type_select_screen";
static char const *const multiplayer_list_name = MULTIPLAYER "multiplayer_type_select_list";
static char const *const coop_item_name = MULTIPLAYER "multiplayer_type_coop_item";
static char const *const split_item_name = MULTIPLAYER "multiplayer_type_split_item";
static char const *const picture_name = MULTIPLAYER "multiplayer_options_pic";
static char const *const descriptions_name = MULTIPLAYER "multiplayer_option_descriptions";
static char const *const blueline_name = "ui\\shell\\main_menu\\blueline";
static char const *const map_wrapper_name = MULTIPLAYER "split_screen\\splitscreen_map_select_wrapper";
static char const *const gametype_wrapper_name = MULTIPLAYER "split_screen\\gametype_select_screen_wrapper";

/* the tags made: their order in the tag table after the map's */
enum
{
	_tag_item = 0,
	_tag_map_wrapper,
	_tag_gametype_wrapper,
	NUMBER_OF_TAGS
};

static char const *const tag_names[NUMBER_OF_TAGS] =
{
	"multiplayer_type_local_item", "map_select_wrapper", "gametype_select_wrapper",
};

/* ---------- globals */

static struct
{
	/* the tags made, and the MULTIPLAYER list */
	struct made_tags made;
	long multiplayer_list;
	/* our item's words among the descriptions', and SPLIT SCREEN's, which has
	bots now */
	short description, split_description;
	/* the description's picture: the widget, and the map's bitmaps in it,
	which are left out while our item shows its own */
	long picture, picture_bitmaps;
	boolean own_picture;
	boolean loaded;
} local_game_tags;

static long most_bots(char const *map_name);

/* the page of bots as FIGHT BOTS has it; its rows are kept from one visit to
the next */
static struct bots_page_way way =
{
	"FIGHT BOTS", FALSE, most_bots, LOCAL_GAME_FUNCTION_START, NONE, DEFAULT_FRIENDLY_BOTS, DEFAULT_ENEMY_BOTS, DEFAULT_BOTS
};

/* a game started from the menu, since the main menu last loaded */
static struct
{
	boolean started;
	long friendly;
	long enemy;
	short skill;
} game;

/* ---------- private code: the widgets */

/* one of the split screen's two wrappers, its A running and opening ours */
static struct ui_widget_definition *wrapper_make(char const *name, long function, long opens)
{
	long tag = made_tags_widget_named(&local_game_tags.made, name);
	struct ui_widget_definition const *model = made_tags_widget_get(tag);
	struct ui_widget_definition *widget = made_tags_widget_copy(&local_game_tags.made, tag);

	return widget && made_tags_handlers_set(&local_game_tags.made, widget,
		model->event_handlers.count ? model->event_handlers.address : NULL, function, opens) ? widget : NULL;
}

/* the widgets of ours (NULL where one failed): the item, and the map and the
gametype screen it leads to */
static void build_widgets(void **definitions)
{
	struct made_tags *made = &local_game_tags.made;
	long split_item = made_tags_widget_named(made, split_item_name);
	long coop_item = made_tags_widget_named(made, coop_item_name);
	struct ui_widget_definition *item;
	struct ui_widget_definition const *model;
	short text;

	if (made->failed)
		return;
	/* (A on the map screen chooses the map and opens the gametypes; there it
	chooses the gametype, through gametype_chosen, and opens the bots) */
	definitions[_tag_map_wrapper] = wrapper_make(map_wrapper_name, _function_mp_level_select, made->tags[_tag_gametype_wrapper]);
	definitions[_tag_gametype_wrapper] = wrapper_make(gametype_wrapper_name, LOCAL_GAME_FUNCTION_GAMETYPE_CHOSEN, bots_page_widget());
	/* the item: SPLIT SCREEN's, its text the Xbox's list's sixth (after EDIT
	GAMETYPES), with the top row's background (COOPERATIVE PLAY's, which takes
	the middle rows' instead) */
	model = made_tags_widget_get(split_item);
	text = made_tags_string_append(made, model->text_label_string_list.index, "FIGHT BOTS");
	item = made_tags_widget_copy(made, split_item);
	if (!item || text == NONE)
		return;
	item->string_list_index = text;
	item->background_bitmap = made_tags_widget_get(coop_item)->background_bitmap;
	item->bounds = made_tags_widget_get(coop_item)->bounds;
	made_tags_data_function_set(made, item, NONE);
	if (made_tags_handlers_set(made, item, model->event_handlers.count ? model->event_handlers.address : NULL,
		LOCAL_GAME_FUNCTION_BEGIN, made->tags[_tag_map_wrapper]))
		definitions[_tag_item] = item;
}

/* the MULTIPLAYER screen: the item at the top of its list, in the row the
map left for QUICK START; the others, and the blue line above EDIT
GAMETYPES, one row lower; the description picked with the new
row counted, its text the descriptions' fifth */
static boolean multiplayer_screen_patch(void)
{
	struct made_tags *made = &local_game_tags.made;
	long screen_tag = made_tags_widget_named(made, multiplayer_screen_name);
	long list_tag = made_tags_widget_named(made, multiplayer_list_name);
	long coop_tag = made_tags_widget_named(made, coop_item_name);
	long split_tag = made_tags_widget_named(made, split_item_name);
	long blueline_tag = made_tags_widget_named(made, blueline_name);
	long picture_tag = made_tags_widget_named(made, picture_name);
	long descriptions_tag = tag_loaded(UNICODE_STRING_LIST_TAG, descriptions_name);
	struct ui_widget_definition *screen, *list, *coop, *picture;
	struct ui_widget_child_reference *children, *grown;
	long count, index;

	if (made->failed || descriptions_tag == NONE)
		return FALSE;
	screen = made_tags_widget_get(screen_tag);
	list = made_tags_widget_get(list_tag);
	coop = made_tags_widget_get(coop_tag);
	picture = made_tags_widget_get(picture_tag);
	children = list->child_widgets.address;
	count = list->child_widgets.count;
	/* (the Xbox's: COOPERATIVE PLAY first, with the description's function) */
	if (count < 1 || children[0].widget_tag.index != coop_tag || list->game_data_inputs.count != 1)
	{
		platform_log("local game menu: the MULTIPLAYER list is not the Xbox's");
		return FALSE;
	}
	local_game_tags.description = made_tags_string_append(made, descriptions_tag,
		"Play a multiplayer game on your\r\nown, with bots on your team\r\nand against it.");
	local_game_tags.split_description = made_tags_string_append(made, descriptions_tag,
		"Pit up to four people against\r\neach other on one TV, with or\r\nwithout bots.");
	grown = made_tags_allocate(made, (count + 1) * sizeof(*grown));
	if (local_game_tags.description == NONE || local_game_tags.split_description == NONE || !grown || made->failed)
		return FALSE;
	/* (where COOPERATIVE PLAY was: its bounds and offset) */
	grown[0] = children[0];
	grown[0].name[0] = 0;
	made_tags_reference(&grown[0].widget_tag, UI_WIDGET_DEFINITION_TAG, made->tags[_tag_item]);
	for (index = 0; index < count; index++)
	{
		grown[index + 1] = children[index];
		grown[index + 1].vertical_offset = (short)(children[index].vertical_offset + MULTIPLAYER_ROW);
	}
	list->child_widgets.address = grown;
	list->child_widgets.count = count + 1;
	((struct ui_widget_game_data_input_reference *)list->game_data_inputs.address)->function =
		LOCAL_GAME_GAME_DATA_DESCRIPTION;
	/* (the top row's background is the new item's; COOPERATIVE PLAY takes
	SPLIT SCREEN's) */
	coop->background_bitmap = made_tags_widget_get(split_tag)->background_bitmap;
	/* (the blue line above EDIT GAMETYPES moves down with the rows) */
	children = screen->child_widgets.address;
	for (index = 0; index < screen->child_widgets.count; index++)
	{
		if (children[index].widget_tag.index == blueline_tag)
			children[index].vertical_offset = (short)(children[index].vertical_offset + MULTIPLAYER_ROW);
	}
	local_game_tags.multiplayer_list = list_tag;
	local_game_tags.picture = picture_tag;
	local_game_tags.picture_bitmaps = picture->background_bitmap.index;
	made_tags_data_function_set(made, picture, LOCAL_GAME_GAME_DATA_PICTURE);
	return TRUE;
}

static boolean our_widget(long tag_index)
{
	return local_game_tags.loaded && made_tags_have(&local_game_tags.made, tag_index);
}

/* ---------- private code: what they do */

/* the bots the chosen map takes besides the player */
static long most_bots(char const *map_name)
{
	return bots_page_map_players(map_name) - LOCAL_GAME_HUMANS;
}

/* A on the gametype screen: the game's own "mp profile set for game", then
the bots' page for that gametype */
static boolean gametype_chosen(struct widget_instance *widget, struct event_record *event, boolean *widget_deleted)
{
	boolean result = ui_widget_event_handler_function_invoke(widget, event, _function_mp_profile_set_for_game,
		widget_deleted);

	if (result)
		bots_page_set(&way);
	return result;
}

/* the gametype's rules beside the Xbox's own ("INFECTION", "HARDCORE CTF": game_modes.c), for the log */
static void local_game_rules(struct game_variant const *variant, struct game_variant_options const *options,
	char *text, long size)
{
	wchar_t const *name = options ? game_modes_variant_kind_name(variant, options) : NULL;
	long index;

	if (!name)
		name = L"the Xbox's own";
	for (index = 0; index < size - 1 && name[index]; index++)
		text[index] = (char)name[index];
	text[index] = 0;
}

/* A on the bots' page: the gametype chosen, the map chosen, played as a
local game with the bots */
static boolean local_game_start(struct widget_instance *list, short controller)
{
	struct game_variant variant;
	struct game_variant_options const *options = player_ui_get_game_variant_options();
	char const *map_name = main_get_multiplayer_map_name();
	char rules[32];

	if (!player_ui_game_variant_specified(&variant) || !map_name || !map_name[0])
	{
		platform_log("local game menu: no %s chosen", map_name && map_name[0] ? "gametype" : "map");
		return FALSE;
	}
	/* (with teams the rows are friendly and enemy; without, the one row's
	bots are each against everyone, as enemy ones) */
	bots_page_answer(list, &game.friendly, &game.enemy, &game.skill);
	game.started = TRUE;
	local_game_rules(&variant, options, rules, sizeof(rules));
	platform_log("local game menu: %s, gametype %ld (%s), %ld friendly and %ld enemy bots, skill %s, "
		"controller %d, at most %ld bots, rules: %s",
		map_name, variant.game_engine_index, variant.universal_variant.teams ? "teams" : "free for all",
		game.friendly, game.enemy, local_game_skill_names[game.skill], controller, most_bots(map_name), rules);

	game_set_game_variant(&variant);
	if (options)
		game_set_game_variant_options(options);
	if (controller >= 0 && controller < MAXIMUM_GAMEPADS)
		player_ui_set_single_player_local_player_controller(0, controller);
	main_set_map_name(map_name);
	/* (no campaign checkpoint is loaded into it) */
	main_disallow_persistent_storage();
	game_connection_set(_game_connection_local);
	main_menu_switch_to_single_player();
	return TRUE;
}

/* the MULTIPLAYER list's description: the Xbox's picks the picture and the
text by the focused row; the new first row has a picture and a text of its
own, the others theirs one row up (but INTERNET GAMES's,
internet_games_menu.c, and SPLIT SCREEN's text) */
static void multiplayer_description(struct widget_instance *list)
{
	struct widget_instance *description = list->parameters.list.extended_description;
	struct widget_instance *child, *text;
	short index = 0;

	if (!list->focused_child || !description || !description->child || !description->child->next)
		return;
	local_game_tags.own_picture = our_widget(list->focused_child->definition_tag_index);
	text = description->child->next;
	if (internet_games_menu_item(list->focused_child))
	{
		internet_games_menu_describe(description);
		return;
	}
	if (local_game_tags.own_picture)
	{
		text->parameters.text_box.string_list_index = local_game_tags.description;
		return;
	}
	for (child = list->child; child && child != list->focused_child; child = child->next)
		index += !internet_games_menu_item(child);
	/* (the Xbox's own numbers: ours is not among them) */
	index--;
	description->child->animation.current_frame_index = index;
	text->parameters.text_box.string_list_index = index == SPLIT_SCREEN_DESCRIPTION ? local_game_tags.split_description : index;
}

/* the description's picture, as it is about to be drawn: ours in the place
of the map's while our item has the focus */
static void multiplayer_picture(struct widget_instance *picture)
{
	struct widget_instance const *widget;
	real alpha = 1.0f;

	made_tags_widget_get(picture->definition_tag_index)->background_bitmap.index =
		local_game_tags.own_picture ? NONE : local_game_tags.picture_bitmaps;
	if (!local_game_tags.own_picture)
		return;
	for (widget = picture; widget; widget = widget->parent)
		alpha *= widget->alpha_modifier;
	options_draw_fight_bots(alpha);
}

/* ---------- public code */

void local_game_menu_loaded(void)
{
	struct made_tags *made = &local_game_tags.made;
	void *definitions[NUMBER_OF_TAGS];
	long index;

	/* (a new main menu: no game started from it yet) */
	game.started = FALSE;
	if (!bots_page_loaded())
		goto failed;
	if (!made_tags_begin(made, "local game menu", "pc\\local_game\\", tag_names, NUMBER_OF_TAGS, NUMBER_OF_TAGS))
		goto failed;
	memset(definitions, 0, sizeof(definitions));
	build_widgets(definitions);
	for (index = 0; index < NUMBER_OF_TAGS; index++)
		made_tags_define(made, index, definitions[index]);
	if (!made_tags_complete(made) || !multiplayer_screen_patch() || made->failed)
		goto failed;
	local_game_tags.loaded = TRUE;
	platform_log("local game menu: FIGHT BOTS added to the MULTIPLAYER screen (%ld tags after the map's %ld)",
		(long)NUMBER_OF_TAGS, made->original_count);
	split_bots_menu_loaded();
	options_draw_bots_begin();
	return;

failed:
	/* (nothing of the map's was changed before every new tag was made:
	multiplayer_screen_patch changes it last, and fails before changing) */
	platform_log("local game menu: not added");
	local_game_menu_unloaded();
}

/* (the last made first: each put the table back as it found it) */
void local_game_menu_unloaded(void)
{
	split_bots_menu_unloaded();
	made_tags_release(&local_game_tags.made);
	memset(&local_game_tags, 0, sizeof(local_game_tags));
	bots_page_unloaded();
}

boolean local_game_menu_event(struct widget_instance *widget, struct event_record *event,
	unsigned short function_index, boolean *widget_deleted, boolean *result)
{
	if (bots_page_event(widget, event, function_index, widget_deleted, result) ||
		split_bots_menu_event(widget, event, function_index, widget_deleted, result))
	{
		return TRUE;
	}
	if (function_index != LOCAL_GAME_FUNCTION_BEGIN && function_index != LOCAL_GAME_FUNCTION_GAMETYPE_CHOSEN &&
		function_index != LOCAL_GAME_FUNCTION_START)
	{
		return FALSE;
	}
	*result = FALSE;
	if (!widget || !local_game_tags.loaded)
		return TRUE;
	switch (function_index)
	{
	case LOCAL_GAME_FUNCTION_BEGIN:
		/* (no gametype kept from an earlier screen: the gametype screen
		chooses it) */
		if (event && event->controller_index >= 0 && event->controller_index < MAXIMUM_GAMEPADS)
			player_ui_set_single_player_local_player_controller(0, event->controller_index);
		*result = our_widget(widget->definition_tag_index);
		break;
	case LOCAL_GAME_FUNCTION_GAMETYPE_CHOSEN:
		if (our_widget(widget->definition_tag_index))
			*result = gametype_chosen(widget, event, widget_deleted);
		break;
	case LOCAL_GAME_FUNCTION_START:
		/* (the widget is the bots' page's list) */
		*result = local_game_start(widget, event ? event->controller_index : NONE);
		break;
	}
	return TRUE;
}

boolean local_game_menu_game_data(struct widget_instance *widget, unsigned short function_index)
{
	if (bots_page_game_data(widget, function_index))
		return TRUE;
	if (function_index != LOCAL_GAME_GAME_DATA_DESCRIPTION && function_index != LOCAL_GAME_GAME_DATA_PICTURE)
		return FALSE;
	if (widget && local_game_tags.loaded)
	{
		if (function_index == LOCAL_GAME_GAME_DATA_DESCRIPTION && widget->definition_tag_index == local_game_tags.multiplayer_list)
			multiplayer_description(widget);
		if (function_index == LOCAL_GAME_GAME_DATA_PICTURE && widget->definition_tag_index == local_game_tags.picture)
			multiplayer_picture(widget);
	}
	return TRUE;
}

boolean local_game_menu_bots(long *friendly, long *enemy)
{
	if (!game.started)
		return FALSE;
	*friendly = game.friendly;
	*enemy = game.enemy;
	return TRUE;
}

short local_game_menu_bot_skill(void)
{
	return game.started ? game.skill : NONE;
}

long local_game_menu_bot_friendly(long machine_index)
{
	if (!game.started || !bots_machine_is_bot(machine_index))
		return NONE;
	return machine_index - BOTS_FIRST_MACHINE < game.friendly ? 1 : 0;
}
