/*
OBJECT_SLOTS.C

Halo 360 FPS tick-mt (2026-12-17): the index a new object gets inside the
objects phase's jobs, the same in any order the jobs run and at any thread count. And, since 2026-12-24, the index of a new
prop, what an actor knows of somebody (source/ai/props.c).

Under the shared lock a new object took the first free slot, so when two jobs each made an object (two weapons firing)
which got which index depended on which job took the lock first; the order test (HALO_XENON_TICK_MT_ORDER) showed it
(Blood Gulch, tick 17: two projectiles swapped). Now, while the phase's jobs run with job semantics, the free slots
are listed at the phase's start (in index order) and the job at place p of the phase's list takes, for its c-th new
object, the slot listed at p + places * c: nearby slots for the first object of every job, none shared between jobs.
Its identifier comes from the tick and the slot, not from the array's running count. The claim itself is made under
the lock (the array's counts), and the slot is free unless a job ran past its share: such a job takes a slot from the
top of the list under the lock (counted: the only case left that depends on the order).

The props the same way, by the think's number among the phase's thinks. Two actors that came to know somebody in the same
step had their props swapped by whoever was first, and which prop has which number decides later what is looked at when: on
a30 an elite aimed elsewhere 1,200 steps after two of his squad had noticed the player in one step, so a play kept on a
console could not be played again on the Mac. A prop made by anything but a think comes from the top.

HALO_XENON_TICK_MT_SLOTS=0 turns it off.
*/

#include <stdlib.h>

#include "cseries.h"
#include "memory/data.h"
#include "objects/objects.h"
#include "ai/props.h"
#include "speed/fast_copy.h"

void platform_log(char const *format, ...);
int tick_job_semantics(void);
int tick_job_place(void);
int tick_job_think(void);
int halo_side(void);
long game_time_get(void);
long datum_new_at_index_unguarded(struct data_array *data, long index);
void tick_shared_enter(void);
void tick_shared_leave(void);

static int slots_on = -1;

/* the free places of one list, for one phase. (Without writing all of it each phase: the holes below the array's high-water count are
listed in free_slots; every index from the high-water count up is free and is not listed. The whole array, 8,192 object
headers, scanned and listed each phase took 325 us on the console) */
struct slots
{
	short *free_slots;
	long free_count, places, from_top;
	long hole_count, high_water;
	unsigned long shared_count, overflow_count, taken_count;
	struct
	{
		short place, made;
	} __attribute__((aligned(128))) sides[HALO_SIDES];
};
static struct slots object_slots, prop_slots;

static short slot_at(struct slots const *s, long k)
{
	return k < s->hole_count ? s->free_slots[k] : (short)(s->high_water + (k - s->hole_count));
}

static void slots_list(struct slots *s, struct data_array *data, long place_count)
{
	short index;
	struct datum_header const *header;
	char const *end;

	s->free_count = 0;
	if (!slots_on || !data)
		return;
	if (!s->free_slots)
		s->free_slots = calloc(data->maximum_count, sizeof(*s->free_slots));
	if (!s->free_slots)
		return;
	header = (struct datum_header const *)data->data;
	s->high_water = data->count;
	if (s->high_water > data->maximum_count)
		s->high_water = data->maximum_count;
	end = (char const *)data->data + (long)data->size * s->high_water;
	for (index = 0; index < s->high_water; index++)
	{
		fast_ask_ahead(header, data->size, end);
		if (!header->identifier)
			s->free_slots[s->free_count++] = index;
		header = (struct datum_header const *)((char const *)header + data->size);
	}
	s->hole_count = s->free_count;
	s->free_count += data->maximum_count - s->high_water;
	s->places = place_count > 0 ? place_count : 1;
	s->from_top = 0;
	for (index = 0; index < HALO_SIDES; index++)
		s->sides[index].place = -1;
}

/* the phase begins (1, with its number of places, and how many of them are thinks) or ends (0); the game's thread */
void object_slots_phase(int begin, long place_count, long think_count)
{
	if (slots_on < 0)
		slots_on = !(getenv("HALO_XENON_TICK_MT_SLOTS") && getenv("HALO_XENON_TICK_MT_SLOTS")[0] == '0');
	object_slots.free_count = prop_slots.free_count = 0;
	if (!begin)
		return;
	slots_list(&object_slots, object_header_data, place_count);
	if (think_count > 0)
		slots_list(&prop_slots, prop_data, think_count);
}

static long slot_identifier(short absolute_index)
{
	unsigned long x = (unsigned long)game_time_get() * 0x9e3779b9ul ^ (unsigned long)absolute_index * 0x85ebca6bul;

	x ^= x >> 15;
	x *= 0x2c1b3c6dul;
	x ^= x >> 12;
	return (long)((x & 0x7fff) | 0x8000);
}

/* a place for the job at this one of the phase's (below 0: none of them); its index, or NONE when there is none left */
static long slots_take(struct slots *s, struct data_array *data, int side, int place)
{
	long k, result = NONE;

	if (s->sides[side].place != place)
	{
		s->sides[side].place = (short)place;
		s->sides[side].made = 0;
	}
	k = place < 0 ? s->free_count : place + s->places * s->sides[side].made++;
	tick_shared_enter();
	if (k < s->free_count - s->from_top)
	{
		short absolute_index = slot_at(s, k);

		result = datum_new_at_index_unguarded(data, (slot_identifier(absolute_index) << 16) | absolute_index);
		if (result != NONE)
			s->shared_count++;
	}
	/* (past its share, or its slot taken by another's overflow: from the top of the list) */
	while (result == NONE && s->from_top < s->free_count)
	{
		short absolute_index = slot_at(s, s->free_count - 1 - s->from_top++);

		result = datum_new_at_index_unguarded(data, (slot_identifier(absolute_index) << 16) | absolute_index);
		if (result != NONE)
			s->overflow_count++;
		else
			s->taken_count++;
	}
	tick_shared_leave();
	return result;
}

/* a new object's header, for object_header_new while the phase's jobs run: the index, or NONE when this is not the
case (the caller then takes one as before); *made 1 when a header was claimed */
long object_slots_new(struct data_array *data, int *made)
{
	int side, place;

	*made = 0;
	if (!object_slots.free_count || data != object_header_data || !tick_job_semantics() ||
		(side = halo_side()) >= HALO_SIDES || side == 1 || (place = tick_job_place()) < 0)
		return NONE;
	*made = 1;
	return slots_take(&object_slots, data, side, place);
}

/* a new prop, for source/ai/props.c, the same way */
long prop_slots_new(int *made)
{
	int side;

	*made = 0;
	if (!prop_slots.free_count || !tick_job_semantics() || (side = halo_side()) >= HALO_SIDES || side == 1 || tick_job_place() < 0)
		return NONE;
	*made = 1;
	return slots_take(&prop_slots, prop_data, side, tick_job_think());
}

/* for the "tick jobs" line */
void object_slots_counts(unsigned long shared[2], unsigned long overflow[2])
{
	struct slots *const lists[2] = { &object_slots, &prop_slots };
	int list;

	for (list = 0; list < 2; list++)
	{
		shared[list] = lists[list]->shared_count;
		overflow[list] = lists[list]->overflow_count;
		lists[list]->shared_count = lists[list]->overflow_count = lists[list]->taken_count = 0;
	}
}
