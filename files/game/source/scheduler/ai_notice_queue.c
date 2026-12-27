/*
AI_NOTICE_QUEUE.C

Halo 360 FPS tick-mt (2026-12-17): what objects tell the AI inside the
objects phase's jobs (a weapon fired, a projectile's impact or flight heard, a bump, damage, a death, a unit getting in
or out of a vehicle) told after the phase, in the jobs' order.

These calls (ai.c's ai_handle_*) change the AI's shared state: props of the actors that notice, made and linked into
lists with no lock. Two jobs at once broke a list (halo_tickmt5, a30, the first threaded run: "prop index -1 is
unused" then a crash in prop_new_unacknowledged from a weapon firing). While the phase's jobs run with job semantics
each call is copied to a queue (phase_queue.c) and made on the game's thread after the phase, after the damage.
ai_handle_killing_spree answers its caller and is not queued: it takes the phase's lock (ai.c). HALO_XENON_TICK_MT_AI=0: every notice told at once, under the phase's lock. A unit effect's own half (the unit's last effect and its time) is always done at once; only telling the actors waits.

Mac, a30, the order test (one thread, job semantics) at tick 2,000: queued, AI props 5,708 and objects made 2,150; told at once 6,635 and 2,248; plain 6,688 and 2,233. No notice is lost (skipped 0) or doubled (queue full 0): the timing alone changes what the AI does.
*/

#include <stdlib.h>
#include <string.h>

#include "cseries.h"
#include "math/real_math.h"
#include "phase_queue.h"

int tick_job_semantics(void);
void ai_handle_bump(long unit_index, long object_index, real_vector3d const *old_velocity);
void ai_handle_unit_effect_told(long unit_index, short effect_type, short volume);
void ai_handle_spatial_effect(long object_index, real_point3d const *position, short effect_type, short volume,
	short count);
void ai_handle_damage(long unit_index, long shooter_object_index, short damage_category, real fraction,
	real_vector3d *damage_velocity, boolean delayed);
void ai_handle_death(long unit_index, long killer_object_index, short damage_category);
void ai_handle_enter_vehicle(long unit_index, long vehicle_index);
void ai_handle_exit_vehicle(long unit_index, long vehicle_index);

enum { NOTICE_BUMP, NOTICE_UNIT_EFFECT, NOTICE_SPATIAL_EFFECT, NOTICE_DAMAGE, NOTICE_DEATH, NOTICE_ENTER, NOTICE_EXIT };

struct ai_notice
{
	struct phase_queue_record header;
	short kind;
	short a, b, c;
	long first, second;
	boolean flag, has_vector;
	real fraction;
	real_vector3d vector;
};

static struct phase_queue notice_queue = { sizeof(struct ai_notice), 1024 };
static int applying;
static unsigned long notices_skipped, notices_by_kind[7];

static int notices_on = -1;

static struct ai_notice *notice_new(short kind)
{
	struct ai_notice *notice;

	/* (HALO_XENON_TICK_MT_AI=0: told at once, as before) */
	if (notices_on < 0)
		notices_on = !(getenv("HALO_XENON_TICK_MT_AI") && getenv("HALO_XENON_TICK_MT_AI")[0] == '0');
	if (!notices_on || applying || !tick_job_semantics() || !(notice = phase_queue_add(&notice_queue)))
		return NULL;
	notice->kind = kind;
	return notice;
}

int ai_notice_bump(long unit_index, long object_index, real_vector3d const *old_velocity)
{
	struct ai_notice *notice = notice_new(NOTICE_BUMP);

	if (!notice)
		return 0;
	notice->first = unit_index, notice->second = object_index;
	notice->has_vector = old_velocity != NULL;
	if (old_velocity)
		notice->vector = *old_velocity;
	return 1;
}

int ai_notice_unit_effect(long unit_index, short effect_type, short volume)
{
	struct ai_notice *notice = notice_new(NOTICE_UNIT_EFFECT);

	if (!notice)
		return 0;
	notice->first = unit_index, notice->a = effect_type, notice->b = volume;
	return 1;
}

int ai_notice_spatial_effect(long object_index, real_point3d const *position, short effect_type, short volume,
	short count)
{
	struct ai_notice *notice = notice_new(NOTICE_SPATIAL_EFFECT);

	if (!notice)
		return 0;
	notice->first = object_index, notice->a = effect_type, notice->b = volume, notice->c = count;
	notice->has_vector = position != NULL;
	if (position)
		notice->vector = *(real_vector3d const *)position;
	return 1;
}

int ai_notice_damage(long unit_index, long shooter_object_index, short damage_category, real fraction,
	real_vector3d const *damage_velocity, boolean delayed)
{
	struct ai_notice *notice = notice_new(NOTICE_DAMAGE);

	if (!notice)
		return 0;
	notice->first = unit_index, notice->second = shooter_object_index, notice->a = damage_category;
	notice->fraction = fraction, notice->flag = delayed;
	notice->has_vector = damage_velocity != NULL;
	if (damage_velocity)
		notice->vector = *damage_velocity;
	return 1;
}

int ai_notice_death(long unit_index, long killer_object_index, short damage_category)
{
	struct ai_notice *notice = notice_new(NOTICE_DEATH);

	if (!notice)
		return 0;
	notice->first = unit_index, notice->second = killer_object_index, notice->a = damage_category;
	return 1;
}

int ai_notice_vehicle(long unit_index, long vehicle_index, boolean enter)
{
	struct ai_notice *notice = notice_new(enter ? NOTICE_ENTER : NOTICE_EXIT);

	if (!notice)
		return 0;
	notice->first = unit_index, notice->second = vehicle_index;
	return 1;
}

void *object_try_and_get_and_verify_type(long object_index, unsigned long valid_type_flags);

static void notice_apply(void *data)
{
	struct ai_notice *notice = data;
	real_vector3d *vector = notice->has_vector ? &notice->vector : NULL;

	/* (the unit or object the notice is about gone by now: nothing to tell) */
	if (notice->first != NONE && !object_try_and_get_and_verify_type(notice->first, 0xffffffff))
	{
		notices_skipped++;
		return;
	}
	if (notice->kind >= 0 && notice->kind < 7)
		notices_by_kind[notice->kind]++;
	switch (notice->kind)
	{
	case NOTICE_BUMP: ai_handle_bump(notice->first, notice->second, vector); break;
	case NOTICE_UNIT_EFFECT: ai_handle_unit_effect_told(notice->first, notice->a, notice->b); break;
	case NOTICE_SPATIAL_EFFECT:
		ai_handle_spatial_effect(notice->first, (real_point3d const *)vector, notice->a, notice->b, notice->c);
		break;
	case NOTICE_DAMAGE:
		ai_handle_damage(notice->first, notice->second, notice->a, notice->fraction, vector, notice->flag);
		break;
	case NOTICE_DEATH: ai_handle_death(notice->first, notice->second, notice->a); break;
	case NOTICE_ENTER: ai_handle_enter_vehicle(notice->first, notice->second); break;
	case NOTICE_EXIT: ai_handle_exit_vehicle(notice->first, notice->second); break;
	}
}

/* for the "tick jobs" line: notices told after the phase, by kind, and skipped (their object gone) */
void ai_notice_queue_line(void)
{
	void platform_log(char const *format, ...);

	if (!notice_queue.applied)
		return;
	platform_log("tick jobs: AI notices after the phase %lu (bump %lu, unit effect %lu, spatial %lu, damage %lu, death %lu, "
		"vehicle %lu/%lu), skipped %lu, done at once (queue full) %lu", notice_queue.applied, notices_by_kind[0],
		notices_by_kind[1], notices_by_kind[2], notices_by_kind[3], notices_by_kind[4], notices_by_kind[5],
		notices_by_kind[6], notices_skipped, notice_queue.full);
	notice_queue.applied = notice_queue.full = notices_skipped = 0;
	memset(notices_by_kind, 0, sizeof(notices_by_kind));
}

/* the phase begins (1) or ends (0: the AI told); the game's thread */
void ai_notice_queue_phase(int begin)
{
	if (begin)
	{
		phase_queue_begin(&notice_queue);
		return;
	}
	applying = 1;
	phase_queue_apply(&notice_queue, notice_apply);
	applying = 0;
}
