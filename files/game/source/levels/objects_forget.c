/*
OBJECTS_FORGET.C: see objects_forget.h.
*/
#include <stdlib.h>
#include <string.h>

#include "cseries.h"
#include "objects/objects.h"
#include "units/units.h"
#include "items/projectiles_callbacks.h"
#include "objects_forget.h"

extern void platform_log(const char *format, ...);

static struct
{
	boolean open, noted;
	long in_a_row;                                /* objects deleted since the last change */
	unsigned long held[(MAXIMUM_OBJECTS_PER_MAP + 31) / 32];   /* the numbers noted, by their place in the table */
	unsigned long left_out, looked_for;
} forget;

void objects_forget_begin(void)
{
	forget.open = TRUE;
	objects_forget_changed();
}

void objects_forget_changed(void)
{
	forget.noted = FALSE;
	forget.in_a_row = 0;
}

void objects_forget_end(void)
{
	forget.open = FALSE;
}

void objects_forget_note(long object_index)
{
	if (object_index != NONE)
	{
		const unsigned long place = (unsigned long)DATUM_INDEX_TO_ABSOLUTE_INDEX(object_index) % MAXIMUM_OBJECTS_PER_MAP;

		forget.held[place / 32] |= 1ul << (place % 32);
	}
}

static boolean is_held(long object_index)
{
	const unsigned long place = (unsigned long)DATUM_INDEX_TO_ABSOLUTE_INDEX(object_index) % MAXIMUM_OBJECTS_PER_MAP;

	return (forget.held[place / 32] >> (place % 32) & 1) != 0;
}

static void note_all(void)
{
	struct object_iterator iterator;
	struct object_datum *object;

	memset(forget.held, 0, sizeof(forget.held));
	object_iterator_new(&iterator, _object_mask_unit | _object_mask_projectile, 0);
	while ((object = (struct object_datum *)object_iterator_next(&iterator)) != NULL)
	{
		objects_forget_note(object->object.umbrella_shield_object_index);
		if (TEST_FLAG(_object_mask_unit, object->object.type))
			unit_note_held_objects(iterator.index);
		else
			projectile_note_held_objects(iterator.index);
	}
}

int objects_forget_look_for(long deleted_object_index)
{
	if (!forget.open || !forget.in_a_row++)
		return TRUE;
	if (!forget.noted)
		note_all(), forget.noted = TRUE;
	if (is_held(deleted_object_index))
		return TRUE;
	return FALSE;
}
