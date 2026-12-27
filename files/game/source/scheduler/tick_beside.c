/*
TICK_BESIDE.C

Halo 360 FPS tick-mt (2026-12-22): soldiers who stand in one place are updated one after another.

A soldier's move looks at who is in his way, and where another stands in his own place he steps on top of him, up to 0.36 in a
step. In the original loop the first of two on one spot steps up and the second, whose turn comes later, finds his place free.
With a job for each, both found the other there, both stepped up, and both found the other there again at the next step. The
Pillar of Autumn's opening film places its runners in pairs on two spots (tank_run_1, tank_run_2): each pair rose to nine units
and fell, four of eight to their death (seen in play; in every build from halo_dd61 on, when the first updates of new objects
became jobs, which until then had set the two apart). A script's object_teleport onto someone else's spot does the same at any time.

So the bipeds of the phase's list who stand in one another's place have one job, the first one's by index: he has his turn, then
the others by index, as the original loop would have come to them. And each sees the others where they are by then: a job sees
what is not its own as it was when the phase began (object_nodes_phase.c), so those of one job count as its own
(tick_beside_together). Those who only touch are set apart sideways, side by side or not, and keep their own jobs.

And the machines that turn one group (since 2026-12-25). Such a machine turns on by itself, writes how far it is into its group, and is
drawn to whatever stands there (device_machines.c, devices.c). In the original loop each comes upon what the one before it has just written,
and so the holo panels in The Silent Cartographer's map room, 119 machines in one group, two thirds of them without a speed of their
own, hold each other still. With a job for each, every one was drawn to what the last of the step before had written, and which one that
was hung on the threads: the panels turned, or went to and fro (found by a review of the code; no test had been in that room). So all
devices of a group that a machine turns have one job, those that only follow it, too.
*/

#include <stdlib.h>
#include <string.h>

#include "cseries.h"
#include "objects/objects.h"
#include "units/units.h"
#include "units/bipeds.h"
#include "units/biped_definitions.h"
#include "devices/device_machines.h"
#include "tick_beside.h"

void platform_log(char const *format, ...);

#define BIPEDS 256                  /* looked at in one list; more are left as they are, and said */
#define IN_ONE_PLACE 0.75f          /* of the two widths: nearer than this they stand in one another. Those the moves have set
                                       apart are a whole one away */
#define DEVICES 512                 /* of the groups that a machine turns, in one list; more have jobs of their own, and are said */
#define GROUPS 1024                 /* of doors and lifts (devices.c) */

static struct
{
	int most, found;                /* places there is room for; whether the last list had any */
	short *first, *next;            /* by place */
	short *group;                   /* by a root's absolute index: 1 + the first one's place; 0: he stands alone */
	short marked[256];              /* whose are not 0 */
	int marked_count;
	unsigned long lists, groups, soldiers, devices;   /* since the last line */
} beside;

static struct { float x, y, z, width, height; short place, group; } bipeds[BIPEDS];
static struct { short place, group; } devices[DEVICES];

static int bipeds_of(long const *roots, int count)
{
	int found = 0, place, left_out = 0;

	for (place = 0; place < count; place++)
	{
		struct object_header_datum const *header = object_header_get(roots[place]);
		struct biped_datum const *biped;
		struct biped_definition const *definition;

		if (header->type != _object_type_biped)
			continue;
		biped = (struct biped_datum const *)header->datum;
		/* (the dead stand in nobody's way) */
		if (TEST_FLAG(biped->object.damage_flags, _object_dead_bit))
			continue;
		if (found == BIPEDS)
		{
			left_out++;
			continue;
		}
		definition = biped_definition_get(biped->definition_index);
		bipeds[found].x = biped->object.position.x;
		bipeds[found].y = biped->object.position.y;
		bipeds[found].z = biped->object.position.z;
		bipeds[found].width = definition->biped.collision_radius;
		bipeds[found].height = definition->biped.collision_height_standing;
		bipeds[found].place = bipeds[found].group = (short)place;
		found++;
	}
	if (left_out)
	{
		static int said;

		if (!said++)
			platform_log("tick jobs: %d bipeds in one list, %d of them not looked at for who stands in whose place", found + left_out,
				left_out);
	}
	return found;
}

/* the list's devices in whose group a machine of the list writes how far it has turned: those that turn it, and those that go by it. (One whose way is in one such group and whose power is in
another goes with the first) */
static int devices_of(long const *roots, int count)
{
	static unsigned char turned[GROUPS];   /* by group; 0 between two lists */
	int found = 0, place, turners = 0, left_out = 0;

	for (place = 0; place < count; place++)
		if (object_header_get(roots[place])->type == _object_type_machine)
		{
			const short group = machine_port_group_it_turns(roots[place]);

			if (group >= 0 && group < GROUPS)
				turned[group] = 1, turners++;
		}
	for (place = 0; turners && place < count; place++)
	{
		struct object_header_datum const *header = object_header_get(roots[place]);
		struct _device_datum const *device = &((struct device_datum const *)header->datum)->device;
		short group;

		if (!TEST_FLAG(_object_mask_device, header->type))
			continue;
		group = device->position_group_index;
		if (group < 0 || group >= GROUPS || !turned[group])
			group = device->power_group_index;
		if (group < 0 || group >= GROUPS || !turned[group])
			continue;
		if (found == DEVICES)
		{
			left_out++;
			continue;
		}
		devices[found].place = (short)place;
		devices[found++].group = group;
	}
	if (turners)
		memset(turned, 0, sizeof(turned));
	if (left_out)
	{
		static int said;

		if (!said++)
			platform_log("tick jobs: FAULT: %d devices in one list are of groups that a machine turns, %d of them not looked at for whom they follow", found + left_out, left_out);
	}
	return found;
}

/* two groups are one from here on, the one of the lower place's name */
static void join(int count, short one, short other)
{
	const short kept = MIN(one, other), gone = MAX(one, other);
	int i;

	for (i = 0; i < count; i++)
		if (bipeds[i].group == gone)
			bipeds[i].group = kept;
}

static void mark(long object_index, short first)
{
	const long absolute = DATUM_INDEX_TO_ABSOLUTE_INDEX(object_index);

	/* (there is room: no more are looked at than it holds) */
	if (absolute >= 0 && absolute < beside.most && beside.marked_count < (int)NUMBEROF(beside.marked))
	{
		beside.group[absolute] = (short)(first + 1);
		beside.marked[beside.marked_count++] = (short)absolute;
	}
}

/* those of one such group: each after the one before it in the list */
static void devices_in_turn(int found)
{
	static short last[GROUPS];   /* by group: 1 + the place of the last one so far; 0 between two lists */
	int i;

	for (i = 0; i < found; i++)
	{
		const short place = devices[i].place, before = last[devices[i].group];

		if (before)
		{
			beside.first[place] = beside.first[before - 1];
			beside.next[before - 1] = place;
			beside.devices++;
		}
		last[devices[i].group] = (short)(place + 1);
	}
	for (i = 0; i < found; i++)
		last[devices[i].group] = 0;
}

void tick_beside_find(long const *roots, int count, int most)
{
	static int planted = -1;
	int found, of_turned_groups, i, j, any = 0;

	/* (HALO_XENON_TICK_BESIDE=0, for a test: the fault this file is for, back again) */
	if (planted < 0)
		planted = getenv("HALO_XENON_TICK_BESIDE") && getenv("HALO_XENON_TICK_BESIDE")[0] == '0';
	if (planted)
		return;
	beside.found = 0;
	for (i = 0; i < beside.marked_count; i++)
		beside.group[beside.marked[i]] = 0;
	beside.marked_count = 0;
	if (beside.most < most)
	{
		/* (once, on the game's thread, on the heap: the console's program has little room) */
		beside.first = calloc(most, sizeof(*beside.first));
		beside.next = calloc(most, sizeof(*beside.next));
		beside.group = calloc(most, sizeof(*beside.group));
		if (!beside.first || !beside.next || !beside.group)
		{
			platform_log("tick jobs: no room to tell who stands in whose place: each has a job of his own");
			return;
		}
		beside.most = most;
	}
	found = bipeds_of(roots, count);
	for (i = 0; i < found; i++)
		for (j = i + 1; j < found; j++)
		{
			const float x = bipeds[i].x - bipeds[j].x, y = bipeds[i].y - bipeds[j].y, z = bipeds[i].z - bipeds[j].z;
			const float near = IN_ONE_PLACE * (bipeds[i].width + bipeds[j].width);
			const float height = MAX(bipeds[i].height, bipeds[j].height);

			if (x * x + y * y < near * near && z < height && z > -height && bipeds[i].group != bipeds[j].group)
			{
				join(found, bipeds[i].group, bipeds[j].group);
				any = 1;
			}
		}
	of_turned_groups = devices_of(roots, count);
	if (!any && of_turned_groups < 2)
		return;
	for (i = 0; i < count; i++)
	{
		beside.first[i] = (short)i;
		beside.next[i] = -1;
	}
	devices_in_turn(of_turned_groups);
	for (i = 0; any && i < found; i++)
	{
		const short first = bipeds[i].group;
		short last;

		if (first == bipeds[i].place)
			continue;
		beside.first[bipeds[i].place] = first;
		for (last = first; beside.next[last] >= 0; last = beside.next[last])
			;
		if (last == first)
		{
			beside.groups++;
			mark(roots[first], first);
		}
		beside.next[last] = bipeds[i].place;
		mark(roots[bipeds[i].place], first);
		beside.soldiers++;
	}
	beside.found = 1;
	beside.lists += any;
}

void tick_beside_forget(void)
{
	beside.found = 0;
}

int tick_beside_first(int place)
{
	return beside.found ? beside.first[place] : place;
}

int tick_beside_next(int place)
{
	return beside.found ? beside.next[place] : -1;
}

int tick_beside_together(short root, short other)
{
	return beside.found && root >= 0 && other >= 0 && root < beside.most && other < beside.most && beside.group[root] &&
		beside.group[root] == beside.group[other];
}

void tick_beside_line(void)
{
	if (beside.lists)
		platform_log("tick jobs: in one place: in %lu lists, %lu groups, %lu soldiers had their turn in another's job", beside.lists,
			beside.groups, beside.soldiers);
	if (beside.devices)
		platform_log("tick jobs: %lu devices of groups that a machine turns had their turn after another of the group, in one job", beside.devices);
	beside.lists = beside.groups = beside.soldiers = beside.devices = 0;
}
