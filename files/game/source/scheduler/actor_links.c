/*
ACTOR_LINKS.C

Halo 360 FPS (2026-12-22): the AI's lists that are no object's and no actor's own: each encounter's list of its actors and the
list of the actors without an encounter (both linked through the actors), and a swarm's list of its units (linked through the
units). An actor or unit that joins or leaves writes the list's head and its neighbours, so two jobs that do it at once lose one
of the two. What is lost is missed much later and elsewhere: in The Library an infection form died, its swarm's actor was the last
to go, and the game ran off the end of the list it should have stood in (halo_dd86; hits_after.h says how it got lost).

So no job may change them: whatever does waits until the phase is over (hits_after.c, ai_after_thinks.c). Two checks see to it:
- always: a job that changes one is counted and named in the log by its callers (the word FAULT stops a test run). That is seen
  whether or not another job happened to be at the same list at the same time, and also with one thread;
- with HALO_XENON_LINKS=1, after every step: each list holds only what is there and belongs in it, and everything that says it
  belongs in one is in it. What is wrong is said and, as far as it can be, put right, so that the test plays on.
*/

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "cseries.h"
#include "memory/data.h"
#include "ai/actors.h"
#include "ai/ai_globals.h"
#include "ai/encounters.h"
#include "objects/objects.h"
#include "units/units.h"
#include "actor_links.h"
#include "object_links.h"

void platform_log(char const *format, ...);
long game_time_get(void);
int tick_job_place(void);

#define ABSOLUTE(index) DATUM_INDEX_TO_ABSOLUTE_INDEX(index)
#define FAULTS_TOLD 24                   /* a run, of each check */
#define CALLERS 10
#define LIST_AT_MOST 4096                /* longer: it goes round in a circle */

/* ---------- a job that changes one */

static struct
{
	unsigned long count, told;       /* since the last step; lines in the run */
	int named;
	void *by[CALLERS];               /* the first one's, read against the build's map */
} by_jobs;

/* (a function's callers, by the stack's own chain: every job is deeper than this) */
static __attribute__((noinline)) void name_callers(void)
{
	by_jobs.by[0] = __builtin_return_address(1);
	by_jobs.by[1] = __builtin_return_address(2);
	by_jobs.by[2] = __builtin_return_address(3);
	by_jobs.by[3] = __builtin_return_address(4);
	by_jobs.by[4] = __builtin_return_address(5);
	by_jobs.by[5] = __builtin_return_address(6);
	by_jobs.by[6] = __builtin_return_address(7);
	by_jobs.by[7] = __builtin_return_address(8);
	by_jobs.by[8] = __builtin_return_address(9);
	by_jobs.by[9] = __builtin_return_address(10);
}

__attribute__((noinline)) void actor_lists_changing(void)
{
	if (tick_job_place() < 0)
		return;
	__sync_fetch_and_add(&by_jobs.count, 1);
	if (__sync_bool_compare_and_swap(&by_jobs.named, 0, 1))
		name_callers();
}

static void say_jobs(void)
{
	char text[160];
	int at = 0, level;

	if (by_jobs.told++ < FAULTS_TOLD)
	{
		for (level = 0; level < CALLERS && at < (int)sizeof(text) - 20; level++)
			at += snprintf(text + at, sizeof(text) - at, " %lx", (unsigned long)by_jobs.by[level]);
		platform_log("actor links: FAULT at tick %ld: jobs changed the AI's lists of actors or a swarm's units %lu times; the "
			"first by%s", (long)game_time_get(), by_jobs.count, text);
	}
	by_jobs.count = 0;
	by_jobs.named = 0;
}

/* ---------- the lists themselves */

static struct
{
	unsigned char *in_list;          /* by an actor's absolute index: found in the list he belongs in */
	unsigned long steps, faults, told;
	long line_at;
} lists;

static void found(char const *what, long index, long other_index)
{
	lists.faults++;
	if (lists.told++ < FAULTS_TOLD)
		platform_log("actor links: FAULT at tick %ld: %08lx %s %08lx", (long)game_time_get(), index, what, other_index);
}

/* the list of an encounter, or with NONE of the actors without one; one that leads astray is cut there */
static void walk_actors(long *link, long encounter_index)
{
	long length;

	for (length = 0; *link != NONE; length++)
	{
		struct actor_datum *actor = datum_try_and_get(actor_data, *link);
		char const *wrong = NULL;

		if (!actor)
			wrong = "is gone and stands in the list of encounter";
		else if (lists.in_list[ABSOLUTE(*link)] || length > LIST_AT_MOST)
			wrong = "stands in two lists or twice in one, this one of encounter";
		else if (encounter_index == NONE ? !actor->meta.encounterless || actor->meta.encounter_index != NONE :
			actor->meta.encounter_index == NONE || ABSOLUTE(actor->meta.encounter_index) != ABSOLUTE(encounter_index))
		{
			wrong = "belongs elsewhere and stands in the list of encounter";
		}
		if (wrong)
		{
			found(wrong, *link, encounter_index);
			*link = NONE;
			return;
		}
		lists.in_list[ABSOLUTE(*link)] = 1;
		link = &actor->meta.next_actor_index;
	}
}

static void walk_swarm(struct actor_datum const *actor, long actor_index)
{
	long unit_index = actor->meta.swarm_unit_index, count;

	for (count = 0; unit_index != NONE && count <= LIST_AT_MOST; count++)
	{
		struct unit_datum const *unit = unit_try_and_get(unit_index);

		if (!unit)
		{
			found("has a unit in its swarm that is gone:", actor_index, unit_index);
			return;
		}
		if (unit->unit.swarm_actor_index != actor_index)
		{
			found("has a unit in its swarm that names another:", actor_index, unit_index);
			return;
		}
		unit_index = unit->unit.swarm_next_unit_index;
	}
	if (count != actor->meta.swarm_unit_count)
		found("counts other units in its swarm than its list holds:", actor_index, count);
}

static void look_through(void)
{
	struct data_iterator iterator;
	struct actor_datum *actor;
	int i;

	memset(lists.in_list, 0, (size_t)actor_data->maximum_count);
	for (i = 0; i < encounter_data->count; i++)
	{
		const long encounter_index = datum_index_at_absolute_index(encounter_data, (short)i);

		if (encounter_index != NONE)
			walk_actors(&encounter_get(encounter_index)->first_actor_index, encounter_index);
	}
	walk_actors(&ai_globals->first_encounterless_actor_index, NONE);
	data_iterator_new(&iterator, actor_data);
	while ((actor = data_iterator_next(&iterator)) != NULL)
	{
		if (!lists.in_list[ABSOLUTE(iterator.datum_index)] && (actor->meta.encounter_index != NONE || actor->meta.encounterless))
		{
			long *head = actor->meta.encounter_index != NONE ? &encounter_get(actor->meta.encounter_index)->first_actor_index :
				&ai_globals->first_encounterless_actor_index;

			found("is not in the list of its encounter", iterator.datum_index, actor->meta.encounter_index);
			actor->meta.next_actor_index = *head;
			*head = iterator.datum_index;
		}
		if (actor->meta.swarm)
			walk_swarm(actor, iterator.datum_index);
	}
}

void actor_links_check(void)
{
	if (by_jobs.count)
		say_jobs();
	if (!object_links_mode || !ai_globals || !ai_globals->ai_initialized_for_map)
		return;
	if (!lists.in_list && !(lists.in_list = calloc((size_t)actor_data->maximum_count, 1)))
		return;
	look_through();
	lists.steps++;
	if (game_time_get() - lists.line_at >= 300 || game_time_get() < lists.line_at)
	{
		lists.line_at = game_time_get();
		platform_log("actor links: %lu steps checked, %lu faults", lists.steps, lists.faults);
	}
}
