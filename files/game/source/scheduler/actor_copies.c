/*
ACTOR_COPIES.C: see actor_copies.h.
*/

#include <stdlib.h>
#include <string.h>

#include "cseries.h"
#include "memory/data.h"
#include "ai/actors.h"
#include "ai/props.h"
#include "actor_copies.h"
#include "speed/fast_copy.h"
#include "wait_near.h"

void platform_log(char const *format, ...);
long tick_job_actor(void);

/* an actor's mark: the phase's number, and how far his copy is. A mark of another phase: he has no think in this one */
enum { COPY_NONE, COPY_BEING_MADE, COPY_MADE, COPY_STATES = 4 };

static volatile unsigned int marks[MAXIMUM_ACTORS];
static struct actor_copy
{
	struct actor_datum actor;
	struct actor_minds minds;
} *copies;                                       /* (on the heap: the console's program has little room of its own) */
static unsigned int phase;
static volatile int running;

/* HALO_XENON_TICK_AI_COPIES=0, for a test: the live records again, as until halo_dd97a */
static int wanted(void)
{
	static int asked = -1;

	if (asked < 0)
		asked = !(getenv("HALO_XENON_TICK_AI_COPIES") && getenv("HALO_XENON_TICK_AI_COPIES")[0] == '0');
	return asked;
}

void actor_copies_begin(long const *actors, int count)
{
	static int asked_for_room;
	int index;

	if (!wanted())
		return;
	if (!asked_for_room)
	{
		asked_for_room = 1;
		copies = calloc(MAXIMUM_ACTORS, sizeof(*copies));
		if (!copies)
			platform_log("actor copies: FAULT: no room: a think that asks about another actor reads him live");
	}
	if (!copies)
		return;
	phase += COPY_STATES;
	for (index = 0; index < count; index++)
		marks[DATUM_INDEX_TO_ABSOLUTE_INDEX(actors[index])] = phase + COPY_NONE;
	/* (the jobs, handed out after this, see it: the scheduler's own barriers) */
	running = 1;
}

void actor_copies_end(void)
{
	running = 0;
}

static struct prop_datum const *prop_named(long prop_index)
{
	return prop_index != NONE ? prop_try_and_get(prop_index) : NULL;
}

static void minds_look(struct actor_minds *minds, struct actor_datum const *actor)
{
	struct prop_datum const *target = prop_named(actor->target.target_prop_index);
	struct prop_datum const *flee = actor->state.action == _actor_action_flee ?
		prop_named(actor->state.action_data.flee.flee_prop_index) : NULL;
	struct prop_datum const *retreat = prop_named(actor->emotions.unopposable_retreat_prop_index);

	minds->target_unit_index = target ? target->unit_index : NONE;
	minds->flee_unit_index = flee ? flee->unit_index : NONE;
	minds->retreat_unit_index = retreat ? retreat->unit_index : NONE;
	if (target)
		minds->target_position = target->body_position;
	if (retreat)
		minds->retreat_distance = retreat->distance;
}

/* NULL: nobody changes him in this phase, the live one will do */
static struct actor_copy const *copy_of(long absolute_index, struct actor_datum const *live)
{
	unsigned long since = 0;

	for (;;)
	{
		unsigned int mark = __atomic_load_n(&marks[absolute_index], __ATOMIC_ACQUIRE);

		if (mark == phase + COPY_MADE)
			return &copies[absolute_index];
		if (mark == phase + COPY_NONE &&
			__atomic_compare_exchange_n(&marks[absolute_index], &mark, phase + COPY_BEING_MADE, 0, __ATOMIC_ACQUIRE, __ATOMIC_RELAXED))
		{
			fast_copy(&copies[absolute_index].actor, live, sizeof(*live));
			minds_look(&copies[absolute_index].minds, live);
			__atomic_store_n(&marks[absolute_index], phase + COPY_MADE, __ATOMIC_RELEASE);
			return &copies[absolute_index];
		}
		/* (the compare may have found that another began it: he is done within a microsecond) */
		if ((mark & ~(COPY_STATES - 1u)) != phase)
			return NULL;
		wait_near(&since);
	}
}

void actor_copy_before_think(long actor_index)
{
	struct actor_datum const *live = running ? actor_try_and_get(actor_index) : NULL;

	if (live)
		copy_of(DATUM_INDEX_TO_ABSOLUTE_INDEX(actor_index), live);
}

/* the copy the calling think is given of another; NULL: it is told live */
static struct actor_copy const *copy_for_asker(long actor_index, struct actor_datum const *live)
{
	long mine;

	if (!live || !running || (mine = tick_job_actor()) == NONE || mine == actor_index)
		return NULL;
	return copy_of(DATUM_INDEX_TO_ABSOLUTE_INDEX(actor_index), live);
}

struct actor_datum const *actor_of_another(long actor_index)
{
	struct actor_datum const *live = actor_try_and_get(actor_index);
	struct actor_copy const *copy = copy_for_asker(actor_index, live);

	return copy ? &copy->actor : live;
}

struct actor_minds const *actor_minds_of_another(long actor_index, struct actor_minds *room)
{
	struct actor_datum const *live = actor_try_and_get(actor_index);
	struct actor_copy const *copy = copy_for_asker(actor_index, live);

	if (copy)
		return &copy->minds;
	if (live)
		minds_look(room, live);
	else
		room->target_unit_index = room->flee_unit_index = room->retreat_unit_index = NONE;
	return room;
}
