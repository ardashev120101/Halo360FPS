/*
MARKER_CACHE.C

Halo 360 FPS (scan fixes, 2026-12-15): a model's
marker found by name (model_find_marker: a binary search of the model's
markers, comparing names with _stricmp) about 310 times a tick in a30's
fight (lights, units' heads and centres of mass, items), nearly always the
same names of the same models: the names are tag data and constants.

A small table by (model tag index, name pointer) keeps the marker index the
search found. An entry is taken only when the model still has that marker
and its name still matches the name asked for (one _stricmp instead of the
search's several), so a name pointer reused for another string, or a model
tag index reused by another map, gives the search's answer, not a stale one.
A search that finds nothing is not kept. Emptied when a map begins
(game_state.c). One table a side (the drawing's side asks too:
halo_draw_side). HALO_XENON_SCAN_VERIFY=1 searches anyway and compares.
*/

#include "cseries.h"
#include "models/models.h"
#include "models/model_definitions.h"
#include "drawing/draw_hand_over.h"
#include "marker_cache.h"

#include <stdint.h>
#include <string.h>

void platform_log(char const *format, ...);

enum
{
	MARKER_CACHE_ENTRIES = 512   /* a power of two; a30's fight asks for a few dozen pairs */
};

struct marker_cache_entry
{
	long model_index;
	char const *name;
	long epoch;
	short marker_index;
};

static struct
{
	struct marker_cache_entry entries[2][MARKER_CACHE_ENTRIES];
	long epoch;
} marker_cache = { .epoch = 1 };

static struct marker_cache_entry *marker_cache_entry_for(
	long model_index,
	char const *name)
{
	unsigned long key = (unsigned long)model_index * 2654435761UL ^ (unsigned long)((uintptr_t)name >> 2);

	key ^= key >> 15;
	return &marker_cache.entries[halo_draw_side()][key & (MARKER_CACHE_ENTRIES - 1)];
}

/* the marker the entry gives for this name of this model, if the model has it and it is named so (as the search compares); else NONE.
(The step's jobs share the entries, without a lock: another one may be writing this one now, for another model. So the marker is taken out once,
and it is that one the name is asked of: found by the order check, 2026-12-22. Until then it was read again
after the look, and could have been another model's by then) */
static short marker_cache_entry_marker(
	struct marker_cache_entry const *entry,
	long model_index,
	char const *name)
{
	const short marker_index = __atomic_load_n(&entry->marker_index, __ATOMIC_RELAXED);
	struct model *model;

	if (entry->epoch != marker_cache.epoch || entry->model_index != model_index || entry->name != name)
		return NONE;
	model = model_definition_get(model_index);
	return marker_index >= 0 && marker_index < model->markers.count &&
		!_stricmp(name, TAG_BLOCK_GET_ELEMENT(&model->markers, marker_index, struct model_marker)->name) ? marker_index : NONE;
}

short marker_cache_find(
	long model_index,
	char const *name)
{
	struct marker_cache_entry *entry;
	short marker_index;

	if (model_index == NONE || !name || !*name)
		return NONE;
	entry = marker_cache_entry_for(model_index, name);
	marker_index = marker_cache_entry_marker(entry, model_index, name);
	if (marker_index != NONE)
	{
		return marker_index;
	}
	marker_index = model_find_marker_by_search(model_index, name);
	if (marker_index != NONE)
	{
		entry->model_index = model_index;
		entry->name = name;
		entry->marker_index = marker_index;
		entry->epoch = marker_cache.epoch;
	}
	return marker_index;
}

void marker_cache_forget(
	void)
{
	marker_cache.epoch++;
}
