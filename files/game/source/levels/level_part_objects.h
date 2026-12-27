/*
LEVEL_PART_OBJECTS.H

Halo 360 FPS (2026-12-21): which of the scenario's scenery stands in a part of the level (its structure bsp), found
beforehand.

The first time a part is entered the game asks of every piece of scenery and every light fixture the scenario has whether its
position, or the middle of its model, is inside the part (source/objects/object_types.c, object_types_place_objects): a
matrix from three angles and two walks down the part's tree each, for all of the level's, in the step in which the part
changes. The answers follow from the tags alone. So the thread that prepares the part (level_part_ahead.c) asks them of its
copy with the same function, and the step finds them made.
*/
#ifndef __LEVEL_PART_OBJECTS_H
#define __LEVEL_PART_OBJECTS_H

struct bsp3d;
struct scenario_object_datum;
struct tag_block;

/* (object_types.c) whether it stands in the part of this tree; NONE: nothing the game asks about (no palette entry, no tag) */
short object_type_scenario_object_in_bsp(
	struct scenario_object_datum const *scenario_object,
	struct tag_block const *scenario_palette,
	struct bsp3d const *bsp);

/* a part's answers, type by type, a byte each: 0, 1 or NONE */
#define LEVEL_PART_OBJECT_TYPES 16
struct level_part_objects
{
	void *memory;                 /* the system's; NULL: none were made */
	signed char *answers[LEVEL_PART_OBJECT_TYPES];
	long counts[LEVEL_PART_OBJECT_TYPES];
};

/* made on any thread, one at a time, from the tree of the part's copy; `breathe` as it goes */
void level_part_objects_make(
	struct bsp3d const *bsp,
	struct level_part_objects *made,
	void (*breathe)(void));

/* put to use for the part that is entered now, the ones before given back; NULL: none */
void level_part_objects_use(
	struct level_part_objects const *made);

/* (object_types.c) the answers for this type's `count` placements in the part just entered, or NULL: ask */
signed char const *level_part_objects_answers(
	short object_type,
	long count);

#endif
