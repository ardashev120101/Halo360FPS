/*
LEVEL_PART_OBJECTS.C: see level_part_objects.h.
*/

#include <stdlib.h>
#include <string.h>

#include "cseries.h"
#include "objects/object_types.h"
#include "scenario/scenario.h"
#include "scenario/scenario_definitions.h"
#include "tag_files/tag_groups.h"
#include "level_part_objects.h"

/* (the part's that was entered last) */
static struct level_part_objects in_use;

typedef char level_part_object_types_assert[
	NUMBER_OF_OBJECT_TYPES <= LEVEL_PART_OBJECT_TYPES ? 1 : -1];

/* whether the game asks about this type at a part's change, and where its placements are */
static struct tag_block *placements_of(short object_type, long *element_size)
{
	struct object_type_definition *definition;

	if (!TEST_FLAG(_object_mask_remove_on_bsp_switch, object_type))
		return NULL;
	definition = object_type_definition_get(object_type);
	if (definition->placement_tag_block_offset == NONE || definition->palette_tag_block_offset == NONE)
		return NULL;
	return scenario_get_object_type_scenario_datums(global_scenario_get(), object_type, element_size);
}

void level_part_objects_make(
	struct bsp3d const *bsp,
	struct level_part_objects *made,
	void (*breathe)(void))
{
	long total = 0, element_size;
	signed char *at;
	short object_type;

	memset(made, 0, sizeof(*made));
	for (object_type = 0; object_type < NUMBER_OF_OBJECT_TYPES; object_type++)
	{
		struct tag_block *placements = placements_of(object_type, &element_size);

		if (placements)
			total += MIN(placements->count, SHORT_MAX);
	}
	if (total <= 0 || !(made->memory = (malloc)((size_t)total)))
		return;
	at = made->memory;
	for (object_type = 0; object_type < NUMBER_OF_OBJECT_TYPES; object_type++)
	{
		struct tag_block *placements = placements_of(object_type, &element_size);
		struct tag_block *palette;
		long index;

		if (!placements)
			continue;
		palette = scenario_get_object_type_scenario_palette(global_scenario_get(), object_type);
		made->answers[object_type] = at;
		made->counts[object_type] = MIN(placements->count, SHORT_MAX);
		for (index = 0; index < made->counts[object_type]; index++)
		{
			*at++ = (signed char)object_type_scenario_object_in_bsp(
				(struct scenario_object_datum *)tag_block_get_element_with_size(placements, index, element_size), palette, bsp);
			if (breathe && !(index & 15))
				breathe();
		}
	}
}

void level_part_objects_use(
	struct level_part_objects const *made)
{
	(free)(in_use.memory);
	if (made)
		in_use = *made;
	else
		memset(&in_use, 0, sizeof(in_use));
}

signed char const *level_part_objects_answers(
	short object_type,
	long count)
{
	return in_use.memory && object_type >= 0 && object_type < LEVEL_PART_OBJECT_TYPES && in_use.answers[object_type] &&
		in_use.counts[object_type] == MIN(count, SHORT_MAX) ? in_use.answers[object_type] : NULL;
}
