/*
TICK_CARRIED.C

Halo 360 FPS tick-mt (2026-12-22): what a unit carries is updated in its carrier's job.

A weapon put away, or a pickup kept for later, hangs on nothing while it is carried, so the objects phase's list holds it as a
root of its own. But its carrier's update puts it in the carrier's hand, drops it or uses it up. With a job for each, two threads
had one weapon in their hands at once, most of all where a script places soldiers: a soldier's first update readies the rifle
whose own first update ran beside it. Where both wrote its flags one change was lost: a rifle came to hang on its soldier without
being in his list, and lived on when he was deleted (a light then asked after a soldier who was gone), or it stayed in the
clusters' lists while he held it. The Pillar of Autumn hung or crashed, in three ways (halo_dd72 to dd76). The phase's shared
lock is no help here: a weapon's own job writes its own weapon without it.

So what is carried has no job of its own. It has its turn in its carrier's job, before the carrier or after it as the original
loop would have come to it, by index. One whose carrier has no turn in the list (he is inactive, or a rider, who comes after the
jobs) is a root like any other: nobody else touches it meanwhile.
*/

#include <stdlib.h>
#include <string.h>

#include "cseries.h"
#include "objects/objects.h"
#include "items/items.h"
#include "units/units.h"
#include "tick_carried.h"
#include "tick_jobs.h"
#include "object_links.h"

void platform_log(char const *format, ...);

#define ABSOLUTE(index) DATUM_INDEX_TO_ABSOLUTE_INDEX(index)

static struct
{
	int most;              /* roots, and absolute indices, there is room for */
	int count;             /* noted, by index */
	long *noted;
	long *noted_at;        /* by absolute index: the one noted there last (any list) */
	short *carrier_root;   /* by absolute index of a noted one: the root its carrier hangs on, -1 none found */
	short *place_of;       /* by absolute index of a root: its place in the list */
	short *first;          /* by place */
	short *next;           /* by absolute index */
} carried;

void tick_carried_begin(int most_roots)
{
	carried.count = 0;
	if (carried.most >= most_roots)
		return;
	/* (once, on the game's thread, on the heap: the console's program has little room) */
	carried.noted = calloc(most_roots, sizeof(*carried.noted));
	carried.noted_at = calloc(most_roots, sizeof(*carried.noted_at));
	carried.carrier_root = calloc(most_roots, sizeof(*carried.carrier_root));
	carried.place_of = calloc(most_roots, sizeof(*carried.place_of));
	carried.first = calloc(most_roots, sizeof(*carried.first));
	carried.next = calloc(most_roots, sizeof(*carried.next));
	if (!carried.noted || !carried.noted_at || !carried.carrier_root || !carried.place_of || !carried.first || !carried.next)
		platform_log("tick jobs: no room to pair what units carry with their carriers: each has a job of its own");
	else
		carried.most = most_roots;
}

int tick_carried_count(void)
{
	return carried.count;
}

int tick_carried_note(struct object_header_datum const *header, long object_index)
{
	long absolute = ABSOLUTE(object_index);

	if (object_links_mode == 2 || !TEST_FLAG(_object_mask_item, header->type) ||
		!TEST_FLAG(((struct item_datum const *)header->datum)->item.flags, _item_attached_to_unit_bit) ||
		absolute >= carried.most || carried.count >= carried.most)
		return 0;
	carried.noted[carried.count++] = object_index;
	carried.noted_at[absolute] = object_index;
	carried.carrier_root[absolute] = -1;
	return 1;
}

/* who carries what was noted: every unit's weapons and its pickup, by their whole number (a slot can still name one that is gone) */
static void find_carriers(void)
{
	struct object_header_datum const *header = (struct object_header_datum const *)object_header_data->data;
	int i, slot;

	for (i = 0; i < object_header_data->count; i++, header++)
	{
		struct unit_datum const *unit = (struct unit_datum const *)header->datum;

		if (!header->identifier || !TEST_FLAG(_object_mask_unit, header->type))
			continue;
		for (slot = 0; slot <= MAXIMUM_WEAPONS_PER_UNIT; slot++)
		{
			long item = slot < MAXIMUM_WEAPONS_PER_UNIT ? unit->unit.weapon_object_indices[slot] : unit->unit.equipment_object_index;

			if (item != NONE && ABSOLUTE(item) < carried.most && carried.noted_at[ABSOLUTE(item)] == item)
				carried.carrier_root[ABSOLUTE(item)] = tick_root_of(DATUM_INDEX_NEW(i, header->identifier));
		}
	}
}

int tick_carried_give(long *roots, int root_count)
{
	const int listed = root_count;
	int i;

	if (!carried.count)
		return root_count;
	find_carriers();
	for (i = 0; i < listed; i++)
	{
		carried.first[i] = -1;
		if (ABSOLUTE(roots[i]) < carried.most)
			carried.place_of[ABSOLUTE(roots[i])] = (short)i;
	}
	/* (from the last to the first: each place's come out by index) */
	for (i = carried.count - 1; i >= 0; i--)
	{
		const long absolute = ABSOLUTE(carried.noted[i]);
		const short root = carried.carrier_root[absolute];
		const int place = root >= 0 && root < carried.most ? carried.place_of[root] : -1;

		if (place >= 0 && place < listed && ABSOLUTE(roots[place]) == root)
		{
			carried.next[absolute] = carried.first[place];
			carried.first[place] = (short)absolute;
		}
		else
			carried.carrier_root[absolute] = -1;
	}
	/* (there is room: the list and what was noted come to no more than its most, tick_jobs.c) */
	for (i = 0; i < carried.count; i++)
		if (carried.carrier_root[ABSOLUTE(carried.noted[i])] < 0 && root_count < carried.most)
		{
			carried.first[root_count] = -1;
			roots[root_count++] = carried.noted[i];
		}
	return root_count;
}

short tick_carried_first(int place)
{
	return carried.count ? carried.first[place] : -1;
}

short tick_carried_next(short absolute_index)
{
	return carried.next[absolute_index];
}
