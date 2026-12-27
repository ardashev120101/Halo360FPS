/*
VIDEO_SETUP_MENU.C

Halo 360 FPS: VIDEO SETUP in the main menu: a row of EDIT PROFILE SETTINGS,
between ADVANCED SETUP and CHANGE COLOR (the PC version of 2003 has it among a
profile's settings, too). It opens the page that the pause menu has under that
name (options_menu.c), so that it can be set before a game is begun
(2026-12-24).

The Xbox's menus have no such row. When ui.map's tags load, three widgets are
made from the map's own (menu_made_tags.h): the row, a copy of ADVANCED
SETUP's; its screen, a copy of that one's, which options_menu.c then takes for
our page as it takes the other; and in the panel beside the list a place for
our television, for the panel's own pictures are one of the map's for each of
its five rows. The rows under the new one, and the blue line over SAVE CHANGES,
go down by a row.
*/

#include "cseries.h"
#include "menu_made_tags.h"
#include "options_draw.h"
#include "options_pages.h"
#include "options_store.h"
#include "video_setup_menu.h"

#include <string.h>

void platform_log(char const *format, ...);

/* ---------- constants */

#define PROFILE_EDIT "ui\\shell\\main_menu\\settings_select\\player_setup\\player_profile_edit\\"
#define TAG_PREFIX "pc\\video_setup\\"

/* our functions' numbers: no tag of the game's uses them (options_menu.c's
begin at 0x7E40) */
enum
{
	VIDEO_SETUP_GAME_DATA_DESCRIPTION = 0x7E60,
	VIDEO_SETUP_GAME_DATA_TELEVISION
};

enum
{
	/* the row's place in the list, and what a row is high */
	ROW = 3,
	ROW_HIGH = 33,
	/* the map's list has so many, the panel beside it a text and a picture */
	MAP_ROWS = 5,
	MAP_DESCRIPTION_PARTS = 2
};

enum
{
	_tag_item,
	_tag_screen,
	_tag_television,
	NUMBER_OF_TAGS
};

/* (VIDEO_SETUP_SCREEN is the second's whole name) */
static char const *const tag_names[NUMBER_OF_TAGS] = { "video_setup_item", "video_setup_screen", "video_setup_television" };

/* ---------- globals */

static struct
{
	struct made_tags made;
	/* what the panel says for the row: its number in the map's texts */
	short words;
	/* the cursor is on the row: the panel shows the television */
	boolean chosen;
	boolean loaded;
} video_setup;

/* ---------- private code */

/* the map's widgets changed: the last step, after everything new is there */
static boolean list_patch(long list_tag, long screen_tag, long description_tag, long advanced_item_tag)
{
	struct made_tags *made = &video_setup.made;
	struct ui_widget_definition *list = made_tags_widget_get(list_tag), *screen = made_tags_widget_get(screen_tag),
		*description = made_tags_widget_get(description_tag);
	struct ui_widget_child_reference const *rows = list->child_widgets.address, *parts = description->child_widgets.address;
	struct ui_widget_child_reference *new_rows, *new_parts, *children = screen->child_widgets.address;
	long blueline_tag = made_tags_widget_named(made, "ui\\shell\\main_menu\\blueline"), index;

	if (made->failed || list->child_widgets.count != MAP_ROWS || rows[ROW - 1].widget_tag.index != advanced_item_tag ||
		list->game_data_inputs.count != 1 || description->child_widgets.count != MAP_DESCRIPTION_PARTS)
	{
		platform_log("video setup menu: EDIT PROFILE SETTINGS is not the Xbox's");
		return FALSE;
	}
	new_rows = made_tags_allocate(made, (MAP_ROWS + 1) * sizeof(*new_rows));
	new_parts = made_tags_allocate(made, (MAP_DESCRIPTION_PARTS + 1) * sizeof(*new_parts));
	if (!new_rows || !new_parts)
		return FALSE;
	for (index = 0; index <= MAP_ROWS; index++)
	{
		/* (the new one is ADVANCED SETUP's a row lower, and so are those under it) */
		new_rows[index] = rows[index < ROW ? index : index - 1];
		if (index >= ROW)
			new_rows[index].vertical_offset = (short)(new_rows[index].vertical_offset + ROW_HIGH);
	}
	new_rows[ROW].name[0] = 0;
	made_tags_reference(&new_rows[ROW].widget_tag, UI_WIDGET_DEFINITION_TAG, made->tags[_tag_item]);
	list->child_widgets.address = new_rows;
	list->child_widgets.count = MAP_ROWS + 1;
	((struct ui_widget_game_data_input_reference *)list->game_data_inputs.address)->function = VIDEO_SETUP_GAME_DATA_DESCRIPTION;
	memcpy(new_parts, parts, MAP_DESCRIPTION_PARTS * sizeof(*parts));
	new_parts[MAP_DESCRIPTION_PARTS] = parts[MAP_DESCRIPTION_PARTS - 1];
	new_parts[MAP_DESCRIPTION_PARTS].name[0] = 0;
	made_tags_reference(&new_parts[MAP_DESCRIPTION_PARTS].widget_tag, UI_WIDGET_DEFINITION_TAG, made->tags[_tag_television]);
	description->child_widgets.address = new_parts;
	description->child_widgets.count = MAP_DESCRIPTION_PARTS + 1;
	for (index = 0; index < screen->child_widgets.count; index++)
		if (children[index].widget_tag.index == blueline_tag)
			children[index].vertical_offset = (short)(children[index].vertical_offset + ROW_HIGH);
	return TRUE;
}

/* the panel's text and picture for the row the cursor is on: the map's own
for its rows (the original's function, by their places), ours for the new one */
static void description_update(struct widget_instance *list)
{
	struct widget_instance *child = list->child, *description = list->parameters.list.extended_description, *picture;
	short row = 0, map_row;

	while (child && child != list->focused_child)
	{
		child = child->next;
		row++;
	}
	if (!child || !description || !description->child || !description->child->next)
		return;
	picture = description->child->next;
	map_row = (short)(row > ROW ? row - 1 : row);
	video_setup.chosen = row == ROW;
	description->child->parameters.text_box.string_list_index = video_setup.chosen ? video_setup.words : map_row;
	picture->visible = !video_setup.chosen;
	picture->animation.current_frame_index = map_row;
}

/* ---------- public code */

void video_setup_menu_loaded(void)
{
	struct made_tags *made = &video_setup.made;
	struct ui_widget_definition const *advanced_item, *words;
	struct ui_widget_definition *item, *screen, *television;
	long item_tag, screen_tag, list_tag, edit_screen_tag, description_tag, picture_tag, words_tag;

	if (!made_tags_begin(made, "video setup menu", TAG_PREFIX, tag_names, NUMBER_OF_TAGS, NUMBER_OF_TAGS))
		goto failed;
	item_tag = made_tags_widget_named(made, PROFILE_EDIT "advanced_controls_profile_item");
	screen_tag = made_tags_widget_named(made, PROFILE_EDIT "advanced_controls\\advanced_controls_screen");
	edit_screen_tag = made_tags_widget_named(made, PROFILE_EDIT "player_profile_edit_screen");
	list_tag = made_tags_widget_named(made, PROFILE_EDIT "profile_edit_select_list");
	description_tag = made_tags_widget_named(made, PROFILE_EDIT "profile_edit_extended_description");
	picture_tag = made_tags_widget_named(made, PROFILE_EDIT "profile_edit_extended_desc_pic");
	words_tag = made_tags_widget_named(made, PROFILE_EDIT "profile_edit_extended_desc_text");
	if (made->failed)
		goto failed;
	advanced_item = made_tags_widget_get(item_tag);
	words = made_tags_widget_get(words_tag);
	item = made_tags_widget_copy(made, item_tag);
	screen = made_tags_widget_copy(made, screen_tag);
	television = made_tags_widget_copy(made, picture_tag);
	if (!item || !screen || !television)
		goto failed;
	item->string_list_index = made_tags_string_append(made, item->text_label_string_list.index, "VIDEO SETUP");
	video_setup.words = made_tags_string_append(made, words->text_label_string_list.index,
		"Change what is shown on the\r\nscreen.\r\n\r\nCurrent Profile:");
	if (item->string_list_index == NONE || video_setup.words == NONE || !made_tags_handlers_set(made, item,
		advanced_item->event_handlers.count ? advanced_item->event_handlers.address : NULL, NONE, made->tags[_tag_screen]))
	{
		goto failed;
	}
	television->background_bitmap.index = NONE;
	made_tags_data_function_set(made, television, VIDEO_SETUP_GAME_DATA_TELEVISION);
	made_tags_define(made, _tag_item, item);
	made_tags_define(made, _tag_screen, screen);
	made_tags_define(made, _tag_television, television);
	if (!made_tags_complete(made) || !list_patch(list_tag, edit_screen_tag, description_tag, item_tag))
		goto failed;
	video_setup.loaded = TRUE;
	platform_log("video setup menu: VIDEO SETUP added to EDIT PROFILE SETTINGS");
	return;

failed:
	platform_log("video setup menu: not added");
	video_setup_menu_unloaded();
}

void video_setup_menu_unloaded(void)
{
	made_tags_release(&video_setup.made);
	memset(&video_setup, 0, sizeof(video_setup));
}

boolean video_setup_menu_game_data(struct widget_instance *widget, unsigned short function_index)
{
	if (function_index != VIDEO_SETUP_GAME_DATA_DESCRIPTION && function_index != VIDEO_SETUP_GAME_DATA_TELEVISION)
		return FALSE;
	if (!video_setup.loaded)
		return TRUE;
	if (function_index == VIDEO_SETUP_GAME_DATA_DESCRIPTION)
		description_update(widget);
	else if (video_setup.chosen)
		options_draw_television(widget->alpha_modifier * (widget->parent ? widget->parent->alpha_modifier : 1.0f), options_counter_shown());
	return TRUE;
}
