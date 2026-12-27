/*
LIGHT_STILL.C

Halo 360 FPS (scan fixes, 2026-12-15). Each tick
object_update had every light of a unit, item or projectile taken off the
light partition's cluster lists and put back (object_connect_lights:
light_disconnect_from_map, light_reconnect_to_map), whether it had moved or
not: weapons lying still included. The clusters a light is put in come from
its bounding sphere and its location alone (cluster_partition_reconnect:
structure_clusters_in_sphere), so a light whose sphere and location are bit
for bit those of its last connection would be put back in the same
clusters. light_move_on_map (object_lights.c) leaves such a light where it
is. What changes: a light put back goes first in each of its clusters'
lists, so the lists' order is not the old code's.

This keeps each connection's sphere and location by the light's absolute
index (any connection: light_reconnect_to_map records it), forgotten when a
game state is loaded or a map begins (game_state.c). A light taken off by
anything else is not connected, and is put back the old way.
HALO_XENON_SCAN_VERIFY=1 counts the lights moved and kept ("scan verify:
lights kept ..." every 300 ticks) and checks each kept light's clusters
against the ones a reconnect would give (object_lights.c).
*/

#include "cseries.h"
#include "objects/objects.h"
#include "game/game.h"
#include "render/render.h"
#include "light_still.h"

#include <stdlib.h>
#include <string.h>

void platform_log(char const *format, ...);

struct light_still_entry
{
	long light_index;
	long epoch;
	real_point3d position;
	real radius;
	long leaf_index;
	long cluster_index;
};

/* (the entries on the heap, made at the first connection: 128 KB in the console's program, whose loader has a limit;
none made, no light is kept) */
static struct
{
	struct light_still_entry *entries;
	long epoch;
	unsigned long moved, kept;
	long last_line_tick;
} light_still = { NULL, 1, 0, 0, 0 };

static void light_still_entry_make(
	long light_index,
	real_point3d const *position,
	real radius,
	struct location const *location,
	struct light_still_entry *entry)
{
	memset(entry, 0, sizeof(*entry));
	entry->light_index = light_index;
	entry->epoch = light_still.epoch;
	entry->position = *position;
	entry->radius = radius;
	entry->leaf_index = location->leaf_index;
	entry->cluster_index = location->cluster_index;
}

void light_still_record(
	long light_index,
	real_point3d const *position,
	real radius,
	struct location const *location)
{
	long absolute_index = DATUM_INDEX_TO_ABSOLUTE_INDEX(light_index);

	if (!light_still.entries && !(light_still.entries = calloc(MAXIMUM_LIGHTS_PER_MAP, sizeof(*light_still.entries))))
		return;
	if (absolute_index < MAXIMUM_LIGHTS_PER_MAP)
		light_still_entry_make(light_index, position, radius, location, &light_still.entries[absolute_index]);
}

boolean light_still_same(
	long light_index,
	real_point3d const *position,
	real radius,
	struct location const *location)
{
	long absolute_index = DATUM_INDEX_TO_ABSOLUTE_INDEX(light_index);
	struct light_still_entry now;

	if (!light_still.entries || absolute_index >= MAXIMUM_LIGHTS_PER_MAP)
		return FALSE;
	light_still_entry_make(light_index, position, radius, location, &now);
	return !memcmp(&now, &light_still.entries[absolute_index], sizeof(now));
}

void light_still_count(
	boolean kept)
{
	long tick = game_time_get();

	if (kept)
		light_still.kept++;
	else
		light_still.moved++;
	if (tick >= light_still.last_line_tick + 300 || tick < light_still.last_line_tick)
	{
		light_still.last_line_tick = tick;
		platform_log("scan verify: tick %ld lights kept %lu, moved %lu", tick, light_still.kept, light_still.moved);
	}
}

void light_still_forget(
	void)
{
	light_still.epoch++;
}
