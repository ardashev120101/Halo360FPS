/*
FIRING_NEAR.C: see firing_near.h.
*/
#include <stdlib.h>

#include "cseries.h"
#include "ai/ai.h"
#include "ai/ai_scenario_definitions.h"
#include "ai/path.h"
#include "scenario/scenario.h"
#include "scenario/scenario_definitions.h"
#include "tag_files/tag_groups.h"
#include "firing_near.h"

void platform_log(char const *format, ...);

#define NEAR_DISTANCE 4.0f                 /* (actor_nearby_firing_positions') */
#define KNOWN 0x80000000u                  /* a place's top bit: asked before; the others are the groups' */
#define GROUPS 31
#define NOT_KEPT 0xffffffffu

/* a place for each position, encounter after encounter; where an encounter's begin */
static struct
{
	long encounters;                       /* 0: nothing is kept */
	unsigned int *firsts, *places;
} kept;

void firing_near_dispose(
	void)
{
	free(kept.firsts);
	kept.firsts = kept.places = NULL;
	kept.encounters = 0;
}

void firing_near_structure_bsp_loaded(
	void)
{
	struct scenario *scenario = global_scenario_get();
	long encounter_index, encounters, left_out = 0;
	unsigned long positions = 0, bytes;

	firing_near_dispose();
	encounters = scenario ? scenario->ai_encounters.count : 0;
	if (encounters <= 0)
		return;
	for (encounter_index = 0; encounter_index < encounters; encounter_index++)
		positions += TAG_BLOCK_GET_ELEMENT(&scenario->ai_encounters, encounter_index, struct encounter_definition)
			->firing_positions.count;
	/* (malloc, not calloc: the game's free is its own, and takes only what its own malloc gave: halo_dd22 crashed at the
	second part of a level it loaded) */
	bytes = ((unsigned long)encounters + positions) * sizeof(unsigned int);
	kept.firsts = malloc(bytes);
	if (!kept.firsts)
	{
		platform_log("firing near: no memory for %lu positions: each is asked the long way", positions);
		return;
	}
	csmemset(kept.firsts, 0, bytes);
	kept.places = kept.firsts + encounters;
	positions = 0;
	for (encounter_index = 0; encounter_index < encounters; encounter_index++)
	{
		struct encounter_definition *encounter = TAG_BLOCK_GET_ELEMENT(&scenario->ai_encounters, encounter_index,
			struct encounter_definition);
		long index;

		kept.firsts[encounter_index] = (unsigned int)positions;
		for (index = 0; index < encounter->firing_positions.count; index++)
		{
			short group = TAG_BLOCK_GET_ELEMENT(&encounter->firing_positions, index,
				struct firing_position_definition)->group_index;

			if (group < 0 || group >= GROUPS)
				kept.firsts[encounter_index] = NOT_KEPT;
		}
		left_out += kept.firsts[encounter_index] == NOT_KEPT;
		positions += encounter->firing_positions.count;
	}
	kept.encounters = encounters;
	platform_log("firing near: %lu positions of %ld encounters, %lu KB; %ld encounters asked the long way", positions,
		encounters, bytes >> 10, left_out);
}

/* the search actor_nearby_firing_positions makes, once for all groups */
static unsigned int groups_near(
	struct encounter_definition *encounter,
	struct firing_position_definition *from)
{
	struct path_input input;
	struct path_state state;               /* (82 KB of the thread's stack, as there) */
	unsigned int groups = 0;
	long index;

	path_input_new(&input, 0.0f, TRUE, NONE);
	path_input_set_start(&input, &from->position, from->surface_index);
	path_input_set_search_bounds(&input, NEAR_DISTANCE);
	path_state_new(&input, &state, NULL);
	path_state_find(&state);
	for (index = 0; index < encounter->firing_positions.count; index++)
	{
		struct firing_position_definition *to = TAG_BLOCK_GET_ELEMENT(&encounter->firing_positions, index,
			struct firing_position_definition);
		real distance;

		if (TEST_FLAG(groups, to->group_index) ||
			!(distance_squared3d(&from->position, &to->position) < NEAR_DISTANCE * NEAR_DISTANCE))
		{
			continue;
		}
		path_state_estimated_distance(&state, &to->position, to->surface_index, &distance, NULL, NULL);
		if (distance < NEAR_DISTANCE)
			groups |= FLAG(to->group_index);
	}
	return groups;
}

boolean firing_near_groups(
	long encounter_index,
	short position_index,
	unsigned long *groups)
{
	unsigned int *place, known;

	if (encounter_index < 0 || encounter_index >= kept.encounters || kept.firsts[encounter_index] == NOT_KEPT)
		return FALSE;
	place = &kept.places[kept.firsts[encounter_index] + position_index];
	known = __atomic_load_n(place, __ATOMIC_RELAXED);
	if (!(known & KNOWN))
	{
		struct encounter_definition *encounter = TAG_BLOCK_GET_ELEMENT(&global_scenario_get()->ai_encounters,
			encounter_index, struct encounter_definition);

		known = KNOWN | groups_near(encounter, TAG_BLOCK_GET_ELEMENT(&encounter->firing_positions, position_index,
			struct firing_position_definition));
		__atomic_store_n(place, known, __ATOMIC_RELAXED);
	}
	*groups = known & ~KNOWN;
	return TRUE;
}

