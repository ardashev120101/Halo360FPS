/*
HITS_AFTER.C

Halo 360 FPS tick-mt (2026-12-21): what one object's update does to another object, done after the objects phase's jobs
(hits_after.h says why).
*/

#include <string.h>

#include "cseries.h"
#include "objects/objects.h"
#include "objects/damage.h"
#include "units/units.h"
#include "units/vehicles.h"
#include "devices/device_machines.h"
#include "physics/breakable_surfaces.h"
#include "hits_after.h"
#include "object_links.h"
#include "phase_queue.h"
#include "tick_slowest.h"

int tick_job_semantics(void);
int halo_side(void);
void platform_log(char const *format, ...);

enum { HIT_FLIGHT, HIT_MELEE, HIT_DEATH, HIT_BURST, HIT_SHIELD, HIT_BUMP, HIT_RUN_OVER, HIT_LIFT, HIT_PUSH, HIT_GLASS, HIT_KNOCK, HIT_KINDS };

struct hit_after
{
	struct phase_queue_record header;
	short kind;
	short node_index, region_index, material_index;   /* (glass: which pane) */
	boolean melee_hit, has_normal;
	long object_index;              /* the projectile, or the unit that strikes, dies or bursts, or what loses its shield, or the vehicle pushed, or the one that runs somebody over, or the
	                                lift or door */
	long target_object_index, damage_effect_index;   /* (glass: the surface it was hit on) */
	real_vector3d normal, torque;   /* (a push: its force, and its torque; a lift: how far it went) */
	struct projectile_flight flight;
	struct damage_data damage;
};

static struct phase_queue hits = { sizeof(struct hit_after), 64 };
/* the projectile each side's job has just left (NONE: none) */
static long left_by_side[HALO_SIDES];
static unsigned long done[HIT_KINDS], gone;

static struct hit_after *hit_new(short kind, long object_index)
{
	struct hit_after *hit;

	if (!tick_job_semantics() || !(hit = phase_queue_add(&hits)))
		return NULL;
	hit->kind = kind;
	hit->object_index = object_index;
	return hit;
}

int hits_after_flight(long projectile_index, struct projectile_flight const *flight)
{
	struct hit_after *hit = hit_new(HIT_FLIGHT, projectile_index);

	if (!hit)
		return 0;
	hit->flight = *flight;
	left_by_side[halo_side()] = projectile_index;
	return 1;
}

int hits_after_flight_at_glass(long projectile_index, struct projectile_flight const *flight)
{
	/* (HALO_XENON_LINKS=4 plants the fault again, and the blow's: in their own jobs, as until halo_dd96b) */
	return object_links_mode != 4 && hits_after_flight(projectile_index, flight);
}

int hits_after_left(long object_index)
{
	int side;

	if (!tick_job_semantics())
		return 0;
	side = halo_side();
	if (left_by_side[side] != object_index)
		return 0;
	left_by_side[side] = NONE;
	return 1;
}

int hits_after_melee(long unit_index, boolean melee_hit, long target_object_index, short node_index, short region_index,
	short material_index, real_vector3d const *object_normal, struct damage_data const *damage, long damage_effect_index)
{
	struct hit_after *hit = hit_new(HIT_MELEE, unit_index);

	if (!hit)
		return 0;
	hit->melee_hit = melee_hit;
	hit->target_object_index = target_object_index;
	hit->node_index = node_index;
	hit->region_index = region_index;
	hit->material_index = material_index;
	hit->has_normal = object_normal != NULL;
	if (object_normal)
		hit->normal = *object_normal;
	hit->damage = *damage;
	hit->damage_effect_index = damage_effect_index;
	return 1;
}

int hits_after_death(long unit_index)
{
	return hit_new(HIT_DEATH, unit_index) != NULL;
}

int hits_after_burst(long unit_index)
{
	/* (HALO_XENON_LINKS=3 plants the fault again: in the unit's own job, as until halo_dd87) */
	return object_links_mode != 3 && hit_new(HIT_BURST, unit_index) != NULL;
}

int hits_after_shield(long object_index)
{
	return hit_new(HIT_SHIELD, object_index) != NULL;
}

int hits_after_bump(long vehicle_index, real_vector3d const *force, real_vector3d const *torque)
{
	struct hit_after *hit = hit_new(HIT_BUMP, vehicle_index);

	if (!hit)
		return 0;
	hit->normal = *force;
	hit->torque = *torque;
	return 1;
}

int hits_after_run_over(long vehicle_index, long biped_index)
{
	/* (HALO_XENON_LINKS=4 plants the fault again, and the lift's: in the vehicle's own job, as until halo_dd96a) */
	struct hit_after *hit = object_links_mode != 4 ? hit_new(HIT_RUN_OVER, vehicle_index) : NULL;

	if (!hit)
		return 0;
	hit->target_object_index = biped_index;
	return 1;
}

int hits_after_lift(long machine_index, real_vector3d const *offset)
{
	struct hit_after *hit = object_links_mode != 4 ? hit_new(HIT_LIFT, machine_index) : NULL;

	if (!hit)
		return 0;
	hit->normal = *offset;
	return 1;
}

int hits_after_push(long vehicle_index, real_vector3d const *acceleration)
{
	struct hit_after *hit = object_links_mode != 4 ? hit_new(HIT_PUSH, vehicle_index) : NULL;

	if (!hit)
		return 0;
	hit->normal = *acceleration;
	return 1;
}

int hits_after_glass(long unit_index, short breakable_surface_index, long seed_surface_index, struct damage_data const *damage)
{
	struct hit_after *hit = object_links_mode != 4 ? hit_new(HIT_GLASS, unit_index) : NULL;

	if (!hit)
		return 0;
	hit->material_index = breakable_surface_index;
	hit->damage_effect_index = seed_surface_index;
	hit->damage = *damage;
	return 1;
}

int hits_after_knock(long machine_index)
{
	return object_links_mode != 4 && hit_new(HIT_KNOCK, machine_index) != NULL;
}

static void hit_do(void *data)
{
	struct hit_after *hit = data;
	long definition_index;

	/* (gone since, by what came before it: a projectile's owner's blow, an explosion) */
	if (!object_try_and_get(hit->object_index) ||
		((hit->kind == HIT_MELEE || hit->kind == HIT_RUN_OVER) && hit->target_object_index != NONE && !object_try_and_get(hit->target_object_index)))
	{
		gone++;
		return;
	}
	done[hit->kind]++;
	definition_index = object_try_and_get(hit->object_index)->definition_index;
	tick_slowest_lap(_slowest_hits);
	switch (hit->kind)
	{
	case HIT_FLIGHT:
		object_update_left(hit->object_index, &hit->flight);
		break;
	case HIT_MELEE:
		unit_melee_blow(hit->object_index, hit->melee_hit, hit->target_object_index, hit->node_index, hit->region_index,
			hit->material_index, hit->has_normal ? &hit->normal : NULL, &hit->damage, hit->damage_effect_index);
		break;
	case HIT_BURST:
		unit_test_spawning(hit->object_index);
		break;
	case HIT_SHIELD:
		object_deplete_shield(hit->object_index);
		break;
	case HIT_BUMP:
		physics_vehicle_bumped(hit->object_index, &hit->normal, &hit->torque);
		break;
	case HIT_RUN_OVER:
		physics_biped_run_over(hit->object_index, hit->target_object_index);
		break;
	case HIT_LIFT:
		machine_carry_riders(hit->object_index, &hit->normal);
		break;
	case HIT_PUSH:
		vehicle_accelerate(hit->object_index, &hit->normal);
		break;
	case HIT_GLASS:
		breakable_surface_damage(hit->material_index, &hit->damage, hit->damage_effect_index);
		break;
	case HIT_KNOCK:
		machine_try_to_open_with_damage(hit->object_index);
		break;
	default:
		unit_died(hit->object_index, FALSE);
		break;
	}
	tick_slowest_item(_slowest_hits, definition_index);
}

void hits_after_phase(int begin)
{
	int side;

	if (!begin)
	{
		phase_queue_apply(&hits, hit_do);
		return;
	}
	phase_queue_begin(&hits);
	for (side = 0; side < HALO_SIDES; side++)
		left_by_side[side] = NONE;
}

void hits_after_line(void)
{
	unsigned long any = gone | hits.full;
	int kind;

	for (kind = 0; kind < HIT_KINDS; kind++)
		any |= done[kind];
	if (!any)
		return;
	platform_log("tick jobs: hits after the phase: projectiles %lu, melee blows %lu, feigned deaths %lu, bodies that burst %lu, "
		"shields a wheel took %lu, vehicles pushed %lu, run over %lu, lifts %lu, a player's blows on vehicles %lu, glass %lu and doors or lifts %lu; gone before it %lu, "
		"at once (no place) %lu", done[HIT_FLIGHT], done[HIT_MELEE], done[HIT_DEATH], done[HIT_BURST], done[HIT_SHIELD], done[HIT_BUMP], done[HIT_RUN_OVER], done[HIT_LIFT],
		done[HIT_PUSH], done[HIT_GLASS], done[HIT_KNOCK], gone, hits.full);
	memset(done, 0, sizeof(done));
	gone = hits.full = hits.applied = 0;
}
