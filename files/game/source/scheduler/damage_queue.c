/*
DAMAGE_QUEUE.C

Halo 360 FPS tick-mt (2026-12-17): damage dealt inside the objects phase's
jobs applied after the phase, in the jobs' order.

A projectile's hit, a melee blow or a fall hurt an object (object_cause_damage, area_of_effect_cause_damage) at once:
its vitality, its shields, the push the hit gives, and what follows (a death, weapons dropped). When the object hurt
belongs to another job, whether its own update ran before or after the hit depended on the jobs' order (the order
test: Blood Gulch, tick 75, a biped's position after the order's projectile hits). While the phase's jobs run with
job semantics the damage goes to a queue (phase_queue.c) with a copy of its description, and the game's thread deals
it after the phase in the jobs' order (the root's place, then the job's count), after the re-links: the same at any
thread count. A queue that is full deals it at once under the lock (counted).
*/

#include <stdlib.h>
#include <string.h>

#include "cseries.h"
#include "objects/objects.h"
#include "objects/damage.h"
#include "phase_queue.h"
#include "tick_slowest.h"

int tick_job_semantics(void);
void object_cause_damage_unguarded(struct damage_data *damage, long object_index, short node_index,
	short region_index, short material_index, real_vector3d const *object_normal);
void area_of_effect_cause_damage_unguarded(struct damage_data *damage, long unused_object_index);
/* (damage.c) whether a client of a game over the network may deal what this thread deals now: set; the answer: what it was */
boolean damage_authorized(boolean authorized);

enum { DAMAGE_OBJECT, DAMAGE_AREA };

struct damage_record
{
	struct phase_queue_record header;
	short kind;
	short node_index, region_index, material_index;
	boolean has_normal, authorized;
	long object_index;
	struct damage_data damage;
	real_vector3d normal;
};

static struct phase_queue damage_queue = { sizeof(struct damage_record), 1024 };
static int damage_queue_on = -1;

/* (HALO_XENON_TICK_MT_DAMAGE=0: dealt at once under the lock, as before) */
static int damage_queue_wanted(void)
{
	if (damage_queue_on < 0)
		damage_queue_on = !(getenv("HALO_XENON_TICK_MT_DAMAGE") && getenv("HALO_XENON_TICK_MT_DAMAGE")[0] == '0');
	return damage_queue_on;
}

/* object_cause_damage inside a job: 1 when queued */
int damage_queue_object(struct damage_data const *damage, long object_index, short node_index, short region_index,
	short material_index, real_vector3d const *object_normal)
{
	struct damage_record *record;

	if (!tick_job_semantics() || !damage_queue_wanted() || !(record = phase_queue_add(&damage_queue)))
		return 0;
	record->kind = DAMAGE_OBJECT;
	damage_authorized(record->authorized = damage_authorized(FALSE));
	record->damage = *damage;
	record->object_index = object_index;
	record->node_index = node_index;
	record->region_index = region_index;
	record->material_index = material_index;
	record->has_normal = object_normal != NULL;
	if (object_normal)
		record->normal = *object_normal;
	return 1;
}

/* area_of_effect_cause_damage inside a job: 1 when queued */
int damage_queue_area(struct damage_data const *damage, long unused_object_index)
{
	struct damage_record *record;

	if (!tick_job_semantics() || !damage_queue_wanted() || !(record = phase_queue_add(&damage_queue)))
		return 0;
	record->kind = DAMAGE_AREA;
	damage_authorized(record->authorized = damage_authorized(FALSE));
	record->damage = *damage;
	record->object_index = unused_object_index;
	return 1;
}

static void damage_apply(void *data)
{
	struct damage_record *record = data;

	tick_slowest_lap(_slowest_damage);
	damage_authorized(record->authorized);
	if (record->kind == DAMAGE_AREA)
		area_of_effect_cause_damage_unguarded(&record->damage, record->object_index);
	/* (an object gone by now takes no damage) */
	else if (object_try_and_get(record->object_index))
		object_cause_damage_unguarded(&record->damage, record->object_index, record->node_index,
			record->region_index, record->material_index, record->has_normal ? &record->normal : NULL);
	damage_authorized(FALSE);
	tick_slowest_item(_slowest_damage, record->damage.definition_index);
}

/* the phase begins (1) or ends (0: the damage dealt); the game's thread */
void damage_queue_phase(int begin)
{
	if (begin)
		phase_queue_begin(&damage_queue);
	else
		phase_queue_apply(&damage_queue, damage_apply);
}

/* for the "tick jobs" line */
void damage_queue_counts(unsigned long *applied, unsigned long *full)
{
	*applied = damage_queue.applied;
	*full = damage_queue.full;
	damage_queue.applied = damage_queue.full = 0;
}
