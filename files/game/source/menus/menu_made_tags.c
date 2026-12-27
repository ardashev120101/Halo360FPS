/*
MENU_MADE_TAGS.C

Halo 360 FPS: tags of our own beside the Xbox menus' (menu_made_tags.h).
*/

#include "cseries.h"
#include "menu_made_tags.h"

#include <stdlib.h>
#include <string.h>

/* the platform layer's and the port's */
void platform_log(char const *format, ...);
long halo_menus_utf16(char const *utf8, unsigned short *out, long capacity);
void *cache_files_tag_instances(long *count);
void cache_files_set_tag_instances(void *instances, long count);
char *tag_get_name(long tag_index);

/* ---------- public code */

void *made_tags_allocate(struct made_tags *made, long size)
{
	void *block = malloc(size > 0 ? size : 1);
	void **blocks;

	if (!block)
	{
		made->failed = TRUE;
		return NULL;
	}
	memset(block, 0, size > 0 ? size : 1);
	blocks = realloc(made->blocks, (made->block_count + 1) * sizeof(*blocks));
	if (!blocks)
	{
		free(block);
		made->failed = TRUE;
		return NULL;
	}
	made->blocks = blocks;
	made->blocks[made->block_count++] = block;
	return block;
}

void made_tags_reference(struct tag_reference *reference, long group_tag, long tag_index)
{
	reference->group_tag = group_tag;
	reference->name = tag_index == NONE ? "" : tag_get_name(tag_index);
	reference->name_length = (long)strlen(reference->name);
	reference->index = tag_index;
}

struct ui_widget_definition *made_tags_widget_get(long tag_index)
{
	return tag_index == NONE ? NULL : tag_get(UI_WIDGET_DEFINITION_TAG, tag_index);
}

/* a map's widget by its name, else NONE (logged, which fails the build) */
long made_tags_widget_named(struct made_tags *made, char const *name)
{
	long tag_index = tag_loaded(UI_WIDGET_DEFINITION_TAG, name);

	if (tag_index == NONE)
	{
		platform_log("%s: ui.map has no widget %s", made->owner, name);
		made->failed = TRUE;
	}
	return tag_index;
}

/* a copy of a map's widget (NULL: the build failed) */
struct ui_widget_definition *made_tags_widget_copy(struct made_tags *made, long model_tag)
{
	struct ui_widget_definition const *model = made_tags_widget_get(model_tag);
	struct ui_widget_definition *copy = model ? made_tags_allocate(made, sizeof(*copy)) : NULL;

	if (copy)
		memcpy(copy, model, sizeof(*copy));
	return copy;
}

/* the strings as a 'ustr' (UTF-8, as the menus' files have them) */
struct string_list *made_tags_strings(struct made_tags *made, char const *const *strings, long count)
{
	struct string_list *list = made_tags_allocate(made, sizeof(*list));
	struct string_list_entry *entries = made_tags_allocate(made, count * sizeof(*entries));
	long index;

	if (!list || !entries)
		return NULL;
	list->strings.count = count;
	list->strings.address = entries;
	for (index = 0; index < count; index++)
	{
		long capacity = (long)strlen(strings[index]) * 2 + 2;
		unsigned short *characters = made_tags_allocate(made, capacity * (long)sizeof(unsigned short));

		if (!characters)
			return NULL;
		entries[index].string.size = halo_menus_utf16(strings[index], characters, capacity) *
			(long)sizeof(unsigned short);
		entries[index].string.address = characters;
	}
	return list;
}

/* a map's string list with one more string at its end (its others keep
their numbers): the new string's number, else NONE */
short made_tags_string_append(struct made_tags *made, long list_tag, char const *string)
{
	struct string_list *list = list_tag == NONE ? NULL : tag_get(UNICODE_STRING_LIST_TAG, list_tag);
	struct string_list *one = made_tags_strings(made, &string, 1);
	struct string_list_entry *entries;
	long count;

	if (!list || !one)
		return NONE;
	count = list->strings.count;
	entries = made_tags_allocate(made, (count + 1) * (long)sizeof(*entries));
	if (!entries || made->lengthened_count >= MAXIMUM_LENGTHENED_LISTS)
	{
		made->failed = TRUE;
		return NONE;
	}
	made->lengthened[made->lengthened_count].list = list;
	made->lengthened[made->lengthened_count].address = list->strings.address;
	made->lengthened[made->lengthened_count++].count = count;
	if (count)
		memcpy(entries, list->strings.address, count * sizeof(*entries));
	entries[count] = *(struct string_list_entry *)one->strings.address;
	list->strings.address = entries;
	list->strings.count = count + 1;
	return (short)count;
}

/* the handlers: each of the events A and Start running the function (NONE:
none) and opening the widget (NONE: none), with the model's sounds */
boolean made_tags_handlers_set(struct made_tags *made, struct ui_widget_definition *widget,
	struct ui_widget_event_handler_reference const *model, long function, long open_tag)
{
	static short const events[] = { _menu_event_a, _menu_event_start };
	struct ui_widget_event_handler_reference *handlers = made_tags_allocate(made, NUMBEROF(events) * sizeof(*handlers));
	long index;

	if (!handlers)
		return FALSE;
	for (index = 0; index < (long)NUMBEROF(events); index++)
	{
		if (model)
			handlers[index] = *model;
		handlers[index].event_type = events[index];
		handlers[index].flags = 0;
		handlers[index].function = 0;
		handlers[index].script[0] = 0;
		if (function != NONE)
		{
			handlers[index].flags |= FLAG(_menu_handler_run_function_bit);
			handlers[index].function = (short)function;
		}
		made_tags_reference(&handlers[index].widget_tag, UI_WIDGET_DEFINITION_TAG, open_tag);
		if (open_tag != NONE)
			handlers[index].flags |= FLAG(_menu_handler_open_widget_bit);
	}
	widget->event_handlers.count = NUMBEROF(events);
	widget->event_handlers.address = handlers;
	return TRUE;
}

/* the widget's children: the tags, each at its offset (the model's other
fields, the first child's) */
boolean made_tags_children_set(struct made_tags *made, struct ui_widget_definition *widget, long const *tags,
	short const *offsets, long count)
{
	struct ui_widget_child_reference const *model = widget->child_widgets.address;
	struct ui_widget_child_reference *children = made_tags_allocate(made, count * sizeof(*children));
	long index;

	if (!children || !widget->child_widgets.count)
		return FALSE;
	for (index = 0; index < count; index++)
	{
		children[index] = model[0];
		children[index].name[0] = 0;
		children[index].vertical_offset = offsets[index];
		made_tags_reference(&children[index].widget_tag, UI_WIDGET_DEFINITION_TAG, tags[index]);
	}
	widget->child_widgets.count = count;
	widget->child_widgets.address = children;
	return TRUE;
}

void made_tags_data_function_set(struct made_tags *made, struct ui_widget_definition *widget, short function)
{
	struct ui_widget_game_data_input_reference *input;

	widget->game_data_inputs.count = 0;
	widget->game_data_inputs.address = NULL;
	if (function == NONE)
		return;
	input = made_tags_allocate(made, sizeof(*input));
	if (!input)
		return;
	input->function = function;
	widget->game_data_inputs.count = 1;
	widget->game_data_inputs.address = input;
}

boolean made_tags_begin(struct made_tags *made, char const *owner, char const *prefix, char const *const *names, long count, long first_text)
{
	struct cache_file_tag_instance *instances, *grown;
	long existing, index, salt = 0;

	memset(made, 0, sizeof(*made));
	made->owner = owner;
	made->failed = TRUE;
	instances = cache_files_tag_instances(&existing);
	if (!instances || existing < 0 || count > MAXIMUM_MADE_TAGS || existing > UNSIGNED_SHORT_MAX - count)
		return FALSE;
	made->failed = FALSE;
	grown = made_tags_allocate(made, (existing + count) * (long)sizeof(*grown));
	if (!grown)
		return FALSE;
	memcpy(grown, instances, existing * sizeof(*grown));
	for (index = 0; index < existing; index++)
	{
		long instance_salt = (unsigned long)instances[index].tag_index >> 16;

		if (instance_salt > salt)
			salt = instance_salt;
	}
	made->count = count;
	for (index = 0; index < count; index++)
	{
		struct cache_file_tag_instance *instance = &grown[existing + index];
		char *name = made_tags_allocate(made, (long)(strlen(prefix) + strlen(names[index]) + 1));

		if (!name)
			return FALSE;
		strcpy(name, prefix);
		strcat(name, names[index]);
		made->tags[index] = ((salt + 1 + index) << 16) | (existing + index);
		instance->group_tag = index >= first_text ? UNICODE_STRING_LIST_TAG : UI_WIDGET_DEFINITION_TAG;
		instance->parent_group_tags[0] = NONE;
		instance->parent_group_tags[1] = NONE;
		instance->tag_index = made->tags[index];
		instance->name = name;
		instance->base_address = NULL;
	}
	made->original_instances = instances;
	made->original_count = existing;
	cache_files_set_tag_instances(grown, existing + count);
	return TRUE;
}

void made_tags_define(struct made_tags *made, long index, void *definition)
{
	long count;
	struct cache_file_tag_instance *instances = cache_files_tag_instances(&count);

	if (!definition)
		made->failed = TRUE;
	if (made->original_instances && index >= 0 && index < made->count)
		instances[made->original_count + index].base_address = definition;
}

boolean made_tags_complete(struct made_tags const *made)
{
	long count, index;
	struct cache_file_tag_instance const *instances = cache_files_tag_instances(&count);

	for (index = 0; index < made->count && !made->failed; index++)
		if (!instances[made->original_count + index].base_address)
			return FALSE;
	return made->original_instances && !made->failed;
}

void made_tags_release(struct made_tags *made)
{
	long index;

	/* (the last first: one list may have got two) */
	for (index = made->lengthened_count - 1; index >= 0; index--)
	{
		made->lengthened[index].list->strings.address = made->lengthened[index].address;
		made->lengthened[index].list->strings.count = made->lengthened[index].count;
	}
	if (made->original_instances)
		cache_files_set_tag_instances(made->original_instances, made->original_count);
	for (index = 0; index < made->block_count; index++)
		free(made->blocks[index]);
	if (made->blocks)
		free(made->blocks);
	memset(made, 0, sizeof(*made));
}

boolean made_tags_have(struct made_tags const *made, long tag_index)
{
	long index;

	for (index = 0; index < made->count; index++)
		if (tag_index != NONE && made->tags[index] == tag_index)
			return TRUE;
	return FALSE;
}
