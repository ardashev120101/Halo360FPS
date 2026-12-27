/*
NODE_MATRICES_STILL.C

Halo 360 FPS (scan fixes, 2026-12-15). Of the node
matrix computations of a30's fight, about half are of objects with no
animation graph and no parent (mostly scenery), whose position, facing and
scale had not changed since their last one. For such an object
object_compute_node_matrices reads only:
  - the model's default node orientations, the definition's physics centre of
    mass, origin offset, bounding offset and radius (tag data: fixed),
  - the object's position, forward, up, scale and mirrored flag,
and writes only the node matrices, the node orientations (the model's
scaled), the bounding sphere and the bounds cache (object_bounds_cache.c).
No animation graph (the object's and its definition's: no animation, overlay,
type preprocessing, postprocessing in object_update, interpolation) and no
parent (no parent node matrix) are what make that so.

So each computation on the game's thread keeps its inputs here, by the
object's absolute index, and object_update skips the next computation when
the object still qualifies and its inputs are bit for bit the same. A
computation by any caller keeps its own inputs (or forgets the object, one
that does not qualify), so a record always describes the matrices the
object has, unless something else writes them: nothing in the game does for
such an object (no postprocessing without an animation graph), which
HALO_XENON_SCAN_VERIFY=1 checks on every skip. Forgotten when a game state is
loaded or a map begins (game_state.c), as the bounds cache is. The drawing's
side neither records nor skips.
*/

#include "cseries.h"
#include "objects/objects.h"
#include "models/model_definitions.h"
#include "drawing/draw_hand_over.h"
#include "node_matrices_still.h"

#include <stdlib.h>
#include <string.h>

void platform_log(char const *format, ...);
void object_compute_node_matrices(long object_index);
/* object_bounds_cache.c's */
void object_bounds_cache_update(long object_index, short object_type, real_point3d const *center, real radius);

struct node_matrices_inputs
{
	long object_index;
	long definition_index;
	real_point3d position;
	real_vector3d forward;
	real_vector3d up;
	real scale;
	long mirrored;
};

/* (on the heap, made at the first computation: 52 bytes an object would take 426 KB of the console's program,
whose loader has a limit; none made, nothing is skipped) */
struct node_matrices_record
{
	struct node_matrices_inputs inputs;
	long epoch;
};

static struct
{
	struct node_matrices_record *records;
	long current_epoch;
} node_matrices_still = { NULL, 1 };

static boolean node_matrices_still_qualifies(
	struct object_datum const *object)
{
	return object->object.parent_object_index == NONE &&
		object->object.animation.animation_graph_index == NONE &&
		object_definition_get(object->definition_index)->object.animation_graph.index == NONE &&
		!object->object.animation.interpolation_frame_count;
}

static void node_matrices_still_inputs(
	long object_index,
	struct object_datum const *object,
	struct node_matrices_inputs *inputs)
{
	memset(inputs, 0, sizeof(*inputs));
	inputs->object_index = object_index;
	inputs->definition_index = object->definition_index;
	inputs->position = object->object.position;
	inputs->forward = object->object.forward;
	inputs->up = object->object.up;
	inputs->scale = object->object.scale;
	inputs->mirrored = TEST_FLAG(object->object.flags, _object_mirrored_bit) ? 1 : 0;
}

void node_matrices_still_record(
	long object_index)
{
	long absolute_index = DATUM_INDEX_TO_ABSOLUTE_INDEX(object_index);
	struct object_datum const *object;

	if (halo_draw_side())
		return;
	if (!node_matrices_still.records &&
		!(node_matrices_still.records = calloc(MAXIMUM_OBJECTS_PER_MAP, sizeof(*node_matrices_still.records))))
		return;
	object = object_get(object_index);
	if (node_matrices_still_qualifies(object))
	{
		node_matrices_still_inputs(object_index, object, &node_matrices_still.records[absolute_index].inputs);
		node_matrices_still.records[absolute_index].epoch = node_matrices_still.current_epoch;
	}
	else
	{
		node_matrices_still.records[absolute_index].epoch = 0;
	}
}

boolean node_matrices_still_unchanged(
	long object_index)
{
	long absolute_index = DATUM_INDEX_TO_ABSOLUTE_INDEX(object_index);
	struct object_datum const *object;
	struct node_matrices_inputs now;
	struct node_matrices_record const *record;

	if (!node_matrices_still.records)
		return FALSE;
	record = &node_matrices_still.records[absolute_index];
	if (record->epoch != node_matrices_still.current_epoch || record->inputs.object_index != object_index)
		return FALSE;
	object = object_get(object_index);
	if (!node_matrices_still_qualifies(object))
		return FALSE;
	node_matrices_still_inputs(object_index, object, &now);
	return !memcmp(&now, &record->inputs, sizeof(now));
}

void node_matrices_still_forget(
	void)
{
	node_matrices_still.current_epoch++;
}
