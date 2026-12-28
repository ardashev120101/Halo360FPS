/*
BOTS_VEHICLES.C

The bots and the vehicles (bots_vehicles.h, 2026-12-25): they get in beside a
driver, and drive.
*/

#include "cseries.h"
#include "game/game.h"
#include "game/game_allegiance.h"
#include "game/players.h"
#include "objects/objects.h"
#include "units/units.h"
#include "units/unit_definitions.h"
#include "units/vehicles.h"
#include "tag_files/tag_groups.h"

#include "bots.h"
#include "bots_vehicles.h"

#include <math.h>

/* faster than this (units a tick) nobody gets in */
#define BOTS_BOARDING_SPEED 0.05f

static struct unit_seat *bots_vehicles_seat(struct unit_datum *vehicle, short seat_index)
{
	struct unit_definition *definition = unit_definition_get(vehicle->definition_index);

	if (seat_index < 0 || seat_index >= definition->unit.seats.count)
		return NULL;
	return TAG_BLOCK_GET_ELEMENT(&definition->unit.seats, seat_index, struct unit_seat);
}

static short bots_vehicles_seat_kind(struct unit_seat const *seat)
{
	return TEST_FLAG(seat->flags, _unit_seat_driver_bit) ? _bots_seat_driver :
		TEST_FLAG(seat->flags, _unit_seat_gunner_bit) ? _bots_seat_gunner : _bots_seat_passenger;
}

short bots_vehicles_seat_of(long unit_index, long *vehicle_index)
{
	struct unit_datum *unit = unit_get(unit_index);
	struct unit_datum *vehicle = unit->object.parent_object_index != NONE ?
		vehicle_try_and_get(unit->object.parent_object_index) : NULL;
	struct unit_seat *seat = vehicle ? bots_vehicles_seat(vehicle, unit->unit.parent_seat_index) : NULL;

	*vehicle_index = seat ? unit->object.parent_object_index : NONE;
	return seat ? bots_vehicles_seat_kind(seat) : _bots_seat_none;
}

boolean bots_vehicles_sound(long vehicle_index)
{
	struct unit_datum *vehicle = vehicle_try_and_get(vehicle_index);

	return vehicle && !TEST_FLAG(vehicle->object.damage_flags, _object_dead_bit) &&
		!TEST_FLAG(vehicle->unit.flags, _unit_not_enterable_by_player_bit) && !vehicle_is_flipped(vehicle_index);
}

static boolean bots_vehicles_slow(struct unit_datum const *vehicle)
{
	real_vector3d const *velocity = &vehicle->object.translational_velocity;

	return velocity->i * velocity->i + velocity->j * velocity->j + velocity->k * velocity->k <
		BOTS_BOARDING_SPEED * BOTS_BOARDING_SPEED;
}

boolean bots_vehicles_find_ride(long unit_index, real_point3d const *position, real reach, long passed_over_index,
	struct bots_seat *seat)
{
	struct object_iterator iterator;
	short best_kind = _bots_seat_none;
	real best_distance = reach;

	object_iterator_new(&iterator, _object_mask_vehicle, 0);
	while (object_iterator_next(&iterator))
	{
		struct unit_datum *vehicle = vehicle_get(iterator.index);
		real dx = vehicle->object.position.x - position->x, dy = vehicle->object.position.y - position->y;
		short seat_index;

		if (iterator.index == passed_over_index || vehicle->unit.driver_object_index == NONE ||
			dx * dx + dy * dy > reach * reach || !bots_vehicles_sound(iterator.index) || !bots_vehicles_slow(vehicle))
		{
			continue;
		}
		for (seat_index = 0; bots_vehicles_seat(vehicle, seat_index); seat_index++)
		{
			struct bots_seat found;
			real distance;

			found.vehicle_index = iterator.index;
			found.seat_index = seat_index;
			found.kind = bots_vehicles_seat_kind(bots_vehicles_seat(vehicle, seat_index));
			if (found.kind < best_kind || !bots_vehicles_seat_open(unit_index, &found))
				continue;
			distance = distance3d(&found.entrance, position);
			if (distance < best_distance || found.kind > best_kind)
			{
				*seat = found;
				best_kind = found.kind;
				best_distance = distance;
			}
		}
	}
	return best_kind != _bots_seat_none;
}

/* whether a person of the unit's team, on foot, stands nearer to the point */
static boolean bots_vehicles_person_nearer(long unit_index, real_point3d const *point, real distance)
{
	struct data_iterator iterator;
	struct player_datum *player;

	data_iterator_new(&iterator, player_data);
	while ((player = (struct player_datum *)data_iterator_next(&iterator)) != NULL)
	{
		struct unit_datum *unit;

		if (player->unit_index == NONE || player->unit_index == unit_index ||
			bots_machine_is_bot(player->network_player_data.machine_index))
		{
			continue;
		}
		unit = unit_get(player->unit_index);
		if (unit->object.parent_object_index == NONE &&
			!game_team_is_enemy(unit->object.owner_team_index, unit_get(unit_index)->object.owner_team_index) &&
			distance3d(&unit->object.position, point) < distance)
		{
			return TRUE;
		}
	}
	return FALSE;
}

static boolean bots_vehicles_drivable(short type)
{
	return type == _bots_vehicle_warthog || type == _bots_vehicle_tank || type == _bots_vehicle_ghost;
}

boolean bots_vehicles_find_free(long unit_index, real_point3d const *position, real reach, long passed_over_index,
	struct bots_seat *seat)
{
	struct object_iterator iterator;
	real best_distance = reach;
	boolean result = FALSE;

	object_iterator_new(&iterator, _object_mask_vehicle, 0);
	while (object_iterator_next(&iterator))
	{
		struct unit_datum *vehicle = vehicle_get(iterator.index);
		real distance = distance3d(&vehicle->object.position, position);
		struct bots_seat found;

		if (iterator.index == passed_over_index || vehicle->unit.driver_object_index != NONE || distance >= best_distance ||
			!bots_vehicles_drivable(vehicle_get_type(iterator.index)) || !bots_vehicles_sound(iterator.index) ||
			!bots_vehicles_slow(vehicle))
		{
			continue;
		}
		found.vehicle_index = iterator.index;
		for (found.seat_index = 0; bots_vehicles_seat(vehicle, found.seat_index); found.seat_index++)
		{
			found.kind = bots_vehicles_seat_kind(bots_vehicles_seat(vehicle, found.seat_index));
			if (found.kind == _bots_seat_driver)
				break;
		}
		if (!bots_vehicles_seat(vehicle, found.seat_index) || !bots_vehicles_seat_open(unit_index, &found) ||
			bots_vehicles_person_nearer(unit_index, &found.entrance, distance))
		{
			continue;
		}
		*seat = found;
		best_distance = distance;
		result = TRUE;
	}
	return result;
}

boolean bots_vehicles_seat_open(long unit_index, struct bots_seat *seat)
{
	struct unit_datum *vehicle = vehicle_try_and_get(seat->vehicle_index);
	struct unit_seat *definition = vehicle ? bots_vehicles_seat(vehicle, seat->seat_index) : NULL;
	real_point3d seat_position;

	return definition && definition->label[0] != 0 && bots_vehicles_sound(seat->vehicle_index) &&
		unit_can_enter_seat(unit_index, seat->vehicle_index, seat->seat_index, NULL) &&
		unit_get_seat_entrance_point(unit_index, seat->vehicle_index, seat->seat_index, &seat->entrance, &seat_position, NULL);
}

long bots_vehicles_weapon(long vehicle_index)
{
	struct unit_datum *vehicle = vehicle_try_and_get(vehicle_index);

	return vehicle && vehicle->unit.current_weapon_index != NONE ?
		unit_inventory_get_weapon(vehicle_index, vehicle->unit.current_weapon_index) : NONE;
}

/* ---------- driving */

/* the ticks between two looks at the way it made, the units that are too few
for them (a Ghost that turns about takes most of a second), the ticks it backs
off then, and how often within the seconds after which it is stuck for good */
#define BOTS_WAY_TICKS 45
#define BOTS_WAY_LEAST 0.8f
#define BOTS_BACKWARDS_TICKS 40
#define BOTS_STUCK_TIMES 4
#define BOTS_STUCK_SECONDS 15

void bots_vehicles_driving_reset(struct bots_driving *driving)
{
	driving->looked_at_tick = NONE;
	driving->backwards_until_tick = 0;
	driving->side = 1.0f;
	driving->times_stuck = 0;
	driving->last_stuck_tick = 0;
	driving->held_up_since_tick = NONE;
}

boolean bots_vehicles_steer(struct bots_driving *driving, short type, real yaw, real_point3d const *position, real direction, real distance,
	long now, real *facing, real *throttle)
{
	real off = (real)atan2(sin(direction - yaw), cos(direction - yaw));
	real turn = (real)fabs(off);

	if (now < driving->backwards_until_tick)
	{
		*facing = yaw + driving->side * 0.8f;
		*throttle = -1.0f;
		return TRUE;
	}
	*facing = direction;
	if (type == _bots_vehicle_ghost)
		*throttle = turn < 0.5f ? 1.0f : turn < 1.2f ? 0.4f : 0.0f;
	/* (a point beside or behind it and near: backwards, its front comes
	round; further off a bend at half speed) */
	else if (turn > 1.4f && distance < 8.0f)
		*throttle = -0.7f;
	else
		*throttle = turn < 0.4f ? 1.0f : turn < 1.0f ? 0.7f : 0.5f;
	/* (a new look after a pause too: it waited, or fought) */
	if (driving->looked_at_tick == NONE || now - driving->looked_at_tick > BOTS_WAY_TICKS * 2)
	{
		driving->looked_at_tick = now;
		driving->looked_at_point = *position;
	}
	if (now - driving->looked_at_tick < BOTS_WAY_TICKS)
		return TRUE;
	if (distance3d(position, &driving->looked_at_point) >= BOTS_WAY_LEAST)
	{
		driving->looked_at_tick = now;
		driving->looked_at_point = *position;
		return TRUE;
	}
	/* (it got nowhere: back, its front to the other side) */
	driving->times_stuck = now - driving->last_stuck_tick < TICKS_PER_SECOND * BOTS_STUCK_SECONDS ?
		(short)(driving->times_stuck + 1) : 1;
	driving->last_stuck_tick = now;
	driving->looked_at_tick = NONE;
	driving->backwards_until_tick = now + BOTS_BACKWARDS_TICKS;
	driving->side = off > 0.0f ? -1.0f : 1.0f;
	return driving->times_stuck < BOTS_STUCK_TIMES;
}

void bots_vehicles_mind_people(struct bots_driving *driving, boolean before_it, long now, real *facing, real *throttle)
{
	if (!before_it || *throttle <= 0.0f)
	{
		/* (a moment without him is no way free) */
		if (driving->held_up_since_tick != NONE && now - driving->held_up_since_tick > TICKS_PER_SECOND * 4)
			driving->held_up_since_tick = NONE;
		return;
	}
	if (driving->held_up_since_tick == NONE)
		driving->held_up_since_tick = now;
	if (now - driving->held_up_since_tick < TICKS_PER_SECOND * 3 / 2)
	{
		*throttle = 0.0f;
		return;
	}
	*facing += driving->side * 0.9f;
	*throttle = 0.4f;
}

void bots_vehicles_fight_moves(short type, real distance, real strafe, real *ahead, real *sideways)
{
	*sideways = 0.0f;
	if (type == _bots_vehicle_tank)
	{
		/* (its shell bursts: not beside itself) */
		*ahead = distance > 20.0f ? 0.7f : distance < 8.0f ? -0.6f : 0.0f;
		return;
	}
	/* (near, it runs him over; else round him) */
	*ahead = distance > 10.0f || distance < 4.0f ? 1.0f : 0.3f;
	if (distance >= 4.0f && distance <= 10.0f)
		*sideways = strafe;
}
