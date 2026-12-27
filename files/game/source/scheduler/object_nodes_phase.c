/*
OBJECT_NODES_PHASE.C

Halo 360 FPS tick-mt (2026-12-17): other objects' node matrices as they
were when the objects phase began.

While the phase's jobs run, an object's node matrices are read by other jobs (collision against it, attachments,
effects at its markers) while its own job computes new ones: a reader on another thread could see a matrix half
written. So during the phase the job that owns an object (the job of its root: tick_job_owns) works on a pending copy
of its matrices, made from the live ones the first time it asks; every other job reads the live ones, which nothing
writes until the phase ends. At the end the pending copies are put in, on the game's thread.

In order on one thread this is a behaviour change (variant B: a later root sees an earlier root's matrices as they
were at the phase's start, not as that root's update left them), the same at any thread count and in any order.
HALO_XENON_TICK_MT_NODES=0 turns it off (with HALO_XENON_TICK_MT=2 it is on).

With job semantics (on several threads, or the order test) the objects' positions are also copied at the phase's
start (object_phase_origin): object_get_origin gives another job's object as it was then (two bipeds pressed
together read each other's place: Blood Gulch's order test, tick 169). An object's position is measured from what it hangs
on, so what it hung on then is copied with it: its job may have let it go since, or hung it on another (2026-12-22: whoever
got out of a seat was read as standing at the middle of the level's coordinates).

Of units and machines, which move and which others run into, also how they stand and how fast they go (object_phase_orientation,
object_phase_velocities; 2026-12-23). Their own update writes these more than once: the speed wanted, then the speed that came
out of it; the direction laid flat, then turned. In between they are neither what was nor what will be, and another job that
asked at that moment got that.

The pending copies come from one block (made on the game's thread at the first phase), handed out by an atomic count;
when it is full the job works on the live matrices (as before this step) and the line says how often.
*/

#include <stdlib.h>
#include <string.h>

#include "cseries.h"
#include "math/real_math.h"
#include "objects/objects.h"
#include "speed/object_lines.h"

void platform_log(char const *format, ...);
int tick_job_owns(long object_index);
int tick_job_semantics(void);
int tick_rehung_planted(void);

struct phase_position
{
	long object_index;
	long parent_object_index;        /* what it is measured from: a node of this one (NONE: the level) */
	short parent_node_index;
	boolean motion;                  /* and there is a phase_motion of it */
	real_point3d position;
};
struct phase_motion
{
	real_vector3d translational_velocity, forward, up, angular_velocity;
};
static struct phase_position *phase_positions;
static struct phase_motion *phase_motions;
#define MOVE_THEMSELVES (_object_mask_unit | _object_mask_machine)
static volatile int positions_phase;

#define NODES_PHASE_BYTES (1024 * 1024)

struct nodes_pending
{
	long object_index;
	short size;
	real_matrix4x3 *pending;
};

static int nodes_on = -1;
static volatile int nodes_phase;
static char *nodes_block;
static volatile long nodes_used;
/* by absolute index: 1 + the object's entry in opened (0 none) */
/* (these on the heap, made with the block: in the program's data they took the console's program past the loader's
limit) */
static long *pending_of;
static struct nodes_pending *opened;
static volatile long opened_count;
static unsigned long full_count, peak_used;

/* every object's position as the phase begins (the game's thread; read by object_phase_origin) */
static void object_positions_copy(void)
{
	struct object_header_datum const *header, *end;
	static int asked_for_room;
	short index;

	if (!nodes_on || !object_header_data)
		return;
	if (!asked_for_room)
	{
		asked_for_room = 1;
		phase_positions = calloc(MAXIMUM_OBJECTS_PER_MAP, sizeof(*phase_positions));
		phase_motions = calloc(MAXIMUM_OBJECTS_PER_MAP, sizeof(*phase_motions));
		if (!phase_positions || !phase_motions)
			platform_log("tick jobs: FAULT: no room for %s as they are when a phase begins: other jobs read them live",
				phase_positions ? "the bodies' speeds" : "the bodies' places");
	}
	if (!phase_positions)
		return;
	header = (struct object_header_datum const *)object_header_data->data;
	end = header + object_header_data->count;
	/* (270 to 370 us of a phase, two phases a step, until 2026-12-22: each object was waited for) */
	for (index = 0; index < object_header_data->count && index < MAXIMUM_OBJECTS_PER_MAP; index++, header++)
	{
		objects_ask_ahead(header, end);
		if (header->identifier && header->datum)
		{
			phase_positions[index].object_index = DATUM_INDEX_NEW(index, header->identifier);
			phase_positions[index].position = header->datum->object.position;
			phase_positions[index].parent_object_index = header->datum->object.parent_object_index;
			phase_positions[index].parent_node_index = header->datum->object.parent_node_index;
			phase_positions[index].motion = phase_motions && TEST_FLAG(MOVE_THEMSELVES, header->type);
			if (phase_positions[index].motion)
			{
				phase_motions[index].translational_velocity = header->datum->object.translational_velocity;
				phase_motions[index].forward = header->datum->object.forward;
				phase_motions[index].up = header->datum->object.up;
				phase_motions[index].angular_velocity = header->datum->object.angular_velocity;
			}
		}
		else
			phase_positions[index].object_index = NONE;
	}
	positions_phase = 1;
}

/* inside a job with job semantics: another job's object as the phase began; NULL otherwise */
static struct phase_position const *phase_position_of(long object_index)
{
	const long absolute_index = DATUM_INDEX_TO_ABSOLUTE_INDEX(object_index);

	if (!positions_phase || !tick_job_semantics() || absolute_index < 0 || absolute_index >= MAXIMUM_OBJECTS_PER_MAP ||
		phase_positions[absolute_index].object_index != object_index || tick_job_owns(object_index))
		return NULL;
	return &phase_positions[absolute_index];
}

/* the node it hung on then: the live matrices are the phase's start's until it ends */
static real_matrix4x3 const *phase_parent_node(struct phase_position const *was)
{
	struct object_header_datum *header = object_header_try_and_get(was->parent_object_index);
	struct object_datum *parent = header ? header->datum : NULL;

	if (!parent || was->parent_node_index < 0 ||
		was->parent_node_index >= parent->object.node_matrices.size / (short)sizeof(real_matrix4x3))
		return NULL;
	return (real_matrix4x3 const *)object_header_block_get(was->parent_object_index, &parent->object.node_matrices) +
		was->parent_node_index;
}

/* where in the level it was; FALSE: the caller asks the object itself */
boolean object_phase_origin(long object_index, real_point3d *origin)
{
	struct phase_position const *was = phase_position_of(object_index);
	real_matrix4x3 const *node;

	if (!was)
		return FALSE;
	/* (planted, for a test: what is measured from the seat taken for a place in the level) */
	if (was->parent_object_index == NONE || (tick_rehung_planted() &&
		object_get(object_index)->object.parent_object_index == NONE))
	{
		*origin = was->position;
		return TRUE;
	}
	if (!(node = phase_parent_node(was)))
		return FALSE;
	matrix4x3_transform_point(node, &was->position, origin);
	return TRUE;
}

/* how it stood in the level (either may be NULL); FALSE: the caller asks the object itself */
boolean object_phase_orientation(long object_index, real_vector3d *forward, real_vector3d *up)
{
	struct phase_position const *was = phase_position_of(object_index);
	struct phase_motion const *motion;
	real_matrix4x3 const *node = NULL;

	if (!was || !was->motion || (was->parent_object_index != NONE && !(node = phase_parent_node(was))))
		return FALSE;
	motion = &phase_motions[DATUM_INDEX_TO_ABSOLUTE_INDEX(object_index)];
	if (!node)
	{
		if (forward)
			*forward = motion->forward;
		if (up)
			*up = motion->up;
		return TRUE;
	}
	if (forward)
		matrix4x3_transform_normal(node, &motion->forward, forward);
	if (up)
		matrix4x3_transform_normal(node, &motion->up, up);
	return TRUE;
}

/* how fast it went itself, whatever it hung on (either may be NULL); FALSE: the caller asks the object itself */
boolean object_phase_velocities(long object_index, real_vector3d *translational_velocity, real_vector3d *angular_velocity)
{
	struct phase_position const *was = phase_position_of(object_index);
	struct phase_motion const *motion;

	if (!was || !was->motion)
		return FALSE;
	motion = &phase_motions[DATUM_INDEX_TO_ABSOLUTE_INDEX(object_index)];
	if (translational_velocity)
		*translational_velocity = motion->translational_velocity;
	if (angular_velocity)
		*angular_velocity = motion->angular_velocity;
	return TRUE;
}

/* the phase begins (1) or ends (0); the game's thread, the jobs not running */
void object_nodes_phase(int begin)
{
	long index;

	if (nodes_on < 0)
		nodes_on = !(getenv("HALO_XENON_TICK_MT_NODES") && getenv("HALO_XENON_TICK_MT_NODES")[0] == '0');
	if (begin)
	{
		if (nodes_on && !nodes_block)
		{
			pending_of = calloc(MAXIMUM_OBJECTS_PER_MAP, sizeof(*pending_of));
			opened = calloc(MAXIMUM_OBJECTS_PER_MAP, sizeof(*opened));
			if (pending_of && opened)
				nodes_block = malloc(NODES_PHASE_BYTES);
		}
		nodes_phase = nodes_on && nodes_block;
		object_positions_copy();
		return;
	}
	positions_phase = 0;
	if (!nodes_phase)
		return;
	nodes_phase = 0;
	for (index = 0; index < MIN(opened_count, MAXIMUM_OBJECTS_PER_MAP); index++)
	{
		struct nodes_pending *entry = &opened[index];
		struct object_header_datum *header = object_header_try_and_get(entry->object_index);

		pending_of[DATUM_INDEX_TO_ABSOLUTE_INDEX(entry->object_index)] = 0;
		/* (an object deleted during the phase, its index perhaps used again: nothing to put in) */
		if (!header)
			continue;
		{
			struct object_datum *object = object_get(entry->object_index);
			short size = MIN(entry->size, object->object.node_matrices.size);

			if (size > 0)
				memcpy(object_header_block_get(entry->object_index, &object->object.node_matrices), entry->pending, size);
		}
	}
	if ((unsigned long)nodes_used > peak_used)
		peak_used = nodes_used;
	opened_count = 0;
	nodes_used = 0;
}

/* the node matrices the caller is to use: during the phase, its own objects' pending copy */
real_matrix4x3 *object_nodes_phase_matrices(long object_index, real_matrix4x3 *live, short size)
{
	long absolute_index;
	real_matrix4x3 *pending;

	if (!nodes_phase || size <= 0 || !tick_job_owns(object_index))
		return live;
	absolute_index = DATUM_INDEX_TO_ABSOLUTE_INDEX(object_index);
	if (pending_of[absolute_index] && opened[pending_of[absolute_index] - 1].object_index == object_index)
		return opened[pending_of[absolute_index] - 1].pending;
	{
		long bytes = (size + 15) & ~15, at = __sync_fetch_and_add(&nodes_used, bytes);

		if (at + bytes > NODES_PHASE_BYTES)
		{
			__sync_fetch_and_add(&full_count, 1);
			return live;
		}
		pending = (real_matrix4x3 *)(nodes_block + at);
	}
	{
		long slot = __sync_fetch_and_add(&opened_count, 1);

		if (slot >= MAXIMUM_OBJECTS_PER_MAP)
		{
			__sync_fetch_and_add(&opened_count, -1);
			__sync_fetch_and_add(&full_count, 1);
			return live;
		}
		memcpy(pending, live, size);
		opened[slot].object_index = object_index;
		opened[slot].size = size;
		opened[slot].pending = pending;
		pending_of[absolute_index] = slot + 1;
	}
	return pending;
}

/* for the "tick jobs" line: the largest pending block a phase, and how often it was full */
void object_nodes_phase_counts(unsigned long *peak_bytes, unsigned long *full)
{
	*peak_bytes = peak_used;
	*full = full_count;
	peak_used = 0;
	full_count = 0;
}
