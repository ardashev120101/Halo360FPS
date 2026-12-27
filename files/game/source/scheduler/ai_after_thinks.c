/*
AI_AFTER_THINKS.C

Halo 360 FPS tick-mt (2026-12-22): what an actor's think does to what is not its own, done once all have thought.

The actors' thinks run side by side, each a job (tick_jobs.c tick_actors_run). What an actor knows and wants is its job's alone,
so no think needs a lock for it. But now and then a think reaches further: it ends its squad's timer, for which the others of the
squad ask in their own thinks, and every actor of the squad is given a memory of the players; it changes encounter, and the encounters' lists of actors, linked through the actors, change; it
walks out of a conversation, which ends for the others too; a script of the level is woken by its command list; it takes the
firing position another actor holds, who stops where he is. Done inside the think, that writes what another think is just using:
two threads deleted one prop at once, and The Pillar of Autumn crashed (halo_dd80, tick 20310); the others were found by reading
everything a think can reach. The timer itself was still ended inside the think until 2026-12-23
(found in the list of every write to a record that is not the caller's own).

So each is noted in the think and done by the game's thread after all of them, in the order the thinks are listed in, as the
original game would have come to them one after another. So is a grenade (2026-12-23, found by the byte check): when an encounter threw its
last one is one number for all of it, and two who each saw that none had been thrown yet threw at once. And one who climbs into a vehicle (2026-12-23;
it was done in his think, under the step's lock): he hung on it before he had his seat, and two who wanted one seat had it by chance. In the original, too, the
rest of his think knows nothing of the seat: that is asked at the beginning of the next (actor_input_update). And an infection form that lets go of a dead victim
(2026-12-23, by reading): the list of all that hangs on him was cut while others may have walked along it; it runs on one step later. What the thinking actor itself has to know at once it is told at once, by
the caller. An actor or conversation that is gone by then is passed over. When a thread's part of the queue is full the thing is
left out and counted, never done at once: that is the very fault this file is for.
*/

#include <stdlib.h>
#include <string.h>

#include "cseries.h"
#include "memory/data.h"
#include "ai/actors.h"
#include "ai/actions.h"
#include "ai/ai_communication.h"
#include "ai/encounters.h"
#include "objects/objects.h"
#include "units/units.h"
#include "phase_queue.h"
#include "ai_after_thinks.h"
#include "devices/devices.h"

void platform_log(char const *format, ...);
int tick_job_semantics(void);
void hs_wake_thread(long thread_index);

/* (encounters.c's own, as each user of it names it) */
struct encounter_actor_iterator
{
	long encounter_index;
	long index;
	long next_index;
};

enum { LATER_END_SQUAD_TIMER, LATER_CHANGE_ENCOUNTER, LATER_FINISH_CONVERSATION, LATER_WAKE_SCRIPT, LATER_TAKE_POSITION, LATER_ENTER_SEAT, LATER_GRENADE, LATER_LET_GO, LATER_OPEN, LATER_DOORS, LATER_KINDS };

struct later
{
	struct phase_queue_record header;
	short kind, number;
	long first, second;
};

static struct phase_queue later_queue = { sizeof(struct later), 256 };
static unsigned long done[LATER_KINDS], gone, positions_lost, seats_lost, grenades_kept, left_out, left_out_told;

/* 1: noted, or left out for want of room; 0: this is no job's */
static int later_add(short kind, long first, long second, short number)
{
	const unsigned long full = later_queue.full;
	struct later *later;

	if (!tick_job_semantics())
		return 0;
	later = phase_queue_add(&later_queue);
	if (!later)
	{
		/* (no place in the phase, or no memory for the queue: not a job after all) */
		if (__atomic_load_n(&later_queue.full, __ATOMIC_RELAXED) == full)
			return 0;
		__sync_fetch_and_add(&left_out, 1);
		return 1;
	}
	later->kind = kind;
	later->first = first;
	later->second = second;
	later->number = number;
	return 1;
}

int ai_later_end_squad_timer(long encounter_index, short squad_index)
{
	return later_add(LATER_END_SQUAD_TIMER, encounter_index, NONE, squad_index);
}

int ai_later_change_encounter(long actor_index, long encounter_index, short squad_index)
{
	return later_add(LATER_CHANGE_ENCOUNTER, actor_index, encounter_index, squad_index);
}

int ai_later_finish_conversation(long conversation_index)
{
	return later_add(LATER_FINISH_CONVERSATION, conversation_index, NONE, 0);
}

int ai_later_wake_script(long thread_index)
{
	return later_add(LATER_WAKE_SCRIPT, thread_index, NONE, 0);
}

int ai_later_take_firing_position(long actor_index, short firing_position_index)
{
	return later_add(LATER_TAKE_POSITION, actor_index, NONE, firing_position_index);
}

int ai_later_enter_seat(long unit_index, long vehicle_index, short seat_index)
{
	return later_add(LATER_ENTER_SEAT, unit_index, vehicle_index, seat_index);
}

int ai_later_throw_grenade(long actor_index)
{
	return later_add(LATER_GRENADE, actor_index, NONE, 0);
}

int ai_later_let_go(long unit_index)
{
	return later_add(LATER_LET_GO, unit_index, NONE, 0);
}

int ai_later_open_vehicle(long vehicle_index)
{
	return later_add(LATER_OPEN, vehicle_index, NONE, 0);
}

int ai_later_doors(short group_index, float value)
{
	union { float value; long bits; } wanted;

	wanted.value = value;
	return later_add(LATER_DOORS, wanted.bits, NONE, group_index);
}

/* whoever else of the encounter holds the position loses it: he who had it before, and one who took it in the same step but
comes later in the order, whose own turn here then finds that he has it no more */
static void take_position(long actor_index, short firing_position_index)
{
	struct actor_datum *actor = actor_try_and_get(actor_index), *other;
	struct encounter_actor_iterator iterator;

	if (!actor || actor->meta.encounter_index == NONE || actor->firing_positions.current_position_index != firing_position_index)
		return;
	encounter_actor_iterator_new(&iterator, actor->meta.encounter_index);
	while ((other = encounter_actor_iterator_next(&iterator)) != NULL)
		if (iterator.index != actor_index && other->firing_positions.current_position_index == firing_position_index)
		{
			actor_move_halt(iterator.index);
			other->firing_positions.current_position_index = NONE;
			positions_lost++;
		}
}

static void later_do(void *record)
{
	const struct later *later = record;

	done[later->kind]++;
	switch (later->kind)
	{
	case LATER_END_SQUAD_TIMER:
		if (encounter_get_squad(encounter_get(later->first), later->number)->delay_timer > 0)
			encounter_squad_timer_expire(later->first, later->number);
		break;
	case LATER_CHANGE_ENCOUNTER:
		if (actor_try_and_get(later->first))
			actor_change_encounter(later->first, later->second, later->number);
		else
			gone++;
		break;
	case LATER_FINISH_CONVERSATION:
		/* (two of its speakers may have left it in one step) */
		if (datum_try_and_get(conversation_data, later->first))
			ai_conversation_finish(later->first, FALSE, FALSE);
		else
			gone++;
		break;
	case LATER_WAKE_SCRIPT:
		hs_wake_thread(later->first);
		break;
	case LATER_TAKE_POSITION:
		take_position(later->first, later->number);
		break;
	case LATER_ENTER_SEAT:
		/* (a seat taken by one who came first says no: unit_can_enter_seat) */
		if (!object_try_and_get(later->first))
			gone++;
		else if (!object_try_and_get(later->second) || !unit_enter_seat(later->first, later->second, later->number))
		{
			seats_lost++;
			action_vehicle_entry_refused(later->first);
		}
		break;
	case LATER_GRENADE:
		if (actor_try_and_get(later->first))
			grenades_kept += !actor_action_grenade_turn(later->first);
		else
			gone++;
		break;
	case LATER_LET_GO:
		if (object_try_and_get(later->first))
			unit_detach_from_parent(later->first);
		else
			gone++;
		break;
	case LATER_OPEN:
		if (object_try_and_get(later->first))
			unit_open(later->first);
		else
			gone++;
		break;
	case LATER_DOORS:
	{
		union { long bits; float value; } wanted;

		wanted.bits = later->first;
		device_group_set_desired_value(later->number, wanted.value);
		break;
	}
	}
}

void ai_after_thinks_phase(int begin)
{
	if (begin)
		phase_queue_begin(&later_queue);
	else
		phase_queue_apply(&later_queue, later_do);
}

void ai_after_thinks_line(void)
{
	if (left_out != left_out_told)
	{
		left_out_told = left_out;
		platform_log("tick jobs: FAULT: %lu things the thinks do to others were left out for want of room in their queue", left_out);
	}
	if (!later_queue.applied)
		return;
	platform_log("tick jobs: after the thinks: squads' timers ended %lu, encounters changed %lu, conversations over %lu, "
		"scripts woken %lu, firing positions taken %lu (%lu lost theirs), seats taken %lu (%lu found theirs taken), grenades %lu (%lu kept, the encounter's turn was taken), victims let go %lu, vehicles opened %lu, groups of doors moved %lu; gone by then %lu", done[LATER_END_SQUAD_TIMER],
		done[LATER_CHANGE_ENCOUNTER], done[LATER_FINISH_CONVERSATION], done[LATER_WAKE_SCRIPT], done[LATER_TAKE_POSITION],
		positions_lost, done[LATER_ENTER_SEAT], seats_lost, done[LATER_GRENADE], grenades_kept, done[LATER_LET_GO], done[LATER_OPEN], done[LATER_DOORS], gone);
	later_queue.applied = later_queue.full = 0;
	gone = positions_lost = seats_lost = grenades_kept = 0;
	memset(done, 0, sizeof(done));
}
