/*
SPLIT_BOTS_MENU.C

Halo 360 FPS: bots in the matches of the Xbox menus' SPLIT SCREEN (2026-12-26,
a player: "on the split screen option, add a step / ability to add bots after
other players have joined"). The original goes from SELECT PROFILE, where the
players join, over SELECT MAP and SELECT GAMETYPE to the lobby. Between the
gametype and the lobby now stands SELECT BOTS (bots_page.c), with no bots at
first: A goes on to the lobby at once. In a gametype with teams its rows are
the red and the blue team's, for the people choose their own teams only in the
lobby. After a match the next one is chosen on the same screens, so the page
comes then too, as it was left.

The one thing of the map's that changes is what A and START do on the split
screen's own SELECT GAMETYPE (its two handlers, replaced by ours, which run the
same function and open our page; what they opened, the lobby, our page opens).

The bots themselves join the lobby as those of the setting bots.count do
(network_server_manager.c, network_game_server_port_bots), each the one player
of a machine of its own. Somebody who joins in the lobby takes a bot's place
when the map is full, and one place of the game's sixteen is kept free for him
as long as a controller is left that has not joined.
*/

#include "cseries.h"
#include "game/game.h"
#include "interface/player_ui.h"

#include "interface/ui_widget_event_handler_functions.h"

#include "bots.h"
#include "bots_page.h"
#include "menus/menu_made_tags.h"
#include "split_bots_menu.h"

#include <string.h>

/* the platform layer's */
void platform_log(char const *format, ...);

/* ---------- constants */

/* the game's most players, and the most at one console */
#define GAME_PLAYERS 16
#define CONSOLE_PLAYERS 4

static char const *const gametype_wrapper_name =
	"ui\\shell\\main_menu\\multiplayer_type_select\\split_screen\\gametype_select_screen_wrapper";

/* ---------- globals */

static long most_bots(char const *map_name);

/* the page of bots as SPLIT SCREEN has it: without bots until somebody
chooses some, and then as they were left */
static struct bots_page_way way = { "SPLIT SCREEN", TRUE, most_bots, SPLIT_BOTS_FUNCTION_CHOSEN, NONE, 0, 0, 0 };

static struct
{
	/* the handlers of ours, and the widget of the map's that has them */
	struct made_tags made;
	long gametype_wrapper;
	boolean loaded;
} tags;

/* what was chosen on the page last */
static struct
{
	boolean asked;
	long red, blue;
	short skill;
} chosen;

/* ---------- private code */

/* the bots that go into the map beside so many people */
static long room(char const *map_name, long people)
{
	long players = bots_page_map_players(map_name), left;

	/* (the lobby lets nobody in when the game is full) */
	if (players > GAME_PLAYERS - 1 && people < CONSOLE_PLAYERS)
		players = GAME_PLAYERS - 1;
	left = players - people;
	return left < 0 ? 0 : left;
}

static long most_bots(char const *map_name)
{
	long people = 0;
	short player;

	for (player = 0; player < CONSOLE_PLAYERS; player++)
		people += player_ui_local_player_wants_to_play_multiplayer(player) != FALSE;
	return room(map_name, people);
}

/* ---------- public code */

void split_bots_menu_loaded(void)
{
	long tag = made_tags_widget_named(&tags.made, gametype_wrapper_name);
	struct ui_widget_definition *wrapper = made_tags_widget_get(tag);
	struct ui_widget_event_handler_reference const *handler = wrapper ? wrapper->event_handlers.address : NULL;

	/* (the Xbox's: A and START, each running "mp profile set for game" and
	opening the lobby) */
	if (!handler || wrapper->event_handlers.count != 2 || bots_page_widget() == NONE ||
		handler->function != _function_mp_profile_set_for_game || handler->widget_tag.index == NONE)
	{
		platform_log("split bots menu: not added");
		split_bots_menu_unloaded();
		return;
	}
	way.opens = handler->widget_tag.index;
	tags.gametype_wrapper = tag;
	tags.loaded = made_tags_handlers_set(&tags.made, wrapper, handler, SPLIT_BOTS_FUNCTION_GAMETYPE_CHOSEN, bots_page_widget());
	platform_log("split bots menu: SELECT BOTS stands %s SPLIT SCREEN's gametypes and its lobby", tags.loaded ? "between" : "NOT between");
}

void split_bots_menu_unloaded(void)
{
	made_tags_release(&tags.made);
	memset(&tags, 0, sizeof(tags));
}

boolean split_bots_menu_event(struct widget_instance *widget, struct event_record *event,
	unsigned short function_index, boolean *widget_deleted, boolean *result)
{
	if (function_index != SPLIT_BOTS_FUNCTION_GAMETYPE_CHOSEN && function_index != SPLIT_BOTS_FUNCTION_CHOSEN)
		return FALSE;
	*result = FALSE;
	if (!widget || !tags.loaded)
		return TRUE;
	if (function_index == SPLIT_BOTS_FUNCTION_GAMETYPE_CHOSEN)
	{
		*result = widget->definition_tag_index == tags.gametype_wrapper &&
			ui_widget_event_handler_function_invoke(widget, event, _function_mp_profile_set_for_game, widget_deleted);
		if (*result)
			bots_page_set(&way);
	}
	else
	{
		bots_page_answer(widget, &chosen.red, &chosen.blue, &chosen.skill);
		chosen.asked = TRUE;
		platform_log("split bots menu: %ld red and %ld blue bots, or %ld alone", chosen.red, chosen.blue, chosen.red + chosen.blue);
		*result = TRUE;
	}
	return TRUE;
}

boolean split_bots_menu_wanted(char const *map_name, long people, long *red, long *blue)
{
	long most = room(map_name, people);

	if (!chosen.asked)
		return FALSE;
	*red = chosen.red;
	*blue = chosen.blue;
	/* (more people than there were: the bigger team gives its bots first) */
	while (*red + *blue > most)
	{
		if (*red > *blue)
			--*red;
		else
			--*blue;
	}
	return TRUE;
}

short split_bots_menu_skill(void)
{
	return chosen.asked ? chosen.skill : NONE;
}
