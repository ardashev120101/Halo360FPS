/*
RENDER_INTERPOLATION.C

Frames between the game's 30 Hz ticks, for the native ports (port/linux,
port/android, port/windows; see port/linux/README.md, "Frame rate").

The game simulates in 30 Hz ticks and originally drew one frame per tick.
The ports draw at the display's refresh rate instead, and every frame shows
the world between the last two ticks: after each tick the camera, every
object's node matrices and the first-person weapon's pose are kept, and a
frame blends the previous and the latest by how far the game clock has run
into the next tick. That puts what is drawn one tick (33 ms) behind the
simulation, the usual price of interpolation. (A Catmull-Rom spline would
also need the tick after the pair it spans: two ticks behind.)

Rotations are blended as quaternions (normalised lerp, taking the shorter
way round), positions and scales linearly. Anything that moves further than
a tick of motion plausibly allows (teleports, respawns, camera cuts) snaps
instead of sweeping across the world (a film's cut that the script marks, a
camera_set with no transition, is drawn as the new tick's own picture at any
distance: render_interpolation_camera_cut), and so does a pose whose nodes
moved too far for one tick: two snapshots of different poses (a model swapped,
another weapon's skeleton, a pose left from seconds before) blended node by
node stretch vertices across the screen. The first-person weapon's two poses
are told apart by the weapon and its animation graph instead, since its own
animations (a rocket launcher's melee) move further in a tick than any
distance that would tell them from another weapon's.

Particles, contrails and other effects already move every frame
(game_frame), so they need nothing here.

An object the distributed netcode moves to where the host has it
(game/source/online/network_objects.c) is drawn gliding there over a few ticks
rather than jumping: its snapshots move with it, and the difference is drawn
on top of it, whole until the next tick and fading from then on (no more than
a few world units of it: further is a jump). A local player's view glides so
with their unit, and with what it rides. A point placed on an object from the
tick, such as a nav marker, is moved as far as the object is drawn from there
(render_interpolation_object_point).
*/

#include "cseries.h"
#include "math/real_math.h"
#include "objects/objects.h"
#include "camera/camera_scripting.h"
#include "camera/director.h"
#include "camera/observer.h"
#include "cutscene/cinematics.h"
#include "game/players.h"
#include "render/render_cameras.h"
#include "units/units.h"
#include "gameplay/vehicle_riding.h"
#include "scheduler/wait_near.h"
#include "scheduler/frame_loops.h"
#include "camera_early.h"

/* game/source/platform/system/port_config.c */
int config_boolean(const char *name);
unsigned long config_changes(void);

#include <math.h>
#include <sched.h>
#include <stdlib.h>
#include <string.h>

/* ---------- constants */

/* (by absolute index: the object array's all) */
#define MAXIMUM_INTERPOLATED_OBJECTS MAXIMUM_OBJECTS_PER_MAP
#define MAXIMUM_INTERPOLATED_NODES 64

/* world units (10 feet each) a node may move in one tick before it snaps:
well beyond any vehicle, short of any teleport */
#define OBJECT_SNAP_DISTANCE 10.0f
/* ... a node may move in the object's root node's frame in one tick before
the pose is taken for a new one, not blended to: further than any limb or
part of a model moves in 33 ms (37 m/s), short of the game changing a pose
at once (an actor waking from dormancy, a model swapped), which blended
sweeps the vertices through poses it never had. (In the root's frame, so
that the whole object turning moves nothing: measured in the world, a fast
turn swung the head and weapon far enough to snap, and characters moved
like robots.) A node that moves about as far, and the same way, as it did
the tick before (its move changed by no more than this, or than half that
move) is moving steadily, not changing poses, and is blended however fast:
a30's lifepod sheds its airbrakes as it falls, their nodes flying from its
root faster each tick (0.4 to 3.2 world units), and the whole pod, with the
camera that follows it, stepped once a tick (pose_jumps; the rule is
OpenCE's, c3a8fab95 and 4016e0c61) */
#define NODE_SNAP_DISTANCE 0.4f
/* a first-person node's two rotations within about two degrees of half a
turn apart (the quaternions' dot product): which way it turned cannot be
told, and blending either way spins it through poses it never had, as the
rocket launcher's barrels set back by half a turn after a shot */
#define FIRST_PERSON_HALF_TURN_COSINE 0.02f
/* a correction's difference left drawn after each tick (of 1) */
#define CORRECTION_DECAY 0.6f
/* ... and small enough to be none */
#define CORRECTION_NEGLIGIBLE 0.001f
/* ... or so large that it is no glide but a jump (corrections come one on
another: their sum is drawn): past the largest a client's own unit or
vehicle is corrected by (3 and 4 world units), short of a snap */
#define CORRECTION_MAXIMUM 8.0f
/* a camera cut: a jump or turn no player or scripted camera makes in 33 ms */
#define CAMERA_CUT_DISTANCE 3.0f
#define CAMERA_CUT_COSINE 0.5f

/* ---------- structures */

struct interpolation_quaternion
{
	real i, j, k, w;
};

/* a node's rotation: whether its basis is one a quaternion can hold, and
that quaternion */
struct interpolation_rotation
{
	struct interpolation_quaternion quaternion;
	boolean is_rotation;
};

struct interpolated_object
{
	long object_index; /* NONE when unused */
	long tick; /* the tick of the latest snapshot */
	short node_count;
	short node_capacity;
	boolean has_previous;
	byte latest; /* which snapshot is the latest */
	long blended_frame;
	/* (several threads draw, Halo 360 FPS: the frame whose blend a thread has taken on; blended_frame follows when it is done) */
	long blending_frame;
	/* where it is drawn from where it is: a correction fading, and those
	since the last tick, drawn whole until the next begins to fade them */
	real_vector3d correction;
	real_vector3d correction_pending;
	/* [0] and [1]: the two snapshots, [2]: the blend drawn this frame; behind them each node's move in the root's frame
	from the previous snapshot to the latest (node_moves) */
	real_matrix4x3 *nodes;
	/* the tick those moves are of, and whether its pose is a new one, not blended to (pose_jumps): both by the tick's
	first frame that draws the object */
	long moves_tick;
	boolean pose_jumps;
	/* ... the two snapshots' rotations, found when first blended */
	struct interpolation_rotation *rotations;
	boolean rotations_valid[2];
	/* when each snapshot was last written (interpolation_stamp; 0 never): what the drawing's side's
	copy of it is compared by (render_interpolation_hand_over) */
	long stamps[2];
};

struct interpolated_camera
{
	long tick;
	boolean valid;
	boolean has_previous;
	struct observer_result previous;
	struct observer_result latest;
	struct observer_result blended;
	/* its player's unit (or what it rides) corrected: as an object's */
	real_vector3d correction;
	real_vector3d correction_pending;
};

struct interpolated_first_person
{
	long tick;
	/* the weapon and animation graph the latest pose was of */
	long weapon_index;
	long animation_graph_index;
	short node_count;
	boolean has_previous;
	/* the game cut to an animation since the latest pose was taken
	(render_interpolation_first_person_cut) */
	boolean cut;
	real_matrix4x3 previous[MAXIMUM_INTERPOLATED_NODES];
	real_matrix4x3 latest[MAXIMUM_INTERPOLATED_NODES];
};

/* ---------- globals */

/* (Halo 360 FPS, coarse split piece 5) Everything here is kept twice: [0] the game's thread's, as it
always was, and [1] the drawing's side's (halo_draw_side; only with HALO_XENON_SPLIT_DRAW=2 or the test
setting HALO_DRAW_SIDE_TEST=1, else every caller is side 0). The game's thread writes its side at each
tick (the snapshots, which it overwrites: the older of the two is the one a frame is still blending from),
reads blended poses itself in game_frame, and so fills in a frame's blends and rotations as the drawing
does. The drawing's side gets the snapshots at the hand-over (render_interpolation_hand_over, on the
game's thread while no drawing job runs) and keeps what only frames make: the blends, the rotations, the
cameras' snapshots (taken at the first frame after a tick) and the first-person poses. Each side on its
own cache lines. */
struct interpolation_side
{
	struct interpolated_object *objects;
	struct interpolated_camera cameras[MAXIMUM_LOCAL_PLAYERS];
	struct interpolated_first_person first_person[MAXIMUM_LOCAL_PLAYERS];
	long tick;
	long frame;
	boolean rendering;
	real fraction;
	/* counts the game's thread's writes to its objects' records; the drawing's: the count its copy is of */
	long generation;
	/* a marked cut (camera_cut_marked, below): the tick it was made in, the tick whose frames are drawn
	whole, and the tick of the side's last frame begun */
	long cut_tick, cut_frames_tick, last_frame_tick;
} __attribute__((aligned(128)));

#define INTERPOLATION_SIDE_START { .fraction = 1.0f, .cut_tick = -1, .cut_frames_tick = -1, .last_frame_tick = -1 }
static struct interpolation_side interpolation_sides[2] = { INTERPOLATION_SIDE_START, INTERPOLATION_SIDE_START };
/* (each function below names its side once, as `side`) */
#define INTERPOLATION_SIDE struct interpolation_side *side = &interpolation_sides[halo_draw_side()]
#define interpolated_objects (side->objects)
#define interpolation_tick (side->tick)
#define interpolation_frame (side->frame)
#define interpolation_rendering (side->rendering)
#define interpolation_fraction (side->fraction)
static long interpolation_stamp;

/* A cut the script marks (render_interpolation_camera_cut, from a camera_set
with no transition during a tick): whether one waits for its tick's end, the
tick it was made in (as interpolation_tick after it), the tick whose frames
are drawn whole, and the tick of the last frame begun. Every frame from the first one after
the cut's tick to the next tick shows that tick's own picture, camera and
objects (the fraction taken as 1, objects at their own nodes): blended from
the tick before, the frames between the steps showed a camera between the two
shots and the film's people sliding into their new places (a10's film, 2026-12-08). observer_cut stays the test for cuts
nothing marks (an animated camera, the player's). The mark is the game's
thread's; the ticks are kept a side (struct interpolation_side), the cut's
handed over with the rest. */
static boolean camera_cut_marked;

/* What the game's thread does to the cameras and the first-person poses, which are the drawing's side's
while that is on: kept in order and done to that side at the hand-over. More than fit (ticks with no
frame drawn): they start again, as after a new map. */
enum
{
	_interpolation_event_tick,
	_interpolation_event_reset,
	_interpolation_event_correct,
	_interpolation_event_first_person_cut,
	MAXIMUM_INTERPOLATION_EVENTS = 64
};

struct interpolation_event
{
	short type;
	short local_player_index;
	real_vector3d offset;
};

static struct
{
	short count;
	boolean overflowed;
	struct interpolation_event events[MAXIMUM_INTERPOLATION_EVENTS];
} interpolation_events;

static void interpolation_event_add(short type, short local_player_index, real_vector3d const *offset)
{
	if (!halo_draw_side_on())
		return;
	if (interpolation_events.count >= MAXIMUM_INTERPOLATION_EVENTS)
	{
		interpolation_events.overflowed = TRUE;
		return;
	}
	interpolation_events.events[interpolation_events.count].type = type;
	interpolation_events.events[interpolation_events.count].local_player_index = local_player_index;
	interpolation_events.events[interpolation_events.count].offset = offset ? *offset : *global_zero_vector3d;
	interpolation_events.count++;
}

/* ---------- the drawing's side (halo_linux_source_fixups.h) */

extern void object_function_inputs_hand_over(void);

#ifdef HALO_XENON
extern int xenon_on_draw_thread(void);
extern int xenon_split_draw_on(void);

/* (set by xenon_split_draw.c when the drawing's jobs have a side of their own. Asked here, not there: that file is
compiled without AltiVec, so its functions are never put in line in the game's) */
int halo_draw_side_apart;

int halo_draw_side(void)
{
	return halo_draw_side_apart && xenon_on_draw_thread();
}

int halo_draw_side_on(void)
{
	return xenon_split_draw_on() >= 2;
}

int halo_draw_side_random(void)
{
	return halo_draw_side_apart && xenon_on_draw_thread();
}

int halo_draw_side_random_on(void)
{
	return xenon_split_draw_on() >= 2;
}

/* (the console's jobs are the drawing thread's: xenon_split_draw_run) */
void halo_draw_side_job(int begin)
{
	(void)begin;
}
#else
int halo_draw_job_depth;
/* (a PC draws on the game's thread: there is one side) */
int halo_draw_side(void) { return 0; }
int halo_draw_side_on(void) { return 0; }
int halo_draw_side_random(void) { return 0; }
int halo_draw_side_random_on(void) { return 0; }
void halo_draw_side_job(int begin) { halo_draw_job_depth += begin ? 1 : -1; }
#endif

/* ---------- blending */

static real lerp(real a, real b, real t)
{
	return a + (b - a) * t;
}

static void point_lerp(real_point3d const *a, real_point3d const *b, real t, real_point3d *result)
{
	result->x = lerp(a->x, b->x, t);
	result->y = lerp(a->y, b->y, t);
	result->z = lerp(a->z, b->z, t);
}

static real vector_length(real_vector3d const *v)
{
	return (real)sqrt(v->i * v->i + v->j * v->j + v->k * v->k);
}

static void vector_nlerp(real_vector3d const *a, real_vector3d const *b, real t, real_vector3d *result)
{
	real length;

	result->i = lerp(a->i, b->i, t);
	result->j = lerp(a->j, b->j, t);
	result->k = lerp(a->k, b->k, t);
	length = vector_length(result);
	if (length > 1e-6f)
	{
		result->i /= length;
		result->j /= length;
		result->k /= length;
	}
	else
	{
		*result = *b;
	}
}

/* a length is within a hundredth of 1, by its square: "fabs(length - 1) <= 1e-2" of the root as a float says the same for every
float there is (tried one by one), and takes a square root for it */
#define LENGTH_SQUARED_ABOUT_ONE_LEAST 0x1.f5cfaap-1f
#define LENGTH_SQUARED_ABOUT_ONE_MOST 0x1.052546p+0f

/* an orthonormal right-handed basis, which a quaternion can represent */
static boolean basis_is_rotation(real_matrix4x3 const *matrix)
{
	const real forward = matrix->forward.i * matrix->forward.i + matrix->forward.j * matrix->forward.j + matrix->forward.k * matrix->forward.k;
	const real left = matrix->left.i * matrix->left.i + matrix->left.j * matrix->left.j + matrix->left.k * matrix->left.k;
	const real up = matrix->up.i * matrix->up.i + matrix->up.j * matrix->up.j + matrix->up.k * matrix->up.k;
	real_vector3d cross;
	real determinant;

	/* (all six asked, then one decision: a branch waits 30 cycles for its comparison on the console) */
	if (!((forward >= LENGTH_SQUARED_ABOUT_ONE_LEAST) & (forward <= LENGTH_SQUARED_ABOUT_ONE_MOST) &
		(left >= LENGTH_SQUARED_ABOUT_ONE_LEAST) & (left <= LENGTH_SQUARED_ABOUT_ONE_MOST) &
		(up >= LENGTH_SQUARED_ABOUT_ONE_LEAST) & (up <= LENGTH_SQUARED_ABOUT_ONE_MOST)))
	{
		return FALSE;
	}
	cross.i = matrix->forward.j * matrix->left.k - matrix->forward.k * matrix->left.j;
	cross.j = matrix->forward.k * matrix->left.i - matrix->forward.i * matrix->left.k;
	cross.k = matrix->forward.i * matrix->left.j - matrix->forward.j * matrix->left.i;
	determinant = cross.i * matrix->up.i + cross.j * matrix->up.j + cross.k * matrix->up.k;
	return determinant > 0.5f;
}

/* a / divisor for several a: the same floats as the divisions, for the price of one of them (one over it as a double, each product
rounded once) */
#define ONE_OVER(divisor) (1.0 / (double)(divisor))
#define DIVIDED(a, one_over) ((real)((double)(a) * (one_over)))

/* the basis vectors are the matrix's columns (x forward, y left, z up) */
static void quaternion_from_basis(real_matrix4x3 const *matrix, struct interpolation_quaternion *q)
{
	real m00 = matrix->forward.i, m10 = matrix->forward.j, m20 = matrix->forward.k;
	real m01 = matrix->left.i, m11 = matrix->left.j, m21 = matrix->left.k;
	real m02 = matrix->up.i, m12 = matrix->up.j, m22 = matrix->up.k;
	real trace = m00 + m11 + m22;
	real s;
	double one_over_s;

	if (trace > 0.0f)
	{
		s = 0.5f / (real)sqrt(trace + 1.0f);
		q->w = 0.25f / s;
		q->i = (m21 - m12) * s;
		q->j = (m02 - m20) * s;
		q->k = (m10 - m01) * s;
	}
	else if (m00 > m11 && m00 > m22)
	{
		s = 2.0f * (real)sqrt(1.0f + m00 - m11 - m22);
		one_over_s = ONE_OVER(s);
		q->w = DIVIDED(m21 - m12, one_over_s);
		q->i = 0.25f * s;
		q->j = DIVIDED(m01 + m10, one_over_s);
		q->k = DIVIDED(m02 + m20, one_over_s);
	}
	else if (m11 > m22)
	{
		s = 2.0f * (real)sqrt(1.0f + m11 - m00 - m22);
		one_over_s = ONE_OVER(s);
		q->w = DIVIDED(m02 - m20, one_over_s);
		q->i = DIVIDED(m01 + m10, one_over_s);
		q->j = 0.25f * s;
		q->k = DIVIDED(m12 + m21, one_over_s);
	}
	else
	{
		s = 2.0f * (real)sqrt(1.0f + m22 - m00 - m11);
		one_over_s = ONE_OVER(s);
		q->w = DIVIDED(m10 - m01, one_over_s);
		q->i = DIVIDED(m02 + m20, one_over_s);
		q->j = DIVIDED(m12 + m21, one_over_s);
		q->k = 0.25f * s;
	}
}

static void basis_from_quaternion(struct interpolation_quaternion const *q, real_matrix4x3 *matrix)
{
	real ii = q->i * q->i, jj = q->j * q->j, kk = q->k * q->k;
	real ij = q->i * q->j, ik = q->i * q->k, jk = q->j * q->k;
	real wi = q->w * q->i, wj = q->w * q->j, wk = q->w * q->k;

	matrix->forward.i = 1.0f - 2.0f * (jj + kk);
	matrix->forward.j = 2.0f * (ij + wk);
	matrix->forward.k = 2.0f * (ik - wj);
	matrix->left.i = 2.0f * (ij - wk);
	matrix->left.j = 1.0f - 2.0f * (ii + kk);
	matrix->left.k = 2.0f * (jk + wi);
	matrix->up.i = 2.0f * (ik + wj);
	matrix->up.j = 2.0f * (jk - wi);
	matrix->up.k = 1.0f - 2.0f * (ii + jj);
}

static void rotation_from_matrix(real_matrix4x3 const *matrix, struct interpolation_rotation *rotation)
{
	rotation->is_rotation = basis_is_rotation(matrix);
	if (rotation->is_rotation)
		quaternion_from_basis(matrix, &rotation->quaternion);
}

/* a matrix a fraction t of the way from a to b, their rotations found */
static void matrix_blend_rotations(
	real_matrix4x3 const *a,
	real_matrix4x3 const *b,
	struct interpolation_rotation const *rotation_a,
	struct interpolation_rotation const *rotation_b,
	real t,
	real_matrix4x3 *result)
{
	result->scale = lerp(a->scale, b->scale, t);
	point_lerp(&a->position, &b->position, t, &result->position);
	if (rotation_a->is_rotation && rotation_b->is_rotation)
	{
		struct interpolation_quaternion qa = rotation_a->quaternion, qb = rotation_b->quaternion, q;
		real length;

		/* q and -q are the same rotation: take the shorter way round */
		if (qa.i * qb.i + qa.j * qb.j + qa.k * qb.k + qa.w * qb.w < 0.0f)
		{
			qb.i = -qb.i;
			qb.j = -qb.j;
			qb.k = -qb.k;
			qb.w = -qb.w;
		}
		q.i = lerp(qa.i, qb.i, t);
		q.j = lerp(qa.j, qb.j, t);
		q.k = lerp(qa.k, qb.k, t);
		q.w = lerp(qa.w, qb.w, t);
		length = (real)sqrt(q.i * q.i + q.j * q.j + q.k * q.k + q.w * q.w);
		if (length > 1e-6f)
		{
			const double one_over_length = ONE_OVER(length);

			q.i = DIVIDED(q.i, one_over_length);
			q.j = DIVIDED(q.j, one_over_length);
			q.k = DIVIDED(q.k, one_over_length);
			q.w = DIVIDED(q.w, one_over_length);
			basis_from_quaternion(&q, result);
			return;
		}
	}
	/* a basis a quaternion cannot hold (scaled or mirrored): blend it as is */
	result->forward.i = lerp(a->forward.i, b->forward.i, t);
	result->forward.j = lerp(a->forward.j, b->forward.j, t);
	result->forward.k = lerp(a->forward.k, b->forward.k, t);
	result->left.i = lerp(a->left.i, b->left.i, t);
	result->left.j = lerp(a->left.j, b->left.j, t);
	result->left.k = lerp(a->left.k, b->left.k, t);
	result->up.i = lerp(a->up.i, b->up.i, t);
	result->up.j = lerp(a->up.j, b->up.j, t);
	result->up.k = lerp(a->up.k, b->up.k, t);
}

/* the vector's parts' sum, large enough to be a correction (so written that
one not a number is none) */
static boolean correction_significant(real_vector3d const *correction)
{
	return fabs(correction->i) + fabs(correction->j) + fabs(correction->k) >= CORRECTION_NEGLIGIBLE;
}

/* a correction a tick on: what was drawn fades, what came since is drawn
whole from now on, fading from the next */
static void correction_advance(real_vector3d *correction, real_vector3d *pending)
{
	correction->i = correction->i * CORRECTION_DECAY + pending->i;
	correction->j = correction->j * CORRECTION_DECAY + pending->j;
	correction->k = correction->k * CORRECTION_DECAY + pending->k;
	*pending = *global_zero_vector3d;
	if (!correction_significant(correction))
		*correction = *global_zero_vector3d;
}

/* a correction as drawn this frame: fading through the tick as it does tick
to tick, and those since the tick whole */
static void correction_drawn(real_vector3d const *correction, real_vector3d const *pending, real_vector3d *drawn)
{
	INTERPOLATION_SIDE;
	real fade = lerp(1.0f, CORRECTION_DECAY, interpolation_fraction);

	drawn->i = correction->i * fade + pending->i;
	drawn->j = correction->j * fade + pending->j;
	drawn->k = correction->k * fade + pending->k;
}

/* a correction added (offset): all of it dropped when the sum is too large
to glide (or not a number) */
static void correction_add(real_vector3d *correction, real_vector3d *pending, real_vector3d const *offset)
{
	real i, j, k;

	pending->i += offset->i;
	pending->j += offset->j;
	pending->k += offset->k;
	i = correction->i + pending->i;
	j = correction->j + pending->j;
	k = correction->k + pending->k;
	if (!(i * i + j * j + k * k <= CORRECTION_MAXIMUM * CORRECTION_MAXIMUM))
	{
		*correction = *global_zero_vector3d;
		*pending = *global_zero_vector3d;
	}
}

static real distance_squared(real_point3d const *a, real_point3d const *b)
{
	real x = a->x - b->x, y = a->y - b->y, z = a->z - b->z;

	return x * x + y * y + z * z;
}

/* a record's nodes: the two snapshots, the blend, and the nodes' moves */
static size_t nodes_size(short node_count)
{
	return node_count * (3 * sizeof(real_matrix4x3) + sizeof(real_vector3d));
}

static real_vector3d *node_moves(struct interpolated_object const *record)
{
	return (real_vector3d *)(record->nodes + 3 * record->node_capacity);
}

/* whether a pose (count nodes, root first) is a new one, not one blended to
from the pose before: a node moved further in the root's frame than a tick
allows (NODE_SNAP_DISTANCE), and, when its move the tick before is known
(moves_valid), its move changed by more than that too, or than half its
move the tick before, if more; a node moving steadily, however fast, is no
jump (so written that a position not a number is one). Each node's move
(moves, from node 1 on) becomes this tick's. */
static boolean pose_jumps(
	real_matrix4x3 const *previous,
	real_matrix4x3 const *latest,
	short count,
	real_vector3d *moves,
	boolean moves_valid)
{
	boolean jumps = FALSE;
	short node_index;

	for (node_index = 1; node_index < count; node_index++)
	{
		real_point3d previous_local, latest_local;
		real_vector3d move;

		matrix4x3_inverse_transform_point(&previous[0], &previous[node_index].position, &previous_local);
		matrix4x3_inverse_transform_point(&latest[0], &latest[node_index].position, &latest_local);
		move.i = latest_local.x - previous_local.x;
		move.j = latest_local.y - previous_local.y;
		move.k = latest_local.z - previous_local.z;
		if (!(move.i * move.i + move.j * move.j + move.k * move.k <= NODE_SNAP_DISTANCE * NODE_SNAP_DISTANCE))
		{
			if (!moves_valid)
			{
				jumps = TRUE;
			}
			else
			{
				real_vector3d change;
				real before_squared = moves[node_index].i * moves[node_index].i +
					moves[node_index].j * moves[node_index].j + moves[node_index].k * moves[node_index].k;
				/* (the larger of NODE_SNAP_DISTANCE and half the move before, squared) */
				real allowed_squared = MAX(NODE_SNAP_DISTANCE * NODE_SNAP_DISTANCE, 0.25f * before_squared);

				change.i = move.i - moves[node_index].i;
				change.j = move.j - moves[node_index].j;
				change.k = move.k - moves[node_index].k;
				if (!(change.i * change.i + change.j * change.j + change.k * change.k <= allowed_squared))
				{
					jumps = TRUE;
				}
			}
		}
		moves[node_index] = move;
	}

	return jumps;
}

/* ---------- ticks */

/* the poses of the objects at first .. first + count - 1 of the table, kept: each object's record is its own, so any thread
may do any of them (Halo 360 FPS, frame_loops.h: 1.8 ms after every step in c40's fight, a third of a millisecond shared) */
static void interpolation_objects_tick(void *data, long first, long count)
{
	struct interpolation_side *side = data;   /* (the caller's: this may be another thread) */
	struct object_iterator iterator;
	struct object_datum *object;

	object_iterator_new(&iterator, _object_mask_all, 0);
	iterator.absolute_index = (short)first;
	while ((object = (struct object_datum *)object_iterator_next(&iterator)) != NULL)
	{
		long absolute_index = DATUM_INDEX_TO_ABSOLUTE_INDEX(iterator.index);
		struct interpolated_object *record;
		short node_count = (short)(object->object.node_matrices.size / (short)sizeof(real_matrix4x3));
		boolean continuing;

		if (absolute_index >= first + count)
			break;
		record = &interpolated_objects[absolute_index];
		if (node_count <= 0 || node_count > MAXIMUM_INTERPOLATED_NODES)
		{
			record->object_index = NONE;
			continue;
		}
		if (record->node_capacity < node_count)
		{
			real_matrix4x3 *nodes = realloc(record->nodes, nodes_size(node_count));
			struct interpolation_rotation *rotations;

			if (!nodes)
			{
				record->object_index = NONE;
				continue;
			}
			record->nodes = nodes;
			rotations = realloc(record->rotations, 2 * node_count * sizeof(struct interpolation_rotation));
			if (!rotations)
			{
				record->object_index = NONE;
				continue;
			}
			record->rotations = rotations;
			record->node_capacity = node_count;
			record->object_index = NONE; /* the old snapshots moved */
		}
		continuing = record->object_index == iterator.index &&
			record->node_count == node_count &&
			record->tick == interpolation_tick - 1;
		if (continuing)
		{
			record->latest ^= 1;
			correction_advance(&record->correction, &record->correction_pending);
		}
		else
		{
			record->correction = *global_zero_vector3d;
			record->correction_pending = *global_zero_vector3d;
		}
		memcpy(
			record->nodes + record->latest * record->node_capacity,
			object_get_node_matrices(iterator.index),
			node_count * sizeof(real_matrix4x3));
		record->rotations_valid[record->latest] = FALSE;
		record->stamps[record->latest] = interpolation_stamp + 1 + absolute_index;
		record->object_index = iterator.index;
		record->node_count = node_count;
		record->tick = interpolation_tick;
		record->has_previous = continuing;
		record->blended_frame = record->blending_frame = NONE;
	}
}

void render_interpolation_tick(void)
{
	INTERPOLATION_SIDE;

	interpolation_tick++;

	if (camera_cut_marked)
	{
		side->cut_tick = interpolation_tick;
		camera_cut_marked = FALSE;
	}
	if (!halo_interpolation_enabled())
		return;
	side->generation++;
	interpolation_event_add(_interpolation_event_tick, NONE, NULL);
	/* the cameras' corrections a tick on, as the objects' (below) */
	{
		short local_player_index;

		for (local_player_index = 0; local_player_index < MAXIMUM_LOCAL_PLAYERS; local_player_index++)
		{
			struct interpolated_camera *camera = &side->cameras[local_player_index];

			if (camera->valid)
				correction_advance(&camera->correction, &camera->correction_pending);
		}
	}
	if (!interpolated_objects)
	{
		long index;

		interpolated_objects = calloc(MAXIMUM_INTERPOLATED_OBJECTS, sizeof(*interpolated_objects));
		if (!interpolated_objects)
			return;
		for (index = 0; index < MAXIMUM_INTERPOLATED_OBJECTS; index++)
			interpolated_objects[index].object_index = NONE;
	}

	/* (up to the last object there is: the pieces are cut by places, and with all the places there can be two of the
	threads had all the objects, 0.7 and 0.9 ms, and the others empty ones; Two Betrayals, 2026-12-22) */
	{
		const long places = MIN(object_header_data->count, MAXIMUM_INTERPOLATED_OBJECTS);

		if (!frame_loop_run(_frame_loop_poses, "poses kept", interpolation_objects_tick, side, places))
			interpolation_objects_tick(side, 0, places);
	}
	/* (a snapshot's number is any that no other has had) */
	interpolation_stamp += MAXIMUM_INTERPOLATED_OBJECTS;
}

/* a new map (game.c): its objects take the indices of the last one's, and
nothing of theirs is drawn from */
static void interpolation_side_reset_views(struct interpolation_side *side)
{
	long index;

	memset(side->cameras, 0, sizeof(side->cameras));
	side->cut_tick = side->cut_frames_tick = side->last_frame_tick = -1;
	for (index = 0; index < MAXIMUM_LOCAL_PLAYERS; index++)
	{
		side->first_person[index].node_count = 0;
		side->first_person[index].has_previous = FALSE;
		side->first_person[index].cut = FALSE;
	}
}

/* ... and the room for their nodes is given back. Until 2026-12-24 each place kept the most it had ever held: on one start 5 MB after
seven levels, and a little more after each */
static void interpolation_side_give_back(struct interpolation_side *side)
{
	long index;

	for (index = 0; side->objects && index < MAXIMUM_INTERPOLATED_OBJECTS; index++)
	{
		struct interpolated_object *record = &side->objects[index];

		free(record->nodes);
		free(record->rotations);
		memset(record, 0, sizeof(*record));
		record->object_index = NONE;
	}
}

void render_interpolation_reset(void)
{
	INTERPOLATION_SIDE;

	interpolation_side_give_back(side);
	camera_cut_marked = FALSE;
	side->generation++;
	interpolation_side_reset_views(side);
	interpolation_event_add(_interpolation_event_reset, NONE, NULL);
}

/* ---------- the hand-over to the drawing's side */

/* a correction the game's thread made (render_interpolation_correct_object), on a camera */
static void interpolated_camera_correct(struct interpolated_camera *camera, real_vector3d const *offset);

/* On the game's thread, before a frame's drawing job is handed over, and only while no drawing job runs
(the main loop's place for it, main.c): the drawing's side brought up to the game's. Nothing with the
drawing's side off. The snapshots are copied only where the game's thread wrote one since the last copy
(one a tick for each object: the latest), so two frames of one tick copy once. The drawing's side's
memory is made and grown here, never by the drawing. */
void render_interpolation_hand_over(void)
{
	struct interpolation_side *step = &interpolation_sides[0];
	struct interpolation_side *draw = &interpolation_sides[1];
	short event_index;
	long index;

	if (!halo_draw_side_on() || halo_draw_side())
		return;
	/* (and the inputs each object's functions were last computed from, objects.c) */
	object_function_inputs_hand_over();
	draw->tick = step->tick;
	if (interpolation_events.overflowed)
	{
		interpolation_side_reset_views(draw);
	}
	else
	{
		for (event_index = 0; event_index < interpolation_events.count; event_index++)
		{
			struct interpolation_event const *event = &interpolation_events.events[event_index];
			short local_player_index;

			switch (event->type)
			{
			case _interpolation_event_tick:
				for (local_player_index = 0; local_player_index < MAXIMUM_LOCAL_PLAYERS; local_player_index++)
				{
					struct interpolated_camera *camera = &draw->cameras[local_player_index];

					if (camera->valid)
						correction_advance(&camera->correction, &camera->correction_pending);
				}
				break;
			case _interpolation_event_reset:
				interpolation_side_reset_views(draw);
				interpolation_side_give_back(draw);
				break;
			case _interpolation_event_correct:
				if (draw->cameras[event->local_player_index].valid)
					interpolated_camera_correct(&draw->cameras[event->local_player_index], &event->offset);
				break;
			case _interpolation_event_first_person_cut:
				draw->first_person[event->local_player_index].cut = TRUE;
				break;
			}
		}
	}
	interpolation_events.count = 0;
	interpolation_events.overflowed = FALSE;
	draw->cut_tick = step->cut_tick;
	if (draw->generation == step->generation || !step->objects)
		return;
	draw->generation = step->generation;
	if (!draw->objects)
	{
		draw->objects = calloc(MAXIMUM_INTERPOLATED_OBJECTS, sizeof(*draw->objects));
		if (!draw->objects)
			return;
		for (index = 0; index < MAXIMUM_INTERPOLATED_OBJECTS; index++)
			draw->objects[index].object_index = NONE;
	}
	for (index = 0; index < MAXIMUM_INTERPOLATED_OBJECTS; index++)
	{
		struct interpolated_object const *from = &step->objects[index];
		struct interpolated_object *to = &draw->objects[index];
		short snapshot;

		if (from->object_index == NONE)
		{
			to->object_index = NONE;
			continue;
		}
		if (to->node_capacity < from->node_count)
		{
			free(to->nodes);
			free(to->rotations);
			to->nodes = malloc(nodes_size(from->node_count));
			to->rotations = malloc(2 * from->node_count * sizeof(struct interpolation_rotation));
			to->stamps[0] = to->stamps[1] = 0;
			if (!to->nodes || !to->rotations)
			{
				free(to->nodes);
				free(to->rotations);
				to->nodes = NULL;
				to->rotations = NULL;
				to->node_capacity = 0;
				to->object_index = NONE;
				continue;
			}
			to->node_capacity = from->node_count;
		}
		for (snapshot = 0; snapshot < 2; snapshot++)
		{
			if (to->stamps[snapshot] != from->stamps[snapshot])
			{
				memcpy(
					to->nodes + snapshot * to->node_capacity,
					from->nodes + snapshot * from->node_capacity,
					from->node_count * sizeof(real_matrix4x3));
				to->stamps[snapshot] = from->stamps[snapshot];
				to->rotations_valid[snapshot] = FALSE;
			}
		}
		to->object_index = from->object_index;
		to->tick = from->tick;
		to->node_count = from->node_count;
		to->has_previous = from->has_previous;
		to->latest = from->latest;
		to->correction = from->correction;
		to->correction_pending = from->correction_pending;
		to->blended_frame = to->blending_frame = NONE;
	}
}

/* ---------- frames */

/* a camera_set with no transition (camera_scripting.c), during a tick: its
frames are the tick's own picture (camera_cut_marked, above) */
void render_interpolation_camera_cut(void)
{
	camera_cut_marked = TRUE;
}

void render_interpolation_frame_begin(void)
{
	INTERPOLATION_SIDE;

	interpolation_rendering = halo_interpolation_enabled();
	interpolation_frame++;
	/* the first frame since a marked cut's tick (several ticks may have run
	since the last frame): it and the rest until the next tick are drawn whole */
	if (side->cut_tick > side->last_frame_tick)
		side->cut_frames_tick = interpolation_tick;
	side->last_frame_tick = interpolation_tick;
	interpolation_fraction = side->cut_frames_tick == interpolation_tick ? 1.0f : game_time_get_tick_fraction();
}

void render_interpolation_frame_end(void)
{
	INTERPOLATION_SIDE;

	interpolation_rendering = FALSE;
}

real render_interpolation_fraction(void)
{
	INTERPOLATION_SIDE;

	return interpolation_rendering ? interpolation_fraction : 1.0f;
}

/* whether this frame's blend of the object is made. FALSE: this thread makes it (the first to ask: a pass and a slice of
another may ask for the same object at once, draw_parts.h); whoever asks meanwhile waits for it here, some
microseconds: the one that makes it waits for nothing */
static boolean interpolated_object_blended(struct interpolated_object *record)
{
	long frame, taken;
	unsigned long near_since = 0;
	INTERPOLATION_SIDE;

	frame = interpolation_frame;
	if (__atomic_load_n(&record->blended_frame, __ATOMIC_ACQUIRE) == frame)
		return TRUE;
	taken = __atomic_load_n(&record->blending_frame, __ATOMIC_RELAXED);
	if (taken != frame && __atomic_compare_exchange_n(&record->blending_frame, &taken, frame, 0, __ATOMIC_ACQUIRE, __ATOMIC_RELAXED))
		return FALSE;
	while (__atomic_load_n(&record->blended_frame, __ATOMIC_ACQUIRE) != frame)
		wait_near(&near_since);
	return TRUE;
}

real_matrix4x3 *render_interpolation_object_node_matrices(long object_index)
{
	struct interpolated_object *record;
	long absolute_index;
	INTERPOLATION_SIDE;

	/* (the camera early's block goes before the director's and the observer's updates, which come between two frames and get
	the tick's own poses. It may still run while game_frame's frame begins: without this line it could blend a pose with the
	frame's number and the fraction of the one before, and everyone else would draw that; the byte check's long run,
	2026-12-23) */
	if (camera_early_here())
		return NULL;
	if (!interpolation_rendering || !interpolated_objects || object_index == NONE)
		return NULL;
	/* (a marked cut's frames: the object as the tick left it) */
	if (side->cut_frames_tick == interpolation_tick)
		return NULL;
	absolute_index = DATUM_INDEX_TO_ABSOLUTE_INDEX(object_index);
	if (absolute_index >= MAXIMUM_INTERPOLATED_OBJECTS)
		return NULL;
	record = &interpolated_objects[absolute_index];
#ifndef HALO_XENON
	if (halo_draw_side_verify() && interpolation_sides[0].objects)
	{
		/* (the test settings 3 and 4: is the drawing's side's record the game's thread's?) */
		struct interpolated_object const *step = &interpolation_sides[0].objects[absolute_index];
		int wrong = interpolation_sides[0].tick != interpolation_tick || step->object_index != record->object_index;

		if (!wrong && step->object_index != NONE)
		{
			short snapshot;

			wrong = step->tick != record->tick || step->node_count != record->node_count ||
				step->has_previous != record->has_previous || step->latest != record->latest ||
				memcmp(&step->correction, &record->correction, sizeof(step->correction)) != 0 ||
				memcmp(&step->correction_pending, &record->correction_pending, sizeof(step->correction_pending)) != 0;
			for (snapshot = 0; !wrong && snapshot < 2; snapshot++)
			{
				/* (the older snapshot only where a frame blends from it) */
				if ((snapshot == step->latest || step->has_previous) &&
					memcmp(step->nodes + snapshot * step->node_capacity, record->nodes + snapshot * record->node_capacity,
						step->node_count * sizeof(real_matrix4x3)) != 0)
				{
					wrong = 2;
				}
			}
		}
		halo_draw_side_checked(0, wrong, absolute_index);
	}
#endif
	if (record->object_index != object_index || record->tick != interpolation_tick || !record->has_previous)
		return NULL;
	if (!interpolated_object_blended(record))
	{
		real_matrix4x3 const *previous = record->nodes + (record->latest ^ 1) * record->node_capacity;
		real_matrix4x3 const *latest = record->nodes + record->latest * record->node_capacity;
		real_matrix4x3 *blended = record->nodes + 2 * record->node_capacity;
		short node_index;
		boolean snap;

		/* (each tick's pose is judged once, by its first frame here: the moves of the tick before are those its own frames
		found, if the object was drawn then. OpenCE judges every object at every tick) */
		if (record->moves_tick != interpolation_tick)
		{
			record->pose_jumps = pose_jumps(previous, latest, record->node_count, node_moves(record),
				record->moves_tick == interpolation_tick - 1);
			record->moves_tick = interpolation_tick;
		}
		/* (so written that a position not a number snaps) */
		snap = record->pose_jumps ||
			!(distance_squared(&previous[0].position, &latest[0].position) <= OBJECT_SNAP_DISTANCE * OBJECT_SNAP_DISTANCE);
		if (!snap)
		{
			struct interpolation_rotation *previous_rotations =
				record->rotations + (record->latest ^ 1) * record->node_capacity;
			struct interpolation_rotation *latest_rotations =
				record->rotations + record->latest * record->node_capacity;
			short snapshot;

			/* (each snapshot's rotations found once, not every frame: its
			nodes' positions may move with a correction, their rotations
			never) */
			for (snapshot = 0; snapshot < 2; snapshot++)
			{
				if (!record->rotations_valid[snapshot])
				{
					real_matrix4x3 const *nodes = record->nodes + snapshot * record->node_capacity;
					struct interpolation_rotation *rotations = record->rotations + snapshot * record->node_capacity;

					for (node_index = 0; node_index < record->node_count; node_index++)
						rotation_from_matrix(&nodes[node_index], &rotations[node_index]);
					record->rotations_valid[snapshot] = TRUE;
				}
			}
			for (node_index = 0; node_index < record->node_count; node_index++)
			{
				matrix_blend_rotations(&previous[node_index], &latest[node_index], &previous_rotations[node_index],
					&latest_rotations[node_index], interpolation_fraction, &blended[node_index]);
			}
		}
		if (snap)
			memcpy(blended, latest, record->node_count * sizeof(real_matrix4x3));
		if (correction_significant(&record->correction) || correction_significant(&record->correction_pending))
		{
			real_vector3d drawn;

			correction_drawn(&record->correction, &record->correction_pending, &drawn);
			for (node_index = 0; node_index < record->node_count; node_index++)
			{
				blended[node_index].position.x += drawn.i;
				blended[node_index].position.y += drawn.j;
				blended[node_index].position.z += drawn.k;
			}
		}
		__atomic_store_n(&record->blended_frame, interpolation_frame, __ATOMIC_RELEASE);
	}
	return record->nodes + 2 * record->node_capacity;
}

/* a point placed on the object from the tick, moved with the object's root
to where this frame draws it: unchanged outside a frame between ticks, or
for an object not blended */
void render_interpolation_object_point(long object_index, real_point3d *point)
{
	struct object_datum *object;
	real_matrix4x3 const *drawn;
	real_matrix4x3 const *simulated;
	INTERPOLATION_SIDE;

	if (!interpolation_rendering || object_index == NONE)
		return;
	drawn = render_interpolation_object_node_matrices(object_index);
	object = object_try_and_get(object_index);
	if (!drawn || !object || object->object.node_matrices.size < (short)sizeof(real_matrix4x3))
		return;
	simulated = object_header_block_get(object_index, &object->object.node_matrices);
	point->x += drawn[0].position.x - simulated[0].position.x;
	point->y += drawn[0].position.y - simulated[0].position.y;
	point->z += drawn[0].position.z - simulated[0].position.z;
}

/* ---------- corrections */

static void interpolated_camera_correct(struct interpolated_camera *camera, real_vector3d const *offset)
{
	camera->previous.position.x -= offset->i;
	camera->previous.position.y -= offset->j;
	camera->previous.position.z -= offset->k;
	camera->latest.position.x -= offset->i;
	camera->latest.position.y -= offset->j;
	camera->latest.position.z -= offset->k;
	correction_add(&camera->correction, &camera->correction_pending, offset);
}

/* the object (and what it carries) moved by the netcode from where it was,
offset from where it is now: drawn from there, gliding */
void render_interpolation_correct_object(long object_index, real_vector3d const *offset)
{
	struct object_datum *object;
	long child_index;
	long absolute_index;
	INTERPOLATION_SIDE;

	/* (so written that an offset not a number is none) */
	if (!interpolated_objects || object_index == NONE ||
		!(offset->i * offset->i + offset->j * offset->j + offset->k * offset->k <= OBJECT_SNAP_DISTANCE * OBJECT_SNAP_DISTANCE))
	{
		return;
	}
	absolute_index = DATUM_INDEX_TO_ABSOLUTE_INDEX(object_index);
	if (absolute_index < MAXIMUM_INTERPOLATED_OBJECTS &&
		interpolated_objects[absolute_index].object_index == object_index)
	{
		struct interpolated_object *record = &interpolated_objects[absolute_index];
		short snapshot;
		short node_index;

		/* the snapshots where it would have been, the difference drawn */
		for (snapshot = 0; snapshot < 2; snapshot++)
		{
			real_matrix4x3 *nodes = record->nodes + snapshot * record->node_capacity;

			for (node_index = 0; node_index < record->node_count; node_index++)
			{
				nodes[node_index].position.x -= offset->i;
				nodes[node_index].position.y -= offset->j;
				nodes[node_index].position.z -= offset->k;
			}
		}
		correction_add(&record->correction, &record->correction_pending, offset);
		record->blended_frame = record->blending_frame = NONE;
		record->stamps[0] = ++interpolation_stamp;
		record->stamps[1] = ++interpolation_stamp;
		side->generation++;
	}
	/* a local player's unit (by itself, or with what it rides): its
	first-person view, which the observer poses from it, glides with it */
	{
		short local_player_index;

		for (local_player_index = 0; local_player_index < MAXIMUM_LOCAL_PLAYERS; local_player_index++)
		{
			struct interpolated_camera *camera = &side->cameras[local_player_index];

			if (player_control_get_unit_index(local_player_index) != object_index)
				continue;
			/* (the drawing's side's camera: at the hand-over) */
			interpolation_event_add(_interpolation_event_correct, local_player_index, offset);
			if (camera->valid)
				interpolated_camera_correct(camera, offset);
		}
	}
	object = object_get(object_index);
	for (child_index = object->object.first_child_object_index; child_index != NONE;
		child_index = object_get(child_index)->object.next_object_index)
	{
		render_interpolation_correct_object(child_index, offset);
	}
}

/* ---------- camera */

static struct observer_result direct_cameras[MAXIMUM_LOCAL_PLAYERS];

static struct observer_result const *render_interpolation_blended_camera(
	short local_player_index,
	struct observer_result const *observer);

/* A first-person view is posed from the player's facing, which the input
turns every frame (player_control.c), but the observer keeps it as of the
last tick and the blend above draws it a tick later still. On foot, the view
points where the player aims now (display.direct_camera). In a vehicle's
seat or a cinematic the view is the seat's or the script's: left as it is.
Desktop only: display.direct_camera is not an Android setting, and its
default would otherwise apply there. */
static struct observer_result const *render_interpolation_direct_camera(
	short local_player_index,
	struct observer_result const *observer)
{
#ifdef HALO_ANDROID
	(void)local_player_index;
	return observer;
#else
	static int enabled;
	static unsigned long read_at = (unsigned long)-1;
	struct observer_result *direct;
	long unit_index;

	if (read_at != config_changes())
	{
		read_at = config_changes();
		enabled = config_boolean("display.direct_camera");
	}
	if (!enabled || !observer ||
		director_get_perspective(local_player_index) != _director_perspective_first_person ||
		director_inhibited_facing(local_player_index) ||
		cinematic_in_progress())
	{
		return observer;
	}
	unit_index = player_control_get_unit_index(local_player_index);
	if (unit_index == NONE || object_get(unit_index)->object.parent_object_index != NONE)
		return observer;

	direct = &direct_cameras[local_player_index];
	*direct = *observer;
	player_control_get_facing_direction(local_player_index, &direct->forward);
	/* (a dead player's unit keeps its last turn: its ticks no longer reset it) */
	if (!TEST_FLAG(object_get(unit_index)->object.damage_flags, _object_dead_bit))
	{
		/* (the facing holds this tick's whole turn by the vehicle the player
		stands on, which is drawn only part of the way into the tick;
		vehicle_riding.c) */
		real kept_dyaw = vehicle_riding_kept_dyaw(local_player_index);

		/* (no turn kept: the rotation by zero is skipped, for the frame's camera only) */
		if (kept_dyaw != 0.f)
			vehicle_riding_turn_vector(&direct->forward, -(1.0f - render_interpolation_fraction())*kept_dyaw);
	}
	observer_up_from_forward(&direct->forward, &direct->up);
	return direct;
#endif
}

struct observer_result const *render_interpolation_camera(
	short local_player_index,
	struct observer_result const *observer)
{
	if (local_player_index < 0 || local_player_index >= MAXIMUM_LOCAL_PLAYERS)
		return observer;
	return render_interpolation_direct_camera(local_player_index,
		render_interpolation_blended_camera(local_player_index, observer));
}

static void observer_blend(
	struct observer_result const *a,
	struct observer_result const *b,
	real t,
	struct observer_result *result);
static boolean observer_cut(
	struct observer_result const *a,
	struct observer_result const *b);

/* Halo 360 FPS draw-blocks (camera_early.c, HALO_XENON_DRAW_BLOCKS bit 0x10): the drawn camera made early. Taken on the
game's thread at the end of the frame's last tick, after its render_interpolation_tick: the player's camera snapshots, the
tick the frame will be drawn at and its fraction (as render_interpolation_frame_begin will make it).
Then, on the camera early's block, render_interpolation_camera's work on the copy for the copy's observer result.
The real path above is not changed: the drawing compares what it drew with this (camera_early.c), so a difference
costs only the walk done again. A first-person view only (the director's copy is), not scripted. */
static struct
{
	short local_player_index;
	boolean taken;
	boolean rendering;
	boolean direct_enabled;
	long tick;
	real fraction;
	struct interpolated_camera camera;
	struct observer_result blended, direct;
} camera_early;

boolean render_interpolation_camera_early_take(short local_player_index)
{
	INTERPOLATION_SIDE;
	long tick = interpolation_tick, cut_frames_tick;

	camera_early.taken = FALSE;
	if (local_player_index < 0 || local_player_index >= MAXIMUM_LOCAL_PLAYERS || halo_draw_side())
		return FALSE;
	camera_early.local_player_index = local_player_index;
	camera_early.camera = side->cameras[local_player_index];
	camera_early.rendering = halo_interpolation_enabled();
	/* (render_interpolation_frame_begin) */
	cut_frames_tick = side->cut_tick > side->last_frame_tick ? tick : side->cut_frames_tick;
	camera_early.tick = tick;
	camera_early.fraction = cut_frames_tick == tick ? 1.0f : game_time_get_tick_fraction();
#ifdef HALO_ANDROID
	camera_early.direct_enabled = FALSE;
#else
	camera_early.direct_enabled = config_boolean("display.direct_camera");
#endif
	camera_early.taken = TRUE;
	return TRUE;
}

/* (the block's thread) the drawn camera from the copy's observer result; the director's copy gives the inhibited
facing; NULL if not taken */
struct observer_result const *render_interpolation_camera_early(
	short local_player_index,
	struct observer_result const *observer,
	boolean inhibited_facing)
{
	struct interpolated_camera *camera = &camera_early.camera;
	struct observer_result const *blended = observer;
	real t = camera_early.fraction;
	long unit_index;

	if (!camera_early.taken || local_player_index != camera_early.local_player_index)
		return NULL;
	camera_early.taken = FALSE;
	if (camera_early.rendering)
	{
		/* (render_interpolation_blended_camera, the first frame after the tick: a new snapshot) */
		if (!camera->valid || camera->tick != camera_early.tick)
		{
			if (!camera->valid)
			{
				camera->correction = *global_zero_vector3d;
				camera->correction_pending = *global_zero_vector3d;
			}
			camera->has_previous = camera->valid;
			camera->previous = camera->latest;
			camera->latest = *observer;
			if (camera->has_previous && camera_early.tick - camera->tick > 1 &&
				!observer_cut(&camera->previous, &camera->latest))
			{
				real ticks = (real)(camera_early.tick - camera->tick);
				struct observer_result previous = camera->previous;

				observer_blend(&previous, &camera->latest, (ticks - 1.0f) / ticks, &camera->previous);
			}
			camera->tick = camera_early.tick;
			camera->valid = TRUE;
		}
		if (camera->has_previous && !observer_cut(&camera->previous, &camera->latest))
		{
			observer_blend(&camera->previous, &camera->latest, t, &camera_early.blended);
			if (correction_significant(&camera->correction) || correction_significant(&camera->correction_pending))
			{
				real fade = lerp(1.0f, CORRECTION_DECAY, t);

				camera_early.blended.position.x += camera->correction.i * fade + camera->correction_pending.i;
				camera_early.blended.position.y += camera->correction.j * fade + camera->correction_pending.j;
				camera_early.blended.position.z += camera->correction.k * fade + camera->correction_pending.k;
			}
			blended = &camera_early.blended;
		}
	}
	/* (render_interpolation_direct_camera: first person on foot, the player's facing now; the fraction is the frame's
	only when interpolating, else 1) */
	if (!camera_early.direct_enabled || inhibited_facing || cinematic_in_progress())
		return blended;
	unit_index = player_control_get_unit_index(local_player_index);
	if (unit_index == NONE || object_get(unit_index)->object.parent_object_index != NONE)
		return blended;
	camera_early.direct = *blended;
	player_control_get_facing_direction(local_player_index, &camera_early.direct.forward);
	if (!TEST_FLAG(object_get(unit_index)->object.damage_flags, _object_dead_bit))
	{
		real kept_dyaw = vehicle_riding_kept_dyaw(local_player_index);

		if (kept_dyaw != 0.f)
			vehicle_riding_turn_vector(&camera_early.direct.forward,
				-(1.0f - (camera_early.rendering ? t : 1.0f))*kept_dyaw);
	}
	observer_up_from_forward(&camera_early.direct.forward, &camera_early.direct.up);
	return &camera_early.direct;
}

/* between two of the observer's results: the position, the axes (up kept
square to forward) and the field of view */
static void observer_blend(
	struct observer_result const *a,
	struct observer_result const *b,
	real t,
	struct observer_result *result)
{
	real along, length;

	*result = *b;
	point_lerp(&a->position, &b->position, t, &result->position);
	vector_nlerp(&a->forward, &b->forward, t, &result->forward);
	vector_nlerp(&a->up, &b->up, t, &result->up);
	along = result->up.i * result->forward.i + result->up.j * result->forward.j + result->up.k * result->forward.k;
	result->up.i -= result->forward.i * along;
	result->up.j -= result->forward.j * along;
	result->up.k -= result->forward.k * along;
	length = vector_length(&result->up);
	if (length > 1e-6f)
	{
		result->up.i /= length;
		result->up.j /= length;
		result->up.k /= length;
	}
	else
	{
		result->up = b->up;
	}
	result->field_of_view = lerp(a->field_of_view, b->field_of_view, t);
}

/* a cut between two of the observer's results (so written that a position
or direction not a number cuts) */
static boolean observer_cut(
	struct observer_result const *a,
	struct observer_result const *b)
{
	return !(distance_squared(&a->position, &b->position) <= CAMERA_CUT_DISTANCE * CAMERA_CUT_DISTANCE) ||
		!(a->forward.i * b->forward.i + a->forward.j * b->forward.j + a->forward.k * b->forward.k >= CAMERA_CUT_COSINE);
}

static struct observer_result const *render_interpolation_blended_camera(
	short local_player_index,
	struct observer_result const *observer)
{
	struct interpolated_camera *camera;
	INTERPOLATION_SIDE;
	real t = interpolation_fraction;

	if (!interpolation_rendering || !observer)
	{
		return observer;
	}
	camera = &side->cameras[local_player_index];
	/* A scripted camera that moves with an object (a cinematic's camera
	point relative to a lifepod or dropship, or a unit's eyes in one) is
	placed by the object as it stands after the last tick. Blended from its
	own snapshots (taken at the first frame after each tick, a different
	part of a tick each tick), it did not follow the object as drawn, which
	is blended from the object's snapshots, or steps from tick to tick when
	its pose snaps: it ran up to 2 m ahead of or behind the object, out
	through the lifepod's hull in a30. It is drawn where the observer has
	it, moved with the object from where the object is to where it is
	drawn. (An animated camera has no such object; a scripted first-person
	camera looks along its unit's aim, which turns once a tick, and is
	blended from its snapshots as the player's camera is.) */
	if (director_get_perspective(local_player_index) == _director_perspective_scripted)
	{
		long relative_object_index = scripted_camera_object_relative_to();
		real_matrix4x3 const *drawn;

		if (relative_object_index != NONE &&
			!scripted_camera_object_is_first_person_camera(relative_object_index) &&
			object_try_and_get_and_verify_type(relative_object_index, _object_mask_all) &&
			(drawn = render_interpolation_object_node_matrices(relative_object_index)) != NULL)
		{
			/* (as of the last tick: object_get_node_matrices gives the drawn
			pose while a frame is drawn) */
			real_matrix4x3 const *nodes = (real_matrix4x3 const *)object_header_block_get(
				relative_object_index, &object_get(relative_object_index)->object.node_matrices);

			camera->blended = *observer;
			camera->blended.position.x += drawn[0].position.x - nodes[0].position.x;
			camera->blended.position.y += drawn[0].position.y - nodes[0].position.y;
			camera->blended.position.z += drawn[0].position.z - nodes[0].position.z;
			/* (the snapshots start again after) */
			camera->valid = FALSE;
			return &camera->blended;
		}
	}
	/* the observer as it stood after each tick (the first frame drawn
	after the tick) */
	if (!camera->valid || camera->tick != interpolation_tick)
	{
		/* (its correction taken on each tick, render_interpolation_tick) */
		if (!camera->valid)
		{
			camera->correction = *global_zero_vector3d;
			camera->correction_pending = *global_zero_vector3d;
		}
		camera->has_previous = camera->valid;
		camera->previous = camera->latest;
		camera->latest = *observer;
		/* Several ticks since the last snapshot (a long frame): the objects
		are drawn between the last two ticks, so the camera's previous is
		where it was a tick ago, as nearly as a steady move from the last
		snapshot tells. (Blended across all the ticks since, the camera
		moved further each frame than the world it is in, out through a
		Pelican's hull for a frame.) A cut stays a cut. */
		if (camera->has_previous && interpolation_tick - camera->tick > 1 &&
			!observer_cut(&camera->previous, &camera->latest))
		{
			real ticks = (real)(interpolation_tick - camera->tick);
			struct observer_result previous = camera->previous;

			observer_blend(&previous, &camera->latest, (ticks - 1.0f) / ticks, &camera->previous);
		}
		camera->tick = interpolation_tick;
		camera->valid = TRUE;
	}
	if (!camera->has_previous || observer_cut(&camera->previous, &camera->latest))
	{
		return observer;
	}

	observer_blend(&camera->previous, &camera->latest, t, &camera->blended);
	if (correction_significant(&camera->correction) || correction_significant(&camera->correction_pending))
	{
		real_vector3d drawn;

		correction_drawn(&camera->correction, &camera->correction_pending, &drawn);
		camera->blended.position.x += drawn.i;
		camera->blended.position.y += drawn.j;
		camera->blended.position.z += drawn.k;
	}
	return &camera->blended;
}

/* ---------- first-person weapon */

/* the game started a local player's first-person animation without blending
into it, in the tick being simulated (first_person_weapon_set_state: a melee,
the weapon readied or overheated): the pose cuts to the animation's first
frame, as on the Xbox. Blended, the shotgun's melee swept the gun and the arm
across the view, from where they were held to where the swing begins. */
void render_interpolation_first_person_cut(short local_player_index)
{
	if (local_player_index < 0 || local_player_index >= MAXIMUM_LOCAL_PLAYERS)
		return;
	/* (the poses are the drawing's side's while that is on: interpolation_event_add) */
	if (halo_draw_side_on())
		interpolation_event_add(_interpolation_event_first_person_cut, local_player_index, NULL);
	else
		interpolation_sides[0].first_person[local_player_index].cut = TRUE;
}

/* The first-person weapon and hands are posed in world space from the drawn
camera each frame, from animation state that changes once a tick: blend the
pose relative to the camera. */
void render_interpolation_first_person(
	short local_player_index,
	long weapon_index,
	long animation_graph_index,
	real_matrix4x3 *node_matrices,
	short node_count,
	struct render_camera const *camera)
{
	struct interpolated_first_person *first_person;
	real_matrix4x3 camera_matrix;
	real_matrix4x3 inverse_camera;
	struct interpolation_rotation previous_rotations[MAXIMUM_INTERPOLATED_NODES];
	struct interpolation_rotation latest_rotations[MAXIMUM_INTERPOLATED_NODES];
	short node_index;
	INTERPOLATION_SIDE;

	if (!interpolation_rendering ||
		local_player_index < 0 || local_player_index >= MAXIMUM_LOCAL_PLAYERS ||
		node_count <= 0 || node_count > MAXIMUM_INTERPOLATED_NODES)
	{
		return;
	}
	first_person = &side->first_person[local_player_index];
	matrix4x3_from_point_and_vectors(&camera_matrix, &camera->position, &camera->forward, &camera->up);
	matrix4x3_inverse(&camera_matrix, &inverse_camera);
	if (first_person->tick != interpolation_tick ||
		first_person->weapon_index != weapon_index ||
		first_person->animation_graph_index != animation_graph_index ||
		first_person->cut)
	{
		/* the pose drawn last, if that was at the end of the tick just
		before: not one left from before the view was last away from first
		person (zoomed, in a vehicle, dead, in a cinematic), seconds old, not
		another weapon's or skeleton's (of as many nodes), and not one the
		game cut from */
		first_person->has_previous = first_person->tick == interpolation_tick - 1 &&
			first_person->node_count == node_count &&
			first_person->weapon_index == weapon_index &&
			first_person->animation_graph_index == animation_graph_index &&
			!first_person->cut;
		first_person->cut = FALSE;
		memcpy(first_person->previous, first_person->latest, sizeof(first_person->previous));
		first_person->tick = interpolation_tick;
		first_person->weapon_index = weapon_index;
		first_person->animation_graph_index = animation_graph_index;
	}
	for (node_index = 0; node_index < node_count; node_index++)
		matrix4x3_multiply(&inverse_camera, &node_matrices[node_index], &first_person->latest[node_index]);
	first_person->node_count = node_count;
	if (!first_person->has_previous)
		return;
	/* a node's move is not limited: one weapon's own animations, a melee
	or a reload, move as far in a tick as they were made to. Only a position
	not a number (so written) snaps the pose. */
	for (node_index = 0; node_index < node_count; node_index++)
	{
		real_matrix4x3 const *previous = &first_person->previous[node_index];
		real_matrix4x3 const *latest = &first_person->latest[node_index];

		if (!(distance_squared(&previous->position, &latest->position) <= REAL_MAX))
			return;
		rotation_from_matrix(previous, &previous_rotations[node_index]);
		rotation_from_matrix(latest, &latest_rotations[node_index]);
	}
	for (node_index = 0; node_index < node_count; node_index++)
	{
		struct interpolation_rotation const *previous_rotation = &previous_rotations[node_index];
		struct interpolation_rotation const *latest_rotation = &latest_rotations[node_index];
		real_matrix4x3 blended;

		if (previous_rotation->is_rotation && latest_rotation->is_rotation &&
			fabs(previous_rotation->quaternion.i * latest_rotation->quaternion.i +
				previous_rotation->quaternion.j * latest_rotation->quaternion.j +
				previous_rotation->quaternion.k * latest_rotation->quaternion.k +
				previous_rotation->quaternion.w * latest_rotation->quaternion.w) < FIRST_PERSON_HALF_TURN_COSINE)
		{
			/* half a turn: this node snaps, the others still blend */
			blended = first_person->latest[node_index];
		}
		else
		{
			matrix_blend_rotations(
				&first_person->previous[node_index],
				&first_person->latest[node_index],
				previous_rotation,
				latest_rotation,
				interpolation_fraction,
				&blended);
		}
		matrix4x3_multiply(&camera_matrix, &blended, &node_matrices[node_index]);
	}
}

/* ---------- time */

/* game time for animated shaders, continuous between ticks: the time of
the frame drawn (a tick behind the simulation, like the objects) */
real render_interpolation_game_time_sec(long ticks)
{
	INTERPOLATION_SIDE;

	real time;

	if (!interpolation_rendering)
		return (real)ticks * (1.0f / TICKS_PER_SECOND);
	time = ((real)ticks - 1.0f + interpolation_fraction) * (1.0f / TICKS_PER_SECOND);
	return time > 0.0f ? time : 0.0f;
}
