/*
INTERNET_GAMES_MENU.C

Halo 360 FPS: INTERNET GAMES on the Xbox menus' MULTIPLAYER screen, under
SYSTEM LINK PLAY: the public games of OpenCE's players and servers, found and
joined as a system link's are (2026-12-24: "ability to join OpenCE
games").

The pages are the game's own: the players' page (PRESS A TO JOIN, the
profiles) and the page of found games, copied from ui.map as FIGHT
BOTS's are (menu_made_tags.h), so that the map's stay as they are for
SYSTEM LINK PLAY. The page of found games shows its rows, pictures and words
by the game's own function, which is given our games in the place of those on
the home network (internet_games_menu_rows). Ours are: more than nine games
(the rows move along), its messages, and its key: Y turns internet games on
and off (internet_games.h) where the map's page has CREATE GAME, for a console
hosts nothing on the internet.

A game chosen is joined through its listing's invite (game/source/platform/network/p2p.h);
its host reached, which takes some seconds, it stands among the client's
found games like one on the home network, and is joined as those are: by an A
press, posted, for what joins a game closes this page and has to run where a
press does (as OpenCE's own server browser does, menu_functions.c).

Not shown, for they cannot be joined from here: games with a password, of
another network version, co-operative ones, and those on a map that the
console has not got.
*/

#include "cseries.h"
#include "interface/ui_widget.h"
#include "interface/ui_widget_event_handler_functions.h"
#include "interface/ui_widget_game_data_input_functions.h"

#include "internet_games.h"
#include "internet_games_menu.h"
#include "menus/menu_made_tags.h"
#include "menus/options_draw.h"

#include "halo_port_limits.h"
#include "platform/network/p2p.h"

#include <stdio.h>
#include <string.h>

void platform_log(char const *format, ...);

/* ---------- constants */

#define TAG_PREFIX "pc\\internet_games\\"

/* our functions' numbers: after those of the bots' menus (bots_page.h, 0x7E00) */
enum
{
	INTERNET_GAMES_FUNCTION_OPENED = 0x7E20,
	INTERNET_GAMES_FUNCTION_CLOSED,
	INTERNET_GAMES_FUNCTION_JOIN,
	INTERNET_GAMES_FUNCTION_SWITCH,
	INTERNET_GAMES_GAME_DATA_LIST,
	INTERNET_GAMES_GAME_DATA_TITLE
};

/* the game's own (the tables of ui_widget_event_handler_functions.c and
ui_widget_game_data_input_functions.c) */
enum
{
	_function_initialize_server_list = 16,
	_function_dispose_server_list = 18,
	_game_data_server_list = 9
};

enum
{
	_menu_event_y = 3,
	_menu_event_deleted = 25,
	BUTTON_A = 0,
	SOUND_FORWARD = 2,
	SOUND_ERROR = 4
};

/* the page's rows, and the most games looked through */
#define ROWS 9
#define GAMES_MOST 64
/* the MULTIPLAYER list's rows (local_game_menu.c's), and SYSTEM LINK PLAY's
picture in its descriptions' */
#define MULTIPLAYER_ROW 33
#define SYSTEM_LINK_PICTURE 2

/* the key's second child; the details' sixth and seventh, and their lines */
#define KEY_LABEL 1
#define DETAILS_HOST 5
#define DETAILS_NUMBER 6
#define DETAILS_LINE 21
/* the units a row's words have, up to the panel beside it */
#define ROW_WIDTH 204.0f
/* and three points of them */
#define POINTS_WIDTH 15.0f
/* the text boxes' flag for words that go and come (ui_widget.c) */
#define PULSES 2

/* milliseconds: the list read again; a host not reached is given up; why, is
told so long; "none found" only after so long; and "nothing answers" */
#define READ_EVERY 200
#define JOIN_TIMEOUT 30000
#define FAILED_TIME 6000
#define LOOK_TIME 4000
#define UNREACHABLE_TIME 15000

#define SELECT "ui\\shell\\main_menu\\multiplayer_type_select\\"
#define PROFILES SELECT "connected\\4way_profile_select\\"
#define SERVERS SELECT "connected\\server_list\\"
#define PREGAME_SCREEN SELECT "connected\\pregame\\connected_pregame_screen"

/* the tags made, and the map's widgets they are copies of */
enum
{
	_tag_item = 0,
	_tag_players_screen,
	_tag_players,
	_tag_player_start,
	_tag_player_choose,
	_tag_player_chosen,
	_tag_screen,
	_tag_list,
	_tag_description,
	_tag_message,
	_tag_labels,
	_tag_key,
	_tag_key_label,
	_tag_title,
	_tag_details,
	_tag_host,
	_tag_number,
	_tag_row_8,
	_tag_row_9,
	NUMBER_OF_WIDGETS,
	_tag_messages_text = NUMBER_OF_WIDGETS,
	_tag_labels_text,
	_tag_keys_text,
	NUMBER_OF_TAGS
};

static char const *const tag_names[NUMBER_OF_TAGS] =
{
	"multiplayer_type_internet_item", "4way_start2join_screen", "4way_start2join", "qtr_screen_start2join",
	"qtr_screen_profile_select", "qtr_screen_profile_selected", "games_screen", "games_list", "games_description",
	"games_message", "games_labels", "switch_key", "switch_key_label", "games_title", "games_details", "games_host",
	"games_number", "games_row_8", "games_row_9", "messages", "labels", "keys",
};

static char const *const model_names[NUMBER_OF_WIDGETS] =
{
	SELECT "multiplayer_type_conn_item", PROFILES "4way_start2join_screen", PROFILES "4way_start2join",
	PROFILES "qtr_screen_start2join", PROFILES "qtr_screen_profile_select", PROFILES "qtr_screen_profile_selected",
	SERVERS "server_list_screen", SERVERS "server_list", SERVERS "server_list_extended_desc",
	SERVERS "looking_for_servers_text", SERVERS "mp_game_description_labels", SERVERS "create_game_key",
	SERVERS "create_game_button", SERVERS "header_found_games", SERVERS "mp_game_info", SERVERS "var_score_limit",
	SERVERS "var_score_limit_type", SERVERS "server_list_item7", SERVERS "server_list_item8",
};

/* the page's messages, in the place of its rows (its box: 240 across) */
enum
{
	_message_looking = 0,
	_message_none,
	_message_none_for_us,
	_message_no_answer,
	_message_off,
	_message_joining,
	_message_failed_answer,
	_message_failed_route,
	_message_failed_full,
	_message_failed_closed,
	_message_failed_banned,
	_message_failed_password,
	_message_failed_version,
	_message_failed_other,
	NUMBER_OF_MESSAGES
};

static char const *const messages[NUMBER_OF_MESSAGES] =
{
	"Looking for games...",
	"No games found yet.\r\n\r\nStill looking...",
	"There are games, but\r\nnone that this Xbox\r\ncan join: they have a\r\npassword, a map that is\r\nnot on the disc, or\r\nanother version of Halo.",
	"Nothing answers.\r\n\r\nIs this Xbox's network\r\nconnected to the\r\ninternet?",
	"Internet games are off.\r\n\r\nPress %y-button to turn\r\nthem on. This Xbox\r\nthen asks OpenCE's\r\nservers for games.\r\n\r\nSystem link play works\r\neither way.",
	"Joining the game...",
	"The game does not\r\nanswer.",
	"The game answers, but\r\ncannot be reached\r\nfrom here.",
	"The game is full.",
	"The game is closed.",
	"The game's host has\r\nbanned this Xbox.",
	"The game wants a\r\npassword.",
	"The game is another\r\nversion of Halo.",
	"The game could not be\r\njoined.",
};

/* (the map's, but for the last two: a listing tells no score limit, and there
are more games than rows) */
static char const *const labels[] =
{
	"Game Status:\r\nMap:\r\nGame Rules:\r\nMode:\r\nNumber of Players:\r\nHosted by:\r\nGame:",
};

static char const *const keys[] = { "=TURN ON", "=TURN OFF" };

/* the words p2p_join_progress gives a join that failed */
static struct
{
	char const *reason;
	short message;
} const failures[] =
{
	{ "no_answer", _message_failed_answer }, { "no_route", _message_failed_route }, { "full", _message_failed_full },
	{ "closed", _message_failed_closed }, { "banned", _message_failed_banned },
	{ "password", _message_failed_password }, { "version", _message_failed_version },
};

/* the maps on the Xbox's disc */
static char const *const map_names[] =
{
	"beavercreek", "sidewinder", "damnation", "ratrace", "prisoner", "hangemhigh", "chillout", "carousel",
	"boardingaction", "bloodgulch", "wizard", "putput", "longest",
};

/* ---------- structures */

/* a found game, as the client keeps it (menu_functions.c's) */
struct advertised_game
{
	byte key_id[8];
	byte key[16];
	/* XNADDR: size, flags, abEnet (the port's machine identifier), ina */
	byte xnaddr[12];
	byte nonce[8];
	unsigned long update_time;
	wchar_t game_name[16];
	long map_version;
	char map_name[0x80];
	short engine_type;
	word machine_count;
	word player_count;
	short maximum_player_count;
	short score_limit;
	short platform;
	boolean open;
	boolean valid;
	boolean has_teams;
	boolean oddball_variant;
};

typedef char verify_advertised_game_size[sizeof(struct advertised_game) == 0xE4 ? 1 : -1];
typedef char verify_advertised_game_open[offsetof(struct advertised_game, open) == 0xE0 ? 1 : -1];

/* ---------- prototypes */

struct network_game_client;
struct network_advertised_game;
struct network_game_client *global_network_game_client_get(void);
struct network_advertised_game *network_game_client_get_available_games(struct network_game_client *client);
boolean network_game_client_advertised_game_is_valid(struct network_advertised_game *game);
boolean ui_widget_port_join(struct widget_instance *widget, void *advertised_game, char const *lobby_name,
	boolean *widget_deleted);
void ui_widget_port_post_button(short controller_index, short button_index);
unsigned long system_milliseconds(void);

/* ---------- globals */

static struct
{
	struct made_tags made;
	/* SYSTEM LINK PLAY's description has the picture; the words are ours */
	short description;
	boolean loaded;
} tags;

static struct
{
	/* the games that can be joined from here: those that take a player first,
	each part with the most players first (p2p_lobby_games' order); and how
	many others there are */
	struct p2p_listing games[GAMES_MOST];
	short count;
	short others;
	/* the game in the first row, and the one that the cursor is on */
	short first;
	short chosen;
	/* its own rows, filled now by the game's function; else NULL */
	struct advertised_game *filling;
	struct advertised_game rows[ROWS];
	unsigned long opened_time;
	unsigned long read_time;
	/* the game that is being joined; ready: its host is reached, and a press
	was posted for whatever joins it */
	boolean joining;
	boolean ready;
	short controller;
	unsigned char identifier[6];
	char name[P2P_LISTING_NAME_SIZE + 1];
	unsigned long join_time;
	unsigned long ready_time;
	/* why the last one was not joined, and since when (NONE: nothing to say) */
	short failed;
	unsigned long failed_time;
} page;

/* ---------- private code: the tags */

/* the reference to one of the map's widgets that is copied, now to its copy */
static void follow(struct tag_reference *reference, long const *models)
{
	long index;

	for (index = 0; index < NUMBER_OF_WIDGETS; index++)
	{
		if (reference->index != NONE && reference->index == models[index])
		{
			made_tags_reference(reference, UI_WIDGET_DEFINITION_TAG, tags.made.tags[index]);
			return;
		}
	}
}

/* a copy of the map's widget that opens, has and describes itself by the
copies, where the map's does by what they are copies of */
static struct ui_widget_definition *copy(long const *models, long which)
{
	struct ui_widget_definition *widget = made_tags_widget_copy(&tags.made, models[which]);
	struct ui_widget_event_handler_reference *handlers;
	struct ui_widget_child_reference *children;
	long index;

	if (!widget)
		return NULL;
	if (widget->event_handlers.count)
	{
		handlers = made_tags_allocate(&tags.made, widget->event_handlers.count * sizeof(*handlers));
		if (!handlers)
			return NULL;
		memcpy(handlers, widget->event_handlers.address, widget->event_handlers.count * sizeof(*handlers));
		for (index = 0; index < widget->event_handlers.count; index++)
			follow(&handlers[index].widget_tag, models);
		widget->event_handlers.address = handlers;
	}
	if (widget->child_widgets.count)
	{
		children = made_tags_allocate(&tags.made, widget->child_widgets.count * sizeof(*children));
		if (!children)
			return NULL;
		memcpy(children, widget->child_widgets.address, widget->child_widgets.count * sizeof(*children));
		for (index = 0; index < widget->child_widgets.count; index++)
			follow(&children[index].widget_tag, models);
		widget->child_widgets.address = children;
	}
	follow(&widget->extended_description_widget, models);
	return widget;
}

/* the page's list: opened, closed, A and START, Y */
static boolean list_handlers_set(struct ui_widget_definition *list)
{
	static struct
	{
		short event, function;
	} const events[] =
	{
		{ _menu_event_created, INTERNET_GAMES_FUNCTION_OPENED },
		{ _menu_event_deleted, INTERNET_GAMES_FUNCTION_CLOSED },
		{ _menu_event_a, INTERNET_GAMES_FUNCTION_JOIN },
		{ _menu_event_start, INTERNET_GAMES_FUNCTION_JOIN },
		{ _menu_event_y, INTERNET_GAMES_FUNCTION_SWITCH },
	};
	struct ui_widget_event_handler_reference const *model = list->event_handlers.address;
	struct ui_widget_event_handler_reference *handlers;
	long index;

	if (!list->event_handlers.count)
		return FALSE;
	handlers = made_tags_allocate(&tags.made, NUMBEROF(events) * sizeof(*handlers));
	if (!handlers)
		return FALSE;
	for (index = 0; index < (long)NUMBEROF(events); index++)
	{
		handlers[index] = model[0];
		handlers[index].event_type = events[index].event;
		handlers[index].flags = FLAG(_menu_handler_run_function_bit);
		handlers[index].function = events[index].function;
		made_tags_reference(&handlers[index].widget_tag, UI_WIDGET_DEFINITION_TAG, NONE);
	}
	list->event_handlers.count = NUMBEROF(events);
	list->event_handlers.address = handlers;
	return TRUE;
}

static void own_text(struct ui_widget_definition *widget, long text)
{
	made_tags_reference(&widget->text_label_string_list, UNICODE_STRING_LIST_TAG, tags.made.tags[text]);
	widget->string_list_index = 0;
}

static boolean widgets_make(long const *models)
{
	struct ui_widget_definition *widgets[NUMBER_OF_WIDGETS];
	struct ui_widget_child_reference *children;
	long index;
	short text;

	for (index = 0; index < NUMBER_OF_WIDGETS; index++)
	{
		widgets[index] = copy(models, index);
		if (!widgets[index])
			return FALSE;
	}
	text = made_tags_string_append(&tags.made, widgets[_tag_item]->text_label_string_list.index, "INTERNET GAMES");
	if (text == NONE || !list_handlers_set(widgets[_tag_list]))
		return FALSE;
	widgets[_tag_item]->string_list_index = text;
	made_tags_data_function_set(&tags.made, widgets[_tag_list], INTERNET_GAMES_GAME_DATA_LIST);
	own_text(widgets[_tag_message], _tag_messages_text);
	own_text(widgets[_tag_labels], _tag_labels_text);
	own_text(widgets[_tag_key_label], _tag_keys_text);
	/* the headline is ours (the map's is a picture that says SYSTEM LINK GAMES) */
	widgets[_tag_title]->background_bitmap.index = NONE;
	made_tags_data_function_set(&tags.made, widgets[_tag_title], INTERNET_GAMES_GAME_DATA_TITLE);
	/* the key's words stand beside their button (CREATE GAME, longer, is
	centred there) */
	widgets[_tag_key_label]->justification = 0;
	children = widgets[_tag_key]->child_widgets.address;
	children[KEY_LABEL].horizontal_offset = 22;
	/* who hosts it, in the place of the score limit's two digits, and under
	that which game of how many */
	children = widgets[_tag_details]->child_widgets.address;
	children[DETAILS_HOST].horizontal_offset = 55;
	children[DETAILS_NUMBER].horizontal_offset = 17;
	children[DETAILS_NUMBER].vertical_offset = (short)(children[DETAILS_HOST].vertical_offset + DETAILS_LINE);
	widgets[_tag_details]->bounds.y1 += DETAILS_LINE;
	widgets[_tag_host]->bounds.x1 += 120;
	widgets[_tag_host]->justification = 0;
	/* (words of our own there, none of the map's) */
	made_tags_reference(&widgets[_tag_number]->text_label_string_list, UNICODE_STRING_LIST_TAG, NONE);
	/* (the eighth row's and the ninth's words stand some pixels off the
	others': on a home network nobody saw so many games) */
	for (index = _tag_row_8; index <= _tag_row_9; index++)
	{
		struct ui_widget_definition const *row = made_tags_widget_get(
			((struct ui_widget_child_reference const *)widgets[_tag_list]->child_widgets.address)->widget_tag.index);

		widgets[index]->horizontal_offset = row->horizontal_offset;
		widgets[index]->vertical_offset = row->vertical_offset;
	}
	for (index = 0; index < NUMBER_OF_WIDGETS; index++)
		made_tags_define(&tags.made, index, widgets[index]);
	return !tags.made.failed;
}

/* the MULTIPLAYER screen: the item under SYSTEM LINK PLAY's, what stands
below it one row lower, the blue line above EDIT GAMETYPES too */
static boolean multiplayer_screen_patch(long link_item)
{
	long screen_tag = made_tags_widget_named(&tags.made, SELECT "multiplayer_type_select_screen");
	long list_tag = made_tags_widget_named(&tags.made, SELECT "multiplayer_type_select_list");
	long line_tag = made_tags_widget_named(&tags.made, "ui\\shell\\main_menu\\blueline");
	long texts = tag_loaded(UNICODE_STRING_LIST_TAG, SELECT "multiplayer_option_descriptions");
	struct ui_widget_definition *screen, *list;
	struct ui_widget_child_reference *children, *grown;
	long count, index, link = NONE;

	if (tags.made.failed || texts == NONE)
		return FALSE;
	screen = made_tags_widget_get(screen_tag);
	list = made_tags_widget_get(list_tag);
	children = list->child_widgets.address;
	count = list->child_widgets.count;
	for (index = 0; index < count; index++)
	{
		if (children[index].widget_tag.index == link_item)
			link = index;
	}
	if (link == NONE)
	{
		platform_log("internet games menu: no SYSTEM LINK PLAY in the MULTIPLAYER list");
		return FALSE;
	}
	tags.description = made_tags_string_append(&tags.made, texts,
		"Join the games of OpenCE's\r\nplayers and servers on the\r\ninternet.");
	grown = made_tags_allocate(&tags.made, (count + 1) * sizeof(*grown));
	if (tags.description == NONE || !grown)
		return FALSE;
	for (index = 0; index < count; index++)
	{
		grown[index > link ? index + 1 : index] = children[index];
		if (index > link)
			grown[index + 1].vertical_offset = (short)(children[index].vertical_offset + MULTIPLAYER_ROW);
	}
	grown[link + 1] = children[link];
	grown[link + 1].name[0] = 0;
	grown[link + 1].vertical_offset = (short)(children[link].vertical_offset + MULTIPLAYER_ROW);
	made_tags_reference(&grown[link + 1].widget_tag, UI_WIDGET_DEFINITION_TAG, tags.made.tags[_tag_item]);
	list->child_widgets.address = grown;
	list->child_widgets.count = count + 1;
	children = screen->child_widgets.address;
	for (index = 0; index < screen->child_widgets.count; index++)
	{
		if (children[index].widget_tag.index == line_tag)
			children[index].vertical_offset = (short)(children[index].vertical_offset + MULTIPLAYER_ROW);
	}
	return TRUE;
}

static boolean our_widget(struct widget_instance const *widget)
{
	return widget && tags.loaded && made_tags_have(&tags.made, widget->definition_tag_index);
}

/* ---------- private code: the games */

static boolean map_is_here(char const *map)
{
	long index;

	for (index = 0; index < (long)NUMBEROF(map_names); index++)
	{
		if (!strcmp(map, map_names[index]))
			return TRUE;
	}
	return FALSE;
}

/* (OpenCE's servers of 2026-12-22, version 46, say 44, so that ours can join;
but where players may enter an enemy's vehicle they say 45) */
static boolean can_be_joined(struct p2p_listing const *game)
{
	return game->invite[0] && !game->locked && game->engine_type >= 1 && game->engine_type <= 5 &&
		HALO_PORT_NETWORK_VERSION_PLAYS(game->network_version, FALSE) && map_is_here(game->map);
}

static boolean takes_a_player(struct p2p_listing const *game)
{
	return game->open && game->player_count < game->maximum_player_count;
}

static short rows_shown(void)
{
	return page.count < ROWS ? page.count : ROWS;
}

static short games_found(struct p2p_listing *found)
{
	return (short)p2p_lobby_games(found, GAMES_MOST);
}

/* the list anew; the cursor stays on its game, wherever that stands now */
static void games_read(void)
{
	static struct p2p_listing found[GAMES_MOST];
	unsigned char identifier[6];
	short count = games_found(found);
	short row = page.chosen - page.first;
	short pass, index;
	boolean had = page.count > 0;

	if (had)
		memcpy(identifier, page.games[page.chosen].identifier, sizeof(identifier));
	page.count = page.others = 0;
	for (pass = 0; pass < 2; pass++)
	{
		for (index = 0; index < count; index++)
		{
			if (!can_be_joined(&found[index]))
				page.others += pass;
			else if (!takes_a_player(&found[index]) == pass)
				page.games[page.count++] = found[index];
		}
	}
	for (index = 0; had && index < page.count; index++)
	{
		if (!memcmp(page.games[index].identifier, identifier, sizeof(identifier)))
			page.chosen = index;
	}
	if (page.chosen >= page.count)
		page.chosen = page.count ? page.count - 1 : 0;
	page.first = page.chosen - row;
	if (page.first > page.count - rows_shown())
		page.first = page.count - rows_shown();
	if (page.first < 0)
		page.first = 0;
	if (page.chosen >= page.first + ROWS)
		page.first = page.chosen - ROWS + 1;
}

/* the cursor as the menus have moved it: past the last row the rows move
along, and after the last game the first comes again; and upwards */
static void cursor_follow(struct widget_instance *list)
{
	short rows = rows_shown();
	short last = page.count - rows;
	short was = page.chosen - page.first;
	short now = list->parameters.list.selected_index;
	short way = list->parameters.list.last_list_tab_direction;

	if (!rows || now < 0 || now >= rows || now == was)
		return;
	if (rows == ROWS && was == ROWS - 1 && now == 0 && way > 0)
	{
		page.first = page.first < last ? page.first + 1 : 0;
		now = page.first ? ROWS - 1 : 0;
	}
	else if (rows == ROWS && was == 0 && now == ROWS - 1 && way < 0)
	{
		now = page.first ? 0 : ROWS - 1;
		page.first = page.first ? page.first - 1 : last;
	}
	page.chosen = page.first + now;
}

static void row_write(struct advertised_game *row, struct p2p_listing const *game)
{
	short index;

	memset(row, 0, sizeof(*row));
	row->update_time = system_milliseconds();
	for (index = 0; index < (short)NUMBEROF(row->game_name) - 1 && game->name[index]; index++)
		row->game_name[index] = (byte)game->name[index];
	strcpy(row->map_name, game->map);
	row->engine_type = game->engine_type;
	row->player_count = game->player_count;
	row->maximum_player_count = game->maximum_player_count;
	row->has_teams = game->has_teams != 0;
	row->open = takes_a_player(game);
	row->valid = TRUE;
}

/* the host's game among those the client has found (its tunnel is up) */
static struct network_advertised_game *reached_game(void)
{
	struct network_game_client *client = global_network_game_client_get();
	byte *games = client ? (byte *)network_game_client_get_available_games(client) : NULL;
	short index;

	for (index = 0; games && index < ROWS; index++)
	{
		struct advertised_game *game = (struct advertised_game *)games + index;

		if (network_game_client_advertised_game_is_valid((struct network_advertised_game *)game) &&
			!memcmp(game->xnaddr + 2, page.identifier, sizeof(page.identifier)))
		{
			return (struct network_advertised_game *)game;
		}
	}
	return NULL;
}

/* ---------- private code: the page */

static void text_set(struct widget_instance *text_box, wchar_t const *text)
{
	short length = 0;

	while (text[length])
		length++;
	text_box->parameters.text_box.text = ui_widget_realloc(text_box->parameters.text_box.text,
		(length + 1) * sizeof(*text), __FILE__, __LINE__);
	if (text_box->parameters.text_box.text)
		memcpy(text_box->parameters.text_box.text, text, (length + 1) * sizeof(*text));
}

static struct widget_instance *child_of(struct widget_instance *widget, long tag)
{
	struct widget_instance *child;

	for (child = widget ? widget->child : NULL; child; child = child->next)
	{
		if (child->definition_tag_index == tags.made.tags[tag])
			return child;
	}
	return NULL;
}

static void join_failed(short message, char const *why)
{
	platform_log("internet games: %s's game not joined: %s", page.name, why);
	p2p_lobby_mark_failed(page.identifier);
	page.joining = page.ready = FALSE;
	page.failed = message;
	page.failed_time = system_milliseconds();
	ui_play_audio_feedback_sound(SOUND_ERROR);
}

/* the join as it goes on: the game's host reached, a press is posted for what
joins it (game_join); else why not, after a while at the latest */
static void join_go_on(unsigned long now)
{
	char reason[16];
	int stage;
	short index;

	if (!page.joining)
		return;
	if (now - page.join_time > JOIN_TIMEOUT)
	{
		join_failed(_message_failed_answer, "no word of it in 30 seconds");
		return;
	}
	/* (posted again now and then: a press can be lost) */
	if (reached_game())
	{
		if (!page.ready || now - page.ready_time > 3000)
		{
			page.ready = TRUE;
			page.ready_time = now;
			ui_widget_port_post_button(page.controller, BUTTON_A);
		}
		return;
	}
	p2p_join_progress(&stage, reason, sizeof(reason));
	if (stage != P2P_JOIN_FAILED)
		return;
	for (index = 0; index < (short)NUMBEROF(failures) && strcmp(reason, failures[index].reason); index++)
		;
	join_failed(index < (short)NUMBEROF(failures) ? failures[index].message : _message_failed_other, reason);
}

/* what stands in the place of the rows, NONE: the rows */
static short message_now(unsigned long now)
{
	if (!internet_games_on())
		return _message_off;
	if (page.joining)
		return _message_joining;
	if (page.failed != NONE)
		return page.failed;
	if (page.count)
		return NONE;
	if (now - page.opened_time > UNREACHABLE_TIME && !page.others && !p2p_lobby_brokers_reached())
		return _message_no_answer;
	if (now - page.opened_time < LOOK_TIME)
		return _message_looking;
	return page.others ? _message_none_for_us : _message_none;
}

/* what a listing tells beside what the game's own function has written */
static void details_write(struct widget_instance *description, struct p2p_listing const *game)
{
	struct widget_instance *status = description->child->next->next->child;
	struct widget_instance *players = status->next->next->next->next;
	struct widget_instance *host = players->next;
	wchar_t text[16];

	/* (ui\multiplayer_game_text: Accepting Players, Game In Progress) */
	status->parameters.text_box.string_list_index = game->in_progress ? 21 : 20;
	usnprintf(text, NUMBEROF(text) - 1, L"%d of %d", game->player_count, game->maximum_player_count);
	text[NUMBEROF(text) - 1] = 0;
	text_set(players, text);
	text_set(host, game->dedicated ? L"a server" : L"a player");
	usnprintf(text, NUMBEROF(text) - 1, L"%d of %d", page.chosen + 1, page.count);
	text[NUMBEROF(text) - 1] = 0;
	text_set(host->next, text);
}

/* the rows' names whole, as far as they fit (a system link's have fifteen
letters); one that is cut ends with three points */
static void row_name_write(struct widget_instance *row, struct p2p_listing const *game)
{
	/* (room for the points behind a name that is cut at its end) */
	char name[sizeof(game->name) + 16];
	wchar_t text[sizeof(name)];
	short index;

	snprintf(name, sizeof(name), "%s%s", takes_a_player(game) ? "" : game->open ? "(full) " : "(closed) ", game->name);
	if (name[options_draw_letters_in(name, ROW_WIDTH)])
	{
		index = options_draw_letters_in(name, ROW_WIDTH - POINTS_WIDTH);
		while (index > 0 && name[index - 1] == ' ')
			index--;
		strcpy(name + index, "...");
	}
	for (index = 0; name[index]; index++)
		text[index] = (byte)name[index];
	text[index] = 0;
	text_set(row, text);
}

/* (no game: the game's function has left its own two of the details blank) */
static void number_clear(struct widget_instance *description)
{
	struct widget_instance *number = child_of(child_of(description, _tag_details), _tag_number);

	if (number)
		text_set(number, L"");
}

static void list_update(struct widget_instance *list)
{
	struct widget_instance *description = list->parameters.list.extended_description;
	struct widget_instance *key = child_of(child_of(list->parent, _tag_key), _tag_key_label);
	unsigned long now = system_milliseconds();
	struct widget_instance *row;
	short message, index, rows;

	cursor_follow(list);
	if (now - page.read_time >= READ_EVERY)
	{
		page.read_time = now;
		games_read();
	}
	join_go_on(now);
	if (page.failed != NONE && now - page.failed_time >= FAILED_TIME)
		page.failed = NONE;
	message = message_now(now);
	rows = message == NONE ? rows_shown() : 0;

	memset(page.rows, 0, sizeof(page.rows));
	for (index = 0; index < rows; index++)
		row_write(&page.rows[index], &page.games[page.first + index]);
	list->parameters.list.selected_index = rows ? page.chosen - page.first : 0;
	page.filling = page.rows;
	ui_widget_game_data_function_invoke(list, _game_data_server_list);
	page.filling = NULL;

	for (row = list->child, index = 0; row; row = row->next, index++)
	{
		if (index == page.chosen - page.first && rows)
			list->focused_child = row;
		if (index < rows)
			row_name_write(row, &page.games[page.first + index]);
		/* (a game that is gone leaves its name in the row) */
		if (index >= rows && row->parameters.text_box.text)
			row->parameters.text_box.text[0] = 0;
	}
	if (rows)
		details_write(description, &page.games[page.chosen]);
	else
	{
		struct widget_instance *text = child_of(description, _tag_message);

		number_clear(description);
		if (text)
		{
			struct ui_widget_definition *definition = made_tags_widget_get(text->definition_tag_index);

			text->parameters.text_box.string_list_index = message;
			text->visible = TRUE;
			/* (the map's "Looking for games..." goes and comes; what is to be
			read stands still) */
			SET_FLAG(definition->text_box_flags, PULSES, message == _message_looking || message == _message_joining);
		}
	}
	if (key)
		key->parameters.text_box.string_list_index = internet_games_on() ? 1 : 0;
}

static void page_begin(void)
{
	page.count = page.others = page.first = page.chosen = 0;
	page.joining = page.ready = FALSE;
	page.failed = NONE;
	page.opened_time = system_milliseconds();
	page.read_time = 0;
	p2p_lobby_browse(internet_games_on());
}

/* A, or the press posted once the game's host is reached */
static boolean game_join(struct widget_instance *list, short controller, boolean *widget_deleted)
{
	struct p2p_listing const *game;

	if (page.ready)
	{
		struct network_advertised_game *found = reached_game();

		page.ready = FALSE;
		if (!found)
			return FALSE;
		page.joining = FALSE;
		platform_log("internet games: joining %s's game", page.name);
		if (ui_widget_port_join(list, found, PREGAME_SCREEN, widget_deleted))
			return TRUE;
		join_failed(_message_failed_closed, "it takes nobody now");
		return FALSE;
	}
	/* (a press while it says why the last one was not joined: the list again) */
	if (page.failed != NONE)
	{
		page.failed = NONE;
		return TRUE;
	}
	if (page.joining || !internet_games_on() || !page.count)
		return FALSE;
	game = &page.games[page.chosen];
	if (!takes_a_player(game) || !p2p_join_listing(game))
	{
		ui_play_audio_feedback_sound(SOUND_ERROR);
		return FALSE;
	}
	memcpy(page.identifier, game->identifier, sizeof(page.identifier));
	memcpy(page.name, game->name, sizeof(page.name));
	page.controller = controller;
	page.joining = TRUE;
	page.join_time = system_milliseconds();
	platform_log("internet games: reaching %s's game (%s, %d of %d players)", page.name, game->map, game->player_count,
		game->maximum_player_count);
	ui_play_audio_feedback_sound(SOUND_FORWARD);
	return TRUE;
}

/* ---------- public code */

void internet_games_menu_loaded(void)
{
	struct made_tags *made = &tags.made;
	long models[NUMBER_OF_WIDGETS];
	long index;

	memset(&tags, 0, sizeof(tags));
	for (index = 0; index < NUMBER_OF_WIDGETS; index++)
		models[index] = tag_loaded(UI_WIDGET_DEFINITION_TAG, model_names[index]);
	if (!made_tags_begin(made, "internet games menu", TAG_PREFIX, tag_names, NUMBER_OF_TAGS, _tag_messages_text))
		goto failed;
	for (index = 0; index < NUMBER_OF_WIDGETS; index++)
	{
		if (models[index] == NONE)
		{
			platform_log("internet games menu: the menus have no %s", model_names[index]);
			goto failed;
		}
	}
	made_tags_define(made, _tag_messages_text, made_tags_strings(made, messages, NUMBEROF(messages)));
	made_tags_define(made, _tag_labels_text, made_tags_strings(made, labels, NUMBEROF(labels)));
	made_tags_define(made, _tag_keys_text, made_tags_strings(made, keys, NUMBEROF(keys)));
	if (!widgets_make(models) || !made_tags_complete(made) || !multiplayer_screen_patch(models[_tag_item]) || made->failed)
		goto failed;
	tags.loaded = TRUE;
	page.failed = NONE;
	platform_log("internet games menu: INTERNET GAMES added to the MULTIPLAYER screen (%ld tags after the map's %ld)",
		(long)NUMBER_OF_TAGS, made->original_count);
	return;

failed:
	platform_log("internet games menu: not added");
	made_tags_release(made);
	memset(&tags, 0, sizeof(tags));
}

void internet_games_menu_unloaded(void)
{
	made_tags_release(&tags.made);
	memset(&tags, 0, sizeof(tags));
}

boolean internet_games_menu_event(struct widget_instance *widget, struct event_record *event,
	unsigned short function_index, boolean *widget_deleted, boolean *result)
{
	if (function_index < INTERNET_GAMES_FUNCTION_OPENED || function_index > INTERNET_GAMES_FUNCTION_SWITCH)
		return FALSE;
	*result = FALSE;
	if (!our_widget(widget))
		return TRUE;
	switch (function_index)
	{
	case INTERNET_GAMES_FUNCTION_OPENED:
		*result = ui_widget_event_handler_function_invoke(widget, event, _function_initialize_server_list, widget_deleted);
		page_begin();
		break;
	case INTERNET_GAMES_FUNCTION_CLOSED:
		*result = ui_widget_event_handler_function_invoke(widget, event, _function_dispose_server_list, widget_deleted);
		page.joining = page.ready = FALSE;
		p2p_lobby_browse(FALSE);
		break;
	case INTERNET_GAMES_FUNCTION_JOIN:
		*result = game_join(widget, event ? event->controller_index : 0, widget_deleted);
		break;
	case INTERNET_GAMES_FUNCTION_SWITCH:
		if (page.joining)
			break;
		internet_games_switch(!internet_games_on());
		page_begin();
		ui_play_audio_feedback_sound(SOUND_FORWARD);
		*result = TRUE;
		break;
	}
	return TRUE;
}

boolean internet_games_menu_game_data(struct widget_instance *widget, unsigned short function_index)
{
	if (function_index == INTERNET_GAMES_GAME_DATA_TITLE)
	{
		if (our_widget(widget))
			options_draw_internet_title(widget->alpha_modifier * (widget->parent ? widget->parent->alpha_modifier : 1.0f));
		return TRUE;
	}
	if (function_index != INTERNET_GAMES_GAME_DATA_LIST)
		return FALSE;
	if (our_widget(widget) && widget->parameters.list.extended_description)
		list_update(widget);
	return TRUE;
}

boolean internet_games_menu_item(struct widget_instance const *item)
{
	return item && tags.loaded && item->definition_tag_index == tags.made.tags[_tag_item];
}

void internet_games_menu_describe(struct widget_instance *description)
{
	description->child->animation.current_frame_index = SYSTEM_LINK_PICTURE;
	description->child->next->parameters.text_box.string_list_index = tags.description;
}

void *internet_games_menu_rows(void)
{
	return page.filling;
}
