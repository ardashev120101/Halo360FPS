/* bots_page.h: SELECT BOTS, the page of the Xbox menus on which the bots of a
match are chosen (Halo 360 FPS; game/source/bots/bots_page.c): how many, on
which team, how good. Two ways lead to it, each from its own SELECT GAMETYPE:
FIGHT BOTS (local_game_menu.c) and SPLIT SCREEN (split_bots_menu.c). */
#ifndef HALO_BOTS_PAGE_H
#define HALO_BOTS_PAGE_H

struct widget_instance;
struct event_record;

/* the numbers of the event and game data functions of the page and of its two
ways: no tag of the game's uses them, and ours only in our own widgets and in
those of the map's that are named where they are changed */
enum
{
	BOTS_PAGE_FUNCTION_OPENED = 0x7E00,
	LOCAL_GAME_FUNCTION_BEGIN,
	LOCAL_GAME_FUNCTION_GAMETYPE_CHOSEN,
	LOCAL_GAME_FUNCTION_START,
	SPLIT_BOTS_FUNCTION_GAMETYPE_CHOSEN,
	SPLIT_BOTS_FUNCTION_CHOSEN,
	BOTS_PAGE_GAME_DATA_ROWS,
	BOTS_PAGE_GAME_DATA_TITLE,
	LOCAL_GAME_GAME_DATA_DESCRIPTION,
	LOCAL_GAME_GAME_DATA_PICTURE
};

/* the game's own (ui_widget_event_handler_functions.c's table) */
enum
{
	_function_mp_level_select = 28,
	_function_mp_profile_set_for_game = 31
};

/* a way to the page */
struct bots_page_way
{
	char const *name;                          /* for the log */
	/* in a gametype with teams the two rows are the red and the blue team's
	(several people, who choose their teams later), or those of the player's
	own team and of the other */
	boolean by_colour;
	/* how many bots go into the map beside its people */
	long (*most)(char const *map_name);
	/* what A runs, and the widget it opens when that went well (NONE: none) */
	short chosen;
	long opens;
	/* the rows as they were left: the two teams', and the one without teams */
	long first, second, alone;
};

/* ui.map's tags are there, and go */
boolean bots_page_loaded(void);
void bots_page_unloaded(void);
/* the page's widget */
long bots_page_widget(void);

/* the page as it next opens: this way's, for the gametype that is chosen now */
void bots_page_set(struct bots_page_way *way);
/* the rows of the page's list as they stand: with teams the two; without, all
of them in the second; both together what the map takes at most. The skill is
kept for the next start of the program */
void bots_page_answer(struct widget_instance *list, long *first, long *second, short *skill);

/* the most players the map is for: 16 where nobody has said */
long bots_page_map_players(char const *map_name);

/* the page's own functions (TRUE: one of them) */
boolean bots_page_event(struct widget_instance *widget, struct event_record *event,
	unsigned short function_index, boolean *widget_deleted, boolean *result);
boolean bots_page_game_data(struct widget_instance *widget, unsigned short function_index);

#endif
