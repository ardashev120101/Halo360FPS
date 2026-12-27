/*
MENU_MADE_TAGS.H

Halo 360 FPS: tags of our own beside those of the Xbox's menus (ui.map):
widgets copied from the map's, with texts and handlers of their own, put in the
tag table after the map's, which keep every index (local_game_menu.c, LOCAL
GAME (DEMO); video_setup_menu.c, VIDEO SETUP). What is made is let go, and the
table put back, when the map's tags go: by those who came last first.
*/
#ifndef HALO_MENU_MADE_TAGS_H
#define HALO_MENU_MADE_TAGS_H

#include "math/integer_math.h"
#include "math/real_math.h"
#include "tag_files/tag_groups.h"
#include "text/text_group.h"

/* ---------- constants */

#define UI_WIDGET_DEFINITION_TAG 'DeLa'
#define UNICODE_STRING_LIST_TAG 'ustr'

enum
{
	MAXIMUM_MADE_TAGS = 24,
	MAXIMUM_LENGTHENED_LISTS = 4
};

/* (ui_widget.c's events and what a handler does with one) */
enum
{
	_menu_event_a = 0,
	_menu_event_start = 12,
	_menu_event_created = 24,
	_menu_handler_open_widget_bit = 3,
	_menu_handler_run_function_bit = 7
};

/* ---------- structures (the tags' and the widgets', as ui_widget.c and
menu_tags.c have them) */

struct cache_file_tag_instance
{
	long group_tag;
	long parent_group_tags[2];
	long tag_index;
	char *name;
	void *base_address;
	unsigned long unused[2];
};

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
	struct tag_block search_and_replace_functions;
	byte unknown06C[0xEC - 0x6C];
	struct tag_reference text_label_string_list;
	struct tag_reference text_font;
	real_argb_color text_color;
	short justification;
	word text_box_flags;
	byte unknown120[0x12E - 0x120];
	short string_list_index;
	short horizontal_offset;
	short vertical_offset;
	byte unknown134[0x150 - 0x134];
	long list_flags;
	struct tag_reference list_header_bitmap;
	struct tag_reference list_footer_bitmap;
	rectangle2d list_header_bounds;
	rectangle2d list_footer_bounds;
	byte unknown184[0x1A4 - 0x184];
	struct tag_reference extended_description_widget;
	byte unknown1B4[0x2D4 - 0x1B4];
	struct tag_block conditional_widgets;
	byte unknown2E0[0x3E0 - 0x2E0];
	struct tag_block child_widgets;
};

typedef char verify_cache_file_tag_instance_size[sizeof(struct cache_file_tag_instance) == 0x20 ? 1 : -1];
typedef char verify_event_handler_size[sizeof(struct ui_widget_event_handler_reference) == 0x48 ? 1 : -1];
typedef char verify_child_reference_size[sizeof(struct ui_widget_child_reference) == 0x50 ? 1 : -1];
typedef char verify_game_data_input_size[sizeof(struct ui_widget_game_data_input_reference) == 0x24 ? 1 : -1];
typedef char verify_widget_definition_size[sizeof(struct ui_widget_definition) == 0x3EC ? 1 : -1];

struct event_record
{
	short type;
	short controller_index;
};

/* a widget, as ui_widget.c has it (menu_functions.c's) */
struct widget_instance
{
	long definition_tag_index;
	char const *name;
	short local_player_index;
	short horizontal_offset;
	short vertical_offset;
	short type;
	boolean visible;
	boolean render_regardless_of_controller_index;
	boolean disabled;
	boolean pause_game_time;
	boolean delete_recursion_lock;
	boolean widget_is_error_dialog;
	boolean close_if_local_player_controller_present;
	byte pad17;
	long creation_time;
	unsigned long milliseconds_to_auto_close;
	unsigned long auto_close_fade_time;
	real alpha_modifier;
	struct widget_instance *previous;
	struct widget_instance *next;
	struct widget_instance *parent;
	struct widget_instance *child;
	struct widget_instance *focused_child;
	union
	{
		struct
		{
			wchar_t *text;
			short string_list_index;
		} text_box;
		struct
		{
			short selected_index;
			short last_list_tab_direction;
			void *list_items;
			word number_of_items;
			struct widget_instance *extended_description;
			wchar_t *item_text;
		} list;
	} parameters;
	struct
	{
		short current_frame_index;
		short first_frame_index;
		short last_frame_index;
		short number_of_sprite_frames;
	} animation;
};

typedef char verify_widget_instance_size[sizeof(struct widget_instance) == 0x58 ? 1 : -1];
typedef char verify_widget_instance_selected_index_offset[
	offsetof(struct widget_instance, parameters.list.selected_index) == 0x3C ? 1 : -1];

struct made_tags
{
	/* whose they are, for the log */
	char const *owner;
	/* what is let go when the map's tags go */
	void **blocks;
	long block_count;
	/* the tag table as it was before */
	struct cache_file_tag_instance *original_instances;
	long original_count;
	/* the map's string lists that got a line, as they were before */
	struct { struct string_list *list; void *address; long count; } lengthened[MAXIMUM_LENGTHENED_LISTS];
	long lengthened_count;
	/* something was not there, or there was no room: then nothing is added */
	boolean failed;
	/* the tags, in the order of their names */
	long tags[MAXIMUM_MADE_TAGS];
	long count;
};

/* ---------- prototypes */

/* the tag table with so many more, each named <prefix><name>: widgets, and
from first_text on string lists. Their contents come after (made_tags_define) */
boolean made_tags_begin(struct made_tags *made, char const *owner, char const *prefix, char const *const *names, long count, long first_text);
void made_tags_define(struct made_tags *made, long index, void *definition);
/* nothing failed, and each has its contents */
boolean made_tags_complete(struct made_tags const *made);
/* everything let go, and the table and the map's string lists as they were
(while the map's tags are still there) */
void made_tags_release(struct made_tags *made);
boolean made_tags_have(struct made_tags const *made, long tag_index);

/* (cleared; NULL: no room, and noted) */
void *made_tags_allocate(struct made_tags *made, long size);
void made_tags_reference(struct tag_reference *reference, long group_tag, long tag_index);

/* a map's widget by its name, else NONE (logged, and noted as failed) */
long made_tags_widget_named(struct made_tags *made, char const *name);
struct ui_widget_definition *made_tags_widget_get(long tag_index);
/* a copy of a map's widget */
struct ui_widget_definition *made_tags_widget_copy(struct made_tags *made, long model_tag);
/* the handlers: A and START each running the function (NONE: none) and
opening the widget (NONE: none), with the model's sounds */
boolean made_tags_handlers_set(struct made_tags *made, struct ui_widget_definition *widget,
	struct ui_widget_event_handler_reference const *model, long function, long open_tag);
/* the widget's children: the tags, each at its offset down (else as the
first child is) */
boolean made_tags_children_set(struct made_tags *made, struct ui_widget_definition *widget, long const *tags,
	short const *offsets, long count);
/* its game data function alone, or none (NONE) */
void made_tags_data_function_set(struct made_tags *made, struct ui_widget_definition *widget, short function);

/* the strings as a 'ustr' (UTF-8, as the menus' files have them) */
struct string_list *made_tags_strings(struct made_tags *made, char const *const *strings, long count);
/* a map's string list with one more at its end (the others keep their
numbers): the new one's number, else NONE */
short made_tags_string_append(struct made_tags *made, long list_tag, char const *string);

#endif
