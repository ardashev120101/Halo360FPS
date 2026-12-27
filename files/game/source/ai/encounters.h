/*
ENCOUNTERS.H

file has inline function assertions.
*/

#ifndef __ENCOUNTERS_H
#define __ENCOUNTERS_H
#pragma once

/* ---------- headers */

#include "math/real_math.h"

/* ---------- constants */

#define MAXIMUM_SQUADS_PER_ENCOUNTER 64
#define MAXIMUM_SQUADS_PER_MAP 1024

#define MAXIMUM_PLATOONS_PER_ENCOUNTER 32
#define MAXIMUM_PLATOONS_PER_MAP 256

/* ---------- macros */

#define encounter_get(index)			((struct encounter_datum *)datum_get(encounter_data, (index)))
#define encounter_try_and_get(index)	((struct encounter_datum *)datum_try_and_get(encounter_data, (index)))

/* ---------- structures */

struct actor_datum;
struct actor_iterator;
struct encounter_actor_iterator;
struct encounter_iterator;

struct encounter_datum
{
	short identifier;
	short team_index;
	short squad_base;
	short squad_count;
	short platoon_base;
	short platoon_count;
	boolean force_active;
	boolean active;
	short remain_active_timer;
	long last_active_time;
	long first_actor_index;
	short original_count;
	short prebattle_living_count;
	short unique_leader_count;
	boolean is_prevehicle_encounter;
	short link_encounter_count;
	short link_encounter_indices[3];
	boolean status_dirty;
	short current_count;
	short current_swarm_count;
	short current_in_combat_count;
	short current_fighting_count;
	real current_strength_fraction;
	long first_pursuit_index;
	boolean respawn_enabled;
	short respawn_delay_ticks;
	boolean blind;
	boolean deaf;
	boolean stand_down;
	boolean enemy_target;
	boolean enemy_alive;
	boolean enemy_visible;
	boolean enemy_traitor;
	boolean post_combat;
	boolean post_combat_delay;
	short post_combat_delay_timer;
	short enemies_defeated;
	long enemy_visible_timer;
	long enemy_alive_timer;
	long corpse_ignore_time;
	long last_grenade_throw_time;
	boolean playfighting;
	short follow_target_type;
	
	union
	{
		long follow_target_unit_index;
		long follow_target_ai_index;
	};

	real follow_target_distance;
};

struct squad_datum
{
	unsigned long required_locations[1];
	unsigned long unused_locations[1];
	real major_upgrade_error;
	short respawn_actors_left;
	short respawn_delay_ticks;
	boolean automatic_migration_target;
	boolean delay_timer_started;
	short delay_timer;
	boolean disable_dormant;
	short original_count;
	short current_count;
	short current_swarm_count;
	real current_strength_fraction;
};

struct platoon_datum
{
	boolean defending;
	boolean maneuvering;
	boolean maneuver_disable;
	short original_count;
	short current_count;
	short current_swarm_count;
	real current_strength_fraction;
};

/* port (Halo 360 FPS tick-mt): how many of an encounter may look for somebody, or go after him, at once, and how many others were at it
when they were counted. Of those who set out in one step each counted the others as they were before it, so whoever sets out takes one of the
places that were free then (encounter_take_pursuit_place) */
enum
{
	_pursuit_place_none,
	_pursuit_place_searching,        /* he goes to look where he last saw somebody, and is not sure of him */
	_pursuit_place_fleeing,          /* he searches there */
	_pursuit_place_pursuing,         /* he goes on from there */
	NUMBER_OF_PURSUIT_PLACES
};
struct encounter_pursuit_places
{
	long encounter_index;            /* NONE: there is no limit, and nobody counts him */
	boolean may_lead;                /* he is of a kind that may lead a group (elites, hunters, the flood): he counts those who lead, everybody else those who lead nobody */
	boolean leads;                   /* he does, and is counted among them. One of that kind who leads nobody is counted among the others: he goes whoever goes, and his
		place is one less for them */
	boolean stays_to_lead;           /* one who leads goes after nobody himself (elites, hunters; the flood does) */
	short own;                       /* what he who asks is at already: that place he has */
	short taken[2][NUMBER_OF_PURSUIT_PLACES]; /* by those who lead nobody, and by those who lead */
	short most[NUMBER_OF_PURSUIT_PLACES];
};

/* ---------- prototypes/ENCOUNTERS.C */

void encounters_initialize(
	void);
void encounters_dispose(
	void);
void encounters_dispose_from_old_map(
	void);
void encounters_initialize_for_new_map(
	void);
void encounters_create_for_new_map(
	void);
void encounters_update(
	void);
void encounters_update_dirty_status(
	void);
void encounter_iterator_new(
	struct encounter_iterator *iterator,
	boolean active_only);
struct encounter_datum *encounter_iterator_next(
	struct encounter_iterator *iterator);
void encounter_update_status(
	long encounter_index);
void encounter_create(
	long encounter_index,
	short desired_platoon_index,
	short desired_squad_index);
short encounter_get_actor_starting_location(
	long encounter_index,
	long squad_index,
	boolean spawning);
void encounter_actor_iterator_new(
	struct encounter_actor_iterator *iterator,
	long encounter_index);
struct actor_datum *encounter_actor_iterator_next(
	struct encounter_actor_iterator *iterator);
struct actor_datum *encounter_actor_iterator_prev(
	struct encounter_actor_iterator *iterator);
struct actor_datum *actor_iterator_next(
	struct actor_iterator *iterator);
void encounter_compute_activation_cluster_bit_vector(
	long encounter_index,
	boolean update_actor_dormancy,
	long bit_vector_size,
	unsigned long const *active_area,
	unsigned long *bit_vector);
long encounter_get_by_name(
	char const *encounter_name);
void encounter_modify_pursuit_desires(
	long encounter_index,
	short squad_index,
	boolean *pursue_tenacious,
	short *group_pursuit_restriction,
	boolean *group_pursuit_controller,
	short *desired_target_search,
	short *desired_pursuit,
	short *desired_pursuit_search);
void encounter_determine_pursuit_availability(
	long encounter_index,
	long actor_index,
	short group_pursuit_restriction,
	boolean group_pursuit_controller,
	boolean *allow_target_uncover,
	boolean *allow_indefinite_target_uncover,
	boolean *allow_target_search,
	boolean *allow_pursuit,
	boolean *allow_pursuit_search,
	boolean *controlling_group_pursuit,
	boolean *controlled_by_group_pursuit,
	boolean *wait_after_pursuit,
	struct encounter_pursuit_places *places); /* port */
/* port (Halo 360 FPS tick-mt): he sets out: 1, one of the places is his. 0: others who set out in this very step have them all
(game/source/scheduler/ai_claims.h) */
boolean encounter_take_pursuit_place(
	long actor_index,
	struct encounter_pursuit_places const *places,
	short place);
/* the same asked before he looks where to go */
boolean encounter_pursuit_place_left(
	long actor_index,
	struct encounter_pursuit_places const *places,
	short place);
boolean encounter_link_activation(
	long encounter_index,
	short link_encounter_index);
void encounter_attach_actor(
	long actor_index,
	long encounter_index,
	short squad_index,
	boolean has_previous_team);
void encounter_detach_actor(
	long actor_index,
	boolean died);
void encounterless_attach_actor(
	long actor_index);
void encounterless_detach_actor(
	long actor_index);
void encounter_attach_unit(
	long encounter_index,
	long unit_index);
void encounter_force_activate(
	long encounter_index);
void encounter_force_deactivate(
	long encounter_index);
void encounter_squad_timer_expire(
	long encounter_index,
	short squad_index);
boolean encounter_spawn_actor(
	long encounter_index,
	short squad_index);
void encounter_stand_down(
	long encounter_index);
void encounters_unit_died(
	long unit_index);

void encounter_build_firing_position_owner_actor_indices(
	long encounter_index,
	long *owner_actor_indices);
void encounter_verify_firing_position_owner_actor_indices(
	long encounter_index);
boolean encounter_mark_examined_pursuit_position(
	long encounter_index,
	long actor_index,
	short firing_position_index,
	long history_start_time);
boolean encounter_pursuit_position_already_examined(
	long encounter_index,
	long actor_index,
	short firing_position_index,
	long start_time,
	short *examined_count,
	long *last_examined_time);
void encounter_set_respawn(
	long encounter_index,
	boolean respawn);
void encounter_set_deaf(
	long encounter_index,
	boolean deaf);
void actor_iterator_new(
	struct actor_iterator *iterator,
	boolean active_only);
void encounter_set_blind(
	long encounter_index,
	boolean blind);

/* ---------- globals */

extern struct data_array *encounter_data;
extern struct platoon_datum *platoon_array;
extern struct squad_datum *squad_array;
extern struct data_array *pursuit_data;

/* ---------- public code */

__inline struct squad_datum *encounter_get_squad(
	struct encounter_datum *encounter,
	short squad_index)
{
	short squad_absolute_index;

	match_assert("c:\\halo\\source\\ai\\encounters.h", 220, squad_index>=0 && squad_index<MAXIMUM_SQUADS_PER_ENCOUNTER && squad_index<encounter->squad_count);

	squad_absolute_index = squad_index + encounter->squad_base;
	match_assert("c:\\halo\\source\\ai\\encounters.h", 223, squad_absolute_index>=0 && squad_absolute_index<MAXIMUM_SQUADS_PER_MAP);

	return &squad_array[squad_absolute_index];
}

__inline struct platoon_datum *encounter_get_platoon(
	struct encounter_datum *encounter,
	short platoon_index)
{
	short platoon_absolute_index;

	match_assert("c:\\halo\\source\\ai\\encounters.h", 234, platoon_index>=0 && platoon_index<MAXIMUM_PLATOONS_PER_ENCOUNTER && platoon_index<encounter->platoon_count);

	platoon_absolute_index = platoon_index + encounter->platoon_base;
	match_assert("c:\\halo\\source\\ai\\encounters.h", 237, platoon_absolute_index>=0 && platoon_absolute_index<MAXIMUM_PLATOONS_PER_MAP);

	return &platoon_array[platoon_absolute_index];
}

#endif // __ENCOUNTERS_H
