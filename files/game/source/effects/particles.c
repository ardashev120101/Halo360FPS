/*
PARTICLES.C

symbols in this file:
0008FAF0 0030:
	_particles_initialize (0000)
0008FB20 0010:
	_particles_initialize_for_new_map (0000)
0008FB30 0010:
	_particles_dispose_from_old_map (0000)
0008FB40 0020:
	_particles_dispose (0000)
0008FB60 0020:
	_particle_delete (0000)
0008FB80 0070:
	_particles_stop_on_first_person_weapon (0000)
0008FBF0 0010:
	_particles_disconnect_from_structure_bsp (0000)
0008FC00 00d0:
	_particles_reconnect_to_structure_bsp (0000)
0008FCD0 0010:
	_new_particle_is_visible (0000)
0008FCE0 0040:
	_particle_get_radius (0000)
0008FD20 0060:
	_valid_real_point3d (0000)
0008FD80 0060:
	_valid_real_argb_color (0000)
0008FDE0 0150:
	_particle_effect_new (0000)
0008FF30 0050:
	_particle_die (0000)
0008FF80 0180:
	_particle_next_sequence (0000)
00090100 00d0:
	_particle_next_frame (0000)
000901D0 00d0:
	_particle_update_frame_time (0000)
000902A0 03a0:
	_particle_update_physics (0000)
00090640 05a0:
	_particle_new (0000)
00090BE0 0120:
	_particles_update (0000)
0025A8F0 0008:
	??_C@_07GFBFDLBM@gravity?$AA@ (0000)
0025A8F8 0008:
	_particle_collision_effect_scale_bounds (0000)
0025A900 0011:
	??_C@_0BB@HHDONMHD@particles_update?$AA@ (0000)
0025A914 0023:
	??_C@_0CD@JPDMOBBK@couldn?8t?5allocate?5particle?5globa@ (0000)
0025A938 0023:
	??_C@_0CD@IKBENHKF@c?3?2halo?2SOURCE?2effects?2particles@ (0000)
0025A95C 0009:
	??_C@_08HIJBMAOA@?$CGdiffuse?$AA@ (0000)
0025A968 0007:
	??_C@_06IOIMBPOK@?$CGlight?$AA@ (0000)
0025A970 0031:
	??_C@_0DB@EEHLCDHM@?$CFs?3?5assert_valid_real_argb_color@ (0000)
0025A9A4 000d:
	??_C@_0N@MNPLGION@?$CGdata?9?$DOcolor?$AA@ (0000)
0025A9B4 002a:
	??_C@_0CK@EAOMHCPC@?$CFs?3?5assert_valid_real_point3d?$CI?$CFf@ (0000)
0025A9E0 0010:
	??_C@_0BA@IFGIHPJG@?$CGdata?9?$DOposition?$AA@ (0000)
0025A9F0 002b:
	??_C@_0CL@HMPNAHGK@?$CFs?3?5assert_valid_real_vector2d?$CI?$CF@ (0000)
0025AA1C 0010:
	??_C@_0BA@OHENJGHL@?$CGdata?9?$DOvelocity?$AA@ (0000)
002DD7A0 0600:
	_particles_update_section (0000)
*/

/* ---------- headers */

#include <stdlib.h> /* port */
#include "effects/particles.h"

#include "bitmaps/bitmap_group.h"
#include "bitmaps/bitmaps.h"
#include "cseries/errors.h"
#include "cseries/profile.h"
#include "effects/effect_definitions.h"
#include "effects/effects.h"
#include "effects/material_effects.h"
#include "game/game.h" /* port: game_players_are_double_speed (particle_drawn) */
#include "game/players.h"
#include "interface/first_person_weapons.h"
#include "memory/data.h"
#include "objects/object_lights.h"
#include "objects/objects.h"
#include "physics/point_physics.h"
#include "physics/collision_usage.h"
#include "render/render.h"
#include "saved games/game_state.h"
#include "scenario/scenario.h"
#include "sound/game_sound.h"
#include "sound/sound_definitions.h"
#include "drawing/draw_hand_over.h" /* port: game/source (Halo 360 FPS: the drawing's side's copies) */
#include "speed/fast_copy.h" /* Halo 360 FPS: game/source (a large clear) */
#include "drawing/draw_reads.h" /* port: game/source/drawing/draw_reads.c (Halo 360 FPS: the drawing only draws) */
#include "drawing/draw_mt_particles.h" /* port: game/source/drawing/draw_mt_particles.c (the old draw-mt particles' deferred delete) */
#include "drawing/draw_blocks.h" /* Halo 360 FPS: game/source (the check mode) */
#include "scheduler/frame_loops.h" /* Halo 360 FPS: game/source (the particles' movement on several threads) */
#include "drawing/draw_parts.h" /* Halo 360 FPS: game/source (whether other threads draw now) */
#include "profile_sections.h" /* port: game/include/profile_sections.h */
void tick_shared_enter(void); void tick_shared_leave(void); /* port: game/source/scheduler/tick_jobs.c */
void platform_log(char const *format, ...);

/* ---------- constants */

enum
{
	MAXIMUM_PARTICLE_UNRENDERED_FRAME_COUNT = 15,
	NUMBER_OF_PARTICLE_EFFECT_MARKERS = 2
};

#define PARTICLE_SHARED_LIFESPAN 0.7f
/* port: a fixed timestep's tick and the frames' sum of one differ by
rounding */
#define PARTICLE_DRAW_TICK_TOLERANCE 0.001f

enum particle_effect_markers
{
	_particle_effect_velocity_marker = 0,
	_particle_effect_gravity_marker
};

enum material_effect_event
{
	_material_effect_impact = 8
};

enum particle_collision_scale_bounds
{
	_particle_collision_scale_upper_bound = 0,
	_particle_collision_scale_lower_bound
};

enum particle_definition_flags
{
	_particle_definition_can_animate_backwards_bit = 0,
	_particle_definition_animation_stops_at_rest_bit,
	_particle_definition_animation_starts_on_random_frame_bit,
	_particle_definition_animate_once_per_frame_bit,
	_particle_definition_dies_at_rest_bit,
	_particle_definition_dies_on_contact_with_structure_bit,
	_particle_definition_tint_from_diffuse_texture_bit,
	_particle_definition_dies_on_contact_with_water_bit,
	_particle_definition_dies_on_contact_with_air_bit,
	_particle_definition_self_illuminated_bit,
	_particle_definition_random_horizontal_mirroring_bit,
	_particle_definition_random_vertical_mirroring_bit,
	NUMBER_OF_PARTICLE_DEFINITION_FLAGS
};

enum particle_states
{
	_particle_state_next_sequence_initial = 0,
	_particle_state_next_sequence_looping,
	_particle_state_still_looping,
	_particle_state_next_sequence_final,
	NUMBER_OF_PARTICLE_STATES
};

/* ---------- macros */

#define match_assert_valid_real_argb_color(file, line, color)		\
match_vassert(																\
	file,																\
	line,																\
	valid_real_argb_color(color),									\
	csprintf(															\
		temporary,														\
		"%s: assert_valid_real_argb_color(%f, %f, %f, %f)",			\
		#color, (*color).alpha,											\
		(*color).rgb.red, (*color).rgb.green, (*color).rgb.blue		\
	)																	\
)

#define match_assert_valid_real_rgb_color(file, line, rgb)			\
match_vassert(																\
	file,																\
	line,																\
	valid_real_rgb_color(rgb),										\
	csprintf(															\
		temporary,														\
		"%s: assert_valid_real_rgb_color(%f, %f, %f)",					\
		#rgb, (*rgb).red, (*rgb).green, (*rgb).blue					\
	)																	\
)

/* ---------- structures */

/* ---------- prototypes */

static boolean new_particle_is_visible(
	struct particle_definition const *definition,
	struct location const *location,
	real_point3d const *position,
	real radius);
static void particle_effect_new(
	struct particle_datum *particle,
	unsigned long group_tag,
	long effect_index,
	real scale);
static void particle_die(
	long particle_index);
static void particle_remove(
	long particle_index);
static boolean particle_next_sequence(
	long particle_index);
static boolean particle_next_frame(
	long particle_index);
static boolean particle_update_frame_time(
	long particle_index,
	real dt);
/* port: (particle_drawn) */
static boolean particle_age_drawn(
	real age,
	real update_dt,
	real tick_dt);
static boolean particle_update_physics(
	long particle_index,
	real dt);

/* ---------- globals */

// {upper, lower} bounds of the collision speed that scales a particle collision effect
static real const particle_collision_effect_scale_bounds[2] = {1.5f, 0.5f};

static struct profile_section particles_update_section = {"particles_update", NONE, TRUE};
PROFILE_SECTION(particles_wait_section, "particles.wait")
PROFILE_SECTION(particles_left_section, "particles.left")
/* A frame was a tick on the Xbox. The native builds draw several frames per
tick (game/source/drawing/render_interpolation.c), so what counted frames counts
30 Hz ticks of game time instead: particles that animate once a frame step
once a tick, and a particle is deleted once it has gone unrendered for
MAXIMUM_PARTICLE_UNRENDERED_FRAME_COUNT ticks, the frame index drawn at each
of the last ones kept here. */
static real particles_leftover_ticks = 0.f;
static long particles_update_ticks = 0;
static long particles_tick_frame_indices[MAXIMUM_PARTICLE_UNRENDERED_FRAME_COUNT + 1];
static long particles_tick_frame_head = 0;
/* port: the Xbox drew a frame a tick, so a particle's first update before it was
drawn was a whole tick, and one that lives a tick or less (a plasma impact's
bolts, some flashes) died in it unseen. The frames between the ticks update
particles a fraction of a tick at a time, so particle_drawn holds a particle
back until a tick's update has passed, the dt of the last update kept here. */
static real particles_last_update_dt = 0.f;
/* port (Halo 360 FPS, piece 5): the same as the drawing's side reads it (game/source/drawing/draw_hand_over.h) */
static real particles_draw_last_update_dt = 0.f;

/* Halo 360 FPS (2026-12-21): the particles' update on several threads. Each thread tries its share of the particles
(particles_update_try): it runs the same code as ever on a particle, and wherever that code is about to do something
beyond the particle itself (an effect, its death or removal), it does not do it, notes that the particle
is to be left (particle_leave) and puts the particle back as it was. Then the game's thread goes over all of them in
their order as it always did, and updates those left and those made meanwhile: so effects and removals
come in the same order, and every particle ends as with one thread. */
static __thread struct
{
	boolean trying;
	boolean left;
} particle_try;
/* by slot: the particle that was updated by a try in this update, NONE otherwise */
static long particle_tried_indices[HALO_PORT_MAXIMUM_PARTICLES];

/* Halo 360 FPS (2026-12-22): the update in two halves, so that a picture's drawing can begin while its particles still move
(Two Betrayals: 2.5 ms a picture in which the graphics chip stood still). particles_update, the last thing game_frame does,
hands the tries out, and the game's thread goes on to the cameras and to what the drawing needs first. particles_update_finish
waits for them and does what they left, before anybody looks at a particle: the window's particles (render.c), a new one, a
save, or the end of the scheduler's frame. With no threads to be had the second half follows at once. */
static struct
{
	boolean begun;
	boolean tried;                       /* by threads: particle_tried_indices says which are done */
	real dt;
	long frame_index;                    /* the frames drawn when the update began: the drawing counts on meanwhile */
} particles_updating;

/* What a particle sets off (its end, a surface it hits): an effect, a sound. Such an effect can make decals, lights and
objects, and throws away old decals to make room. While other threads record parts of the drawing (draw_parts.h) they read
all of those, so what is set off in the update's second half is then noted here and made when no part is out any more
(particles_effects_make, at the end of the scheduler's frame): seen from the next picture on. (halo_dd59, Two Betrayals: a decal
was thrown away while another thread drew it, a crash after 50 seconds) */
#define PARTICLE_SET_OFFS 512            /* (a fight's heaviest pictures have some sixty) */
struct particle_set_off
{
	boolean material;                    /* a surface's effect and sound (material_effect_new), else the particle's own */
	short material_type;
	unsigned long group_tag;
	long definition_index;
	real scale;
	real_point3d position;
	real_vector3d direction;             /* the particle's; or the surface's normal */
	real_vector3d velocity;              /* a tick */
	struct location location;
};
static struct
{
	long count;
	struct particle_set_off noted[PARTICLE_SET_OFFS];
} particles_set_off;

/* (before anything beyond the particle itself) TRUE in a try: not to be done, the particle is left */
static boolean particle_leave(
	void)
{
	if (!particle_try.trying)
		return FALSE;
	particle_try.left = TRUE;

	return TRUE;
}

static char const *particle_effect_marker_names[NUMBER_OF_PARTICLE_EFFECT_MARKERS] =
{
	"velocity",
	"gravity"
};

/* ---------- public code */

void particles_initialize(
	void)
{
	/* the native builds' larger particle pool (halo_port_capacity.h);
	render_particles sizes its unchecked list of visible particles by the same
	value */
	particle_data = game_state_data_new("particle", HALO_PORT_MAXIMUM_PARTICLES, 0x70);
	if (!particle_data)
		error(_error_immediate, "couldn't allocate particle globals");

	return;
}

void particles_initialize_for_new_map(
	void)
{
	data_make_valid(particle_data);

	return;
}

void particles_dispose_from_old_map(
	void)
{
	data_make_invalid(particle_data);

	return;
}

void particles_dispose(
	void)
{
	if (particle_data)
		particle_data = NULL;

	return;
}

void particle_delete(
	long particle_index)
{
	datum_delete(particle_data, particle_index);

	return;
}

/* port (Halo 360 FPS draw-reads, HALO_XENON_DRAW_READS bits 0x200 and 0x400): what the
drawing found about a particle, noted in the drawing's own marks, a byte a particle a scheduler slot (halo_side: the
drawing block's slot, item S; a byte, so that two threads noting neighbouring particles share no stored word), and
taken by the tick's particles_update for each particle before it decides on it: 1 drawn (in the frame the slot's
frame_index names; the drawing wrote last_rendered_frame_index), 2 its object was gone (the drawing deleted it). A
"draw_lists_" name marks a designed hand-off for the shared-data audit's check. 8 KB a slot. */
enum
{
	_particle_mark_drawn = 1,
	_particle_mark_object_gone = 2
};

static struct
{
	long frame_index;
	boolean used;
	byte marks[HALO_PORT_MAXIMUM_PARTICLES];
} __attribute__((aligned(128))) draw_lists_particles[HALO_SIDES];

static void particle_mark(
	long particle_index,
	byte mark,
	long frame_index)
{
	int side = halo_side();
	short absolute_index = DATUM_INDEX_TO_ABSOLUTE_INDEX(particle_index);

	if (side < 0 || side >= HALO_SIDES || absolute_index < 0 || absolute_index >= HALO_PORT_MAXIMUM_PARTICLES)
		return;
	draw_lists_particles[side].marks[absolute_index] |= mark;
	draw_lists_particles[side].frame_index = frame_index;
	draw_lists_particles[side].used = TRUE;
	return;
}

/* (the drawing) the particle was drawn in the frame frame_index: with bit 0x200 noted, else written as before */
void particle_note_drawn(
	long particle_index,
	long frame_index)
{
	if (draw_reads_on(_draw_reads_particles_drawn_bit))
		particle_mark(particle_index, _particle_mark_drawn, frame_index);
	else
		particle_get(particle_index)->last_rendered_frame_index = frame_index;
	return;
}

/* (the drawing) the particle's object is gone: with bit 0x400 noted and left for the tick, else deleted at once (or
by the old draw-mt particles' join). TRUE if it was deleted here. */
boolean particle_object_gone(
	long particle_index)
{
	if (draw_reads_on(_draw_reads_particles_delete_bit))
	{
		particle_mark(particle_index, _particle_mark_object_gone, render.frame_index);
		return FALSE;
	}
	if (!draw_mt_particles_defer_delete(particle_index))
		particle_delete(particle_index);
	return TRUE;
}

/* (the tick, particles_update, for each particle before its unrendered test) the drawing's marks of its slot in
every scheduler slot, in slot order: drawn sets last_rendered_frame_index to the frame it was drawn in; object gone
asks for its removal if its object is still gone (the slot may hold a newer particle since the draw): TRUE. */
static boolean particle_take_marks(
	long particle_index,
	struct particle_datum *particle)
{
	short absolute_index = DATUM_INDEX_TO_ABSOLUTE_INDEX(particle_index);
	byte marks = 0;
	int side;

	for (side = 0; side < HALO_SIDES; side++)
	{
		byte mark;

		if (!draw_lists_particles[side].used)
			continue;
		mark = draw_lists_particles[side].marks[absolute_index];
		if (mark & _particle_mark_drawn &&
			draw_lists_particles[side].frame_index > particle->last_rendered_frame_index)
		{
			particle->last_rendered_frame_index = draw_lists_particles[side].frame_index;
		}
		marks |= mark;
	}
	if (marks & _particle_mark_object_gone &&
		particle->object_index != NONE &&
		!TEST_FLAG(particle->flags, _particle_datum_attached_to_local_player_bit) &&
		!object_try_and_get(particle->object_index))
	{
		return TRUE;
	}
	return FALSE;
}

/* (the tick, after particles_update's loop) the marks taken: cleared for the next frame's drawing */
static void particles_marks_clear(
	void)
{
	int side;

	for (side = 0; side < HALO_SIDES; side++)
	{
		if (draw_lists_particles[side].used)
		{
			fast_clear(draw_lists_particles[side].marks, sizeof(draw_lists_particles[side].marks));
			draw_lists_particles[side].used = FALSE;
		}
	}
	return;
}

void particles_stop_on_first_person_weapon(
	short local_player_index)
{
	long particle_index;

	for (particle_index = data_next_index(particle_data, NONE);
		particle_index != NONE;
		particle_index = data_next_index(particle_data, particle_index))
	{
		struct particle_datum *particle = particle_get(particle_index);

		if (particle->local_player_index == local_player_index &&
			TEST_FLAG(particle->flags, _particle_datum_attached_to_local_player_bit) &&
			particle->object_index != NONE)
		{
			datum_delete(particle_data, particle_index);
		}
	}

	return;
}

void particles_disconnect_from_structure_bsp(
	void)
{
	return;
}

void particles_reconnect_to_structure_bsp(
	void)
{
	long particle_index;

	for (particle_index = data_next_index(particle_data, NONE);
		particle_index != NONE;
		particle_index = data_next_index(particle_data, particle_index))
	{
		struct particle_datum *particle = particle_get(particle_index);
		real_point3d const *position;

		if (particle->object_index == NONE)
		{
			position = &particle->position;
		}
		else if (TEST_FLAG(particle->flags, _particle_datum_attached_to_local_player_bit))
		{
			position = &first_person_weapon_get_node_matrix(
				particle->local_player_index,
				particle->node_index)->position;
		}
		else if (object_try_and_get(particle->object_index))
		{
			position = &object_get_node_matrix(
				particle->object_index,
				particle->node_index)->position;
		}
		else
		{
			position = NULL;
		}

		if (!position)
		{
			particle_delete(particle_index);
		}
		else
		{
			scenario_location_from_point(&particle->location, position);
			if (particle->location.cluster_index == NONE)
			{
				particle_delete(particle_index);
			}
		}
	}

	return;
}

static boolean new_particle_is_visible(
	struct particle_definition const *definition,
	struct location const *location,
	real_point3d const *position,
	real radius)
{
	if (scenario_location_potentially_visible_local(location))
		return TRUE;

	return FALSE;
}

real particle_get_radius(
	long particle_index)
{
	struct particle_datum *particle = particle_get(particle_index);
	struct particle_definition *definition = particle_definition_get(particle->definition_index);

	return ((definition->radius_upper_bound - definition->radius_lower_bound) *
			(particle->age / particle->lifespan) + definition->radius_lower_bound) *
		particle->radius;
}

boolean valid_real_argb_color(
	real_argb_color const *color)
{
	return valid_real(color->alpha) &&
		color->alpha >= 0.0f &&
		color->alpha <= 1.0f &&
		valid_real_rgb_color(&color->rgb);
}

/* port (Halo 360 FPS): what a particle set off, made now (the game's thread, no part of the drawing out) */
static void particle_set_off_make(
	struct particle_set_off const *set_off)
{
	if (set_off->material)
	{
		material_effect_new(
			set_off->definition_index,
			_material_effect_impact,
			set_off->material_type,
			&set_off->position,
			&set_off->direction,
			&set_off->location,
			set_off->scale);
	}
	else if (set_off->group_tag == EFFECT_DEFINITION_TAG)
	{
		real_point3d marker_points[NUMBER_OF_PARTICLE_EFFECT_MARKERS];
		real_vector3d marker_forwards[NUMBER_OF_PARTICLE_EFFECT_MARKERS];
		real_vector3d velocity = set_off->velocity;

		marker_points[_particle_effect_gravity_marker] = set_off->position;
		marker_points[_particle_effect_velocity_marker] = set_off->position;
		marker_forwards[_particle_effect_velocity_marker] = set_off->direction;
		marker_forwards[_particle_effect_gravity_marker] = *global_down3d;

		normalize3d(&marker_forwards[_particle_effect_velocity_marker]);

		effect_new_unattached_from_markers(
			set_off->definition_index,
			NONE,
			&velocity,
			NUMBER_OF_PARTICLE_EFFECT_MARKERS,
			particle_effect_marker_names,
			marker_points,
			marker_forwards,
			set_off->scale,
			0.0f,
			NULL,
			NULL,
			FALSE);
	}
	else if (set_off->group_tag == SOUND_DEFINITION_TAG)
	{
		struct sound_location sound_location;

		sound_location.position = set_off->position;
		sound_location.forward = *global_forward3d;
		sound_location.translational_velocity = set_off->velocity;
		sound_location.game_location = set_off->location;

		unattached_impulse_sound_new(set_off->definition_index, &sound_location, set_off->scale);
	}
	else
	{
		match_vassert(
			"c:\\halo\\SOURCE\\effects\\particles.c",
			799,
			FALSE,
			NULL);
	}

	return;
}

/* made now, or noted while parts of the drawing are out */
static void particle_set_off(
	struct particle_set_off const *set_off)
{
	if (draw_parts_out())
	{
		if (particles_set_off.count < PARTICLE_SET_OFFS)
		{
			particles_set_off.noted[particles_set_off.count++] = *set_off;
			return;
		}
		/* (no more places: the parts are waited for, once, and all of it is made here) */
		draw_parts_finish();
		particles_effects_make();
	}
	particle_set_off_make(set_off);

	return;
}

void particles_effects_make(
	void)
{
	long index, count = particles_set_off.count;
	boolean log;

	if (!count)
		return;
	/* (first: what these make can set off more, which is made at once) */
	particles_set_off.count = 0;
	log = !collision_log_in_period();
	if (log)
		collision_log_continue_period(1);
	for (index = 0; index < count; index++)
		particle_set_off_make(&particles_set_off.noted[index]);
	if (log)
		collision_log_end_period();

	return;
}

static void particle_effect_new(
	struct particle_datum *particle,
	unsigned long group_tag,
	long effect_index,
	real scale)
{
	struct particle_set_off set_off;

	if (particle_leave())
		return;
	csmemset(&set_off, 0, sizeof(set_off));
	set_off.group_tag = group_tag;
	set_off.definition_index = effect_index;
	set_off.scale = scale;
	set_off.position = particle->position;
	set_off.direction = particle->direction;
	set_off.velocity.i = particle->translational_velocity.i * (1.0f / TICKS_PER_SECOND);
	set_off.velocity.j = particle->translational_velocity.j * (1.0f / TICKS_PER_SECOND);
	set_off.velocity.k = particle->translational_velocity.k * (1.0f / TICKS_PER_SECOND);
	set_off.location = particle->location;
	particle_set_off(&set_off);

	return;
}

/* Halo 360 FPS: removes it, without the effect of its death */
static void particle_remove(
	long particle_index)
{
	if (!particle_leave())
		datum_delete(particle_data, particle_index);

	return;
}

static void particle_die(
	long particle_index)
{
	struct particle_datum *particle = particle_get(particle_index);
	struct particle_definition *definition = particle_definition_get(particle->definition_index);

	if (particle_leave())
		return;
	if (definition->effect.index != NONE)
	{
		particle_effect_new(
			particle,
			definition->effect.group_tag,
			definition->effect.index,
			0.0f);
	}

	datum_delete(particle_data, particle_index);

	return;
}

/* Halo 360 FPS (2026-12-22): which of `count` sequences a particle goes on with, chosen by its own numbers. January drew one of
the shared random numbers, whose order is the particles' order, so a particle at the end of its sequence was the game's
thread's to update (particle_leave); most of those left were that. No two particles have the same identifier and age */
static short particle_choice(
	struct particle_datum const *particle,
	short count)
{
	union { real value; unsigned long bits; } age;
	unsigned long mixed;

	if (count <= 1)
		return 0;
	age.value = particle->age;
	mixed = (age.bits ^ (unsigned long)(word)particle->header.identifier * 40503UL) * 2654435761UL;

	return (short)((mixed >> 16 & 0x7FFF) % (unsigned long)count);
}

static boolean particle_next_sequence(
	long particle_index)
{
	struct particle_datum *particle = particle_get(particle_index);
	struct particle_definition *definition = particle_definition_get(particle->definition_index);
	struct bitmap_group *bitmap = bitmap_group_get(definition->bitmap.index);

	particle->sequence_index = NONE;

	if (particle->state == _particle_state_next_sequence_initial)
	{
		if (definition->initial_sequence_count > 0)
		{
			particle->sequence_index = (short)(definition->first_sequence_index +
				particle_choice(particle, definition->initial_sequence_count));
		}

		particle->state++;
	}

	if ((particle->sequence_index == NONE &&
			particle->state == _particle_state_next_sequence_looping) ||
		particle->state == _particle_state_still_looping)
	{
		if (particle->state == _particle_state_next_sequence_looping)
			particle->state = _particle_state_still_looping;

		if (particle->age < particle->lifespan &&
			definition->looping_sequence_count > 0)
		{
			particle->sequence_index = (short)(definition->initial_sequence_count +
				definition->first_sequence_index +
				particle_choice(particle, definition->looping_sequence_count));
		}
		else
		{
			particle->state++;
		}
	}

	if (particle->sequence_index == NONE &&
		particle->state == _particle_state_next_sequence_final)
	{
		if (definition->final_sequence_count > 0)
		{
			particle->sequence_index = (short)(definition->looping_sequence_count +
				definition->initial_sequence_count +
				definition->first_sequence_index +
				particle_choice(particle, definition->final_sequence_count));
		}

		particle->state++;
	}

	if (particle->sequence_index == NONE || !bitmap->sequences.count)
	{
		particle_die(particle_index);

		return FALSE;
	}

	particle->sequence_index = (short)PIN(particle->sequence_index, 0, bitmap->sequences.count - 1);

	return TRUE;
}

static boolean particle_next_frame(
	long particle_index)
{
	struct particle_datum *particle = particle_get(particle_index);
	struct particle_definition *definition = particle_definition_get(particle->definition_index);
	struct bitmap_group *bitmap = bitmap_group_get(definition->bitmap.index);
	boolean result = TRUE;

	particle->frame_time = 0.0f;

	if (TEST_FLAG(particle->flags, _particle_datum_animates_backwards_bit))
	{
		if (particle->frame_index > 0)
		{
			particle->frame_index--;
		}
		else
		{
			result = particle_next_sequence(particle_index);

			if (result)
			{
				struct bitmap_group_sequence *sequence = TAG_BLOCK_GET_ELEMENT(
					&bitmap->sequences,
					particle->sequence_index,
					struct bitmap_group_sequence);

				particle->frame_index = (short)(sequence->sprites.count - 1);
			}
		}
	}
	else
	{
		struct bitmap_group_sequence *sequence = TAG_BLOCK_GET_ELEMENT(
			&bitmap->sequences,
			particle->sequence_index,
			struct bitmap_group_sequence);

		if (particle->frame_index + 1 < sequence->sprites.count)
		{
			particle->frame_index++;
		}
		else
		{
			result = particle_next_sequence(particle_index);
			particle->frame_index = 0;
		}
	}

	return result;
}

static boolean particle_update_frame_time(
	long particle_index,
	real dt)
{
	struct particle_datum *particle = particle_get(particle_index);
	struct particle_definition *definition = particle_definition_get(particle->definition_index);
	boolean result = TRUE;

	if (!TEST_FLAG(definition->flags, _particle_definition_animation_stops_at_rest_bit) ||
		!TEST_FLAG(particle->flags, _particle_datum_at_rest_bit))
	{
		if (TEST_FLAG(definition->flags, _particle_definition_animate_once_per_frame_bit))
		{
			if (dt != 0.0f && particles_update_ticks > 0)
				return particle_next_frame(particle_index);
		}
		else
		{
			if (particle->frame_time == -1.0f)
			{
				result = particle_next_frame(particle_index);
				particle->frame_time = 0.0f;
			}

			while (dt > 0.0f && result)
			{
				real frame_time_remaining = particle->frame_span - particle->frame_time;

				if (frame_time_remaining <= dt)
				{
					result = particle_next_frame(particle_index);
					dt = dt - frame_time_remaining;
				}
				else
				{
					particle->frame_time = dt + particle->frame_time;

					break;
				}
			}
		}
	}

	return result;
}

static boolean particle_update_physics(
	long particle_index,
	real dt)
{
	struct particle_datum *particle = particle_get(particle_index);
	struct particle_definition *definition = particle_definition_get(particle->definition_index);

	if (!TEST_FLAG(particle->flags, _particle_datum_at_rest_bit))
	{
		boolean settled = FALSE;
		struct point_physics_definition *physics = point_physics_definition_get(definition->physics.index);

		if (particle->object_index == NONE)
		{
			real_vector3d collision_normal;
			short collision_material_type;
			unsigned long collision_flags;

			collision_flags = point_physics_update(
				0,
				physics,
				&particle->location,
				NONE,
				&particle->position,
				&particle->translational_velocity,
				NULL,
				&collision_normal,
				&collision_material_type,
				particle_get_radius(particle_index),
				dt);

			if (TEST_FLAG(collision_flags, _point_physics_collided_with_structure_bit))
			{
				long collision_effect_index = definition->collision_effect.index;

				if (collision_effect_index != NONE ||
					definition->collision_material_effects.index)
				{
					real scale = (magnitude3d(&particle->translational_velocity) -
						particle_collision_effect_scale_bounds[_particle_collision_scale_lower_bound]) /
						(particle_collision_effect_scale_bounds[_particle_collision_scale_upper_bound] -
							particle_collision_effect_scale_bounds[_particle_collision_scale_lower_bound]);

					if (scale < 0.0f)
						scale = 0.0f;
					else if (scale > 1.0f)
						scale = 1.0f;

					if (collision_effect_index != NONE)
					{
						particle_effect_new(
							particle,
							definition->collision_effect.group_tag,
							collision_effect_index,
							scale);
					}

					if (definition->collision_material_effects.index != NONE &&
						!particle_leave() &&
						material_effect_visible(&particle->position))
					{
						struct particle_set_off set_off;

						csmemset(&set_off, 0, sizeof(set_off));
						set_off.material = TRUE;
						set_off.material_type = collision_material_type;
						set_off.definition_index = definition->collision_material_effects.index;
						set_off.scale = scale;
						set_off.position = particle->position;
						set_off.direction = collision_normal;
						set_off.location = particle->location;
						particle_set_off(&set_off);
					}
				}

				if (TEST_FLAG(definition->flags,
					_particle_definition_dies_on_contact_with_structure_bit))
				{
					if (definition->collision_effect.index == NONE)
						particle_die(particle_index);
					else
						particle_remove(particle_index);

					return FALSE;
				}
			}

			if ((TEST_FLAG(collision_flags, _point_physics_in_air_bit) &&
					TEST_FLAG(definition->flags,
						_particle_definition_dies_on_contact_with_air_bit)) ||
				(TEST_FLAG(collision_flags, _point_physics_in_water_bit) &&
					TEST_FLAG(definition->flags,
						_particle_definition_dies_on_contact_with_water_bit)))
			{
				particle_die(particle_index);

				return FALSE;
			}

			if (TEST_FLAG(collision_flags, _point_physics_collided_with_structure_bit) ||
				TEST_FLAG(collision_flags, _point_physics_collided_with_water_bit))
			{
				if (collision_normal.k > 0.8f)
					settled = TRUE;

				particle->frame_span = definition->frames_per_second_contact_deterioration +
					particle->frame_span;
			}
		}
		else
		{
			real radius;
			real friction;
			real mass;
			real scale;

			if (!TEST_FLAG(particle->flags, _particle_datum_attached_to_local_player_bit) &&
				!object_try_and_get(particle->object_index))
			{
				particle_remove(particle_index);

				return FALSE;
			}

			radius = particle_get_radius(particle_index);
			friction = physics->air_friction * radius * radius;
			mass = point_physics_definition_get_mass(physics, radius);

			if (mass == 0.0f)
			{
				scale = (friction == 0.0f) ? 1.0f : 0.0f;
			}
			else
			{
				scale = 1.0f - friction / mass * dt;
				if (scale < 0.0f)
					scale = 0.0f;
				else if (scale > 1.0f)
					scale = 1.0f;
			}

			particle->translational_velocity.i = scale * particle->translational_velocity.i;
			particle->translational_velocity.j = scale * particle->translational_velocity.j;
			particle->translational_velocity.k = scale * particle->translational_velocity.k;

			particle->position.x = particle->translational_velocity.i * dt + particle->position.x;
			particle->position.y = particle->translational_velocity.j * dt + particle->position.y;
			particle->position.z = particle->translational_velocity.k * dt + particle->position.z;

			settled = TRUE;
		}

		if (magnitude_squared3d(&particle->translational_velocity) < 0.0625f)
		{
			if (settled)
			{
				if (TEST_FLAG(definition->flags, _particle_definition_dies_at_rest_bit))
				{
					particle_die(particle_index);

					return FALSE;
				}

				SET_FLAG(particle->flags, _particle_datum_at_rest_bit, TRUE);
			}
		}
		else
		{
			particle->direction = particle->translational_velocity;
		}

		particle->rotation = dt * particle->angular_velocity + particle->rotation;
	}
	else if (particle->object_index != NONE && !object_try_and_get(particle->object_index))
	{
		particle_remove(particle_index);

		return FALSE;
	}

	return TRUE;
}

/* Halo 360 FPS (2026-12-22): a particle's colour takes on the light of the place where it is made, and for some the colour of
the ground there: the ground below is searched for and two textures are read, some 25 us (light_particle). A blow, an
explosion or a carrier's burst makes a hundred particles at once, and their light was nearly half of such a tick's time. So
one that flies by itself is only marked when it is made (it moves nowhere before its first update), and lit by the thread
that updates it first, before anything draws it (particles_update_try). One that hangs on an
object is lit at once: where the object is then is not kept. */
static void particle_light(
	struct particle_datum *particle,
	real_point3d const *position)
{
	struct particle_definition const *definition = particle_definition_get(particle->definition_index);
	real_rgb_color light;
	real_rgb_color diffuse;

	light_particle(position, &light, &diffuse, FALSE);

	match_assert_valid_real_rgb_color(
		"c:\\halo\\SOURCE\\effects\\particles.c",
		207,
		&light);
	match_assert_valid_real_rgb_color(
		"c:\\halo\\SOURCE\\effects\\particles.c",
		208,
		&diffuse);

	if (!TEST_FLAG(definition->flags, _particle_definition_self_illuminated_bit))
	{
		particle->color.rgb.red *= light.red;
		particle->color.rgb.green *= light.green;
		particle->color.rgb.blue *= light.blue;
	}

	if (TEST_FLAG(definition->flags, _particle_definition_tint_from_diffuse_texture_bit))
	{
		particle->color.rgb.red *= diffuse.red;
		particle->color.rgb.green *= diffuse.green;
		particle->color.rgb.blue *= diffuse.blue;
	}
	SET_FLAG(particle->flags, _particle_datum_to_be_lit_bit, FALSE);

	return;
}

/* (whoever has the particle to itself: the thread that updates it, or the drawing's list. The drawing has begun by then, so
the ground's textures are looked up as the drawing looks them up: the cache only read, what was used noted for the frame's
end, draw_reads.h) */
void particle_light_due(
	long particle_index)
{
	struct particle_datum *particle = particle_get(particle_index);

	if (TEST_FLAG(particle->flags, _particle_datum_to_be_lit_bit))
	{
		draw_reads_drawing(1);
		particle_light(particle, &particle->position);
		draw_reads_drawing(0);
	}

	return;
}

void particle_new_unguarded(
	struct new_particle_data const *data)
{
	struct particle_definition *definition;
	struct particle_datum *particle;
	struct location location;
	real_point3d position;
	long particle_index;

	match_assert_valid_real_vector3d(
		"c:\\halo\\SOURCE\\effects\\particles.c",
		109,
		&data->velocity);
	match_assert_valid_real_point3d(
		"c:\\halo\\SOURCE\\effects\\particles.c",
		110,
		&data->position);
	match_assert_valid_real_argb_color(
		"c:\\halo\\SOURCE\\effects\\particles.c",
		111,
		&data->color);

	if (data->definition_index == NONE)
		return;

	definition = particle_definition_get(data->definition_index);

	if (data->object_index != NONE)
	{
		if (data->attached_to_local_player)
		{
			matrix4x3_transform_point(
				first_person_weapon_get_node_matrix(data->local_player_index, data->node_index),
				&data->position,
				&position);
		}
		else
		{
			matrix4x3_transform_point(
				object_get_node_matrix(data->object_index, data->node_index),
				&data->position,
				&position);
		}
	}
	else
	{
		position = data->position;
	}

	scenario_location_from_point(&location, &position);

	if (location.leaf_index == NONE ||
		!new_particle_is_visible(definition, &location, &position, data->radius))
	{
		return;
	}

	particle_index = datum_new(particle_data);

	if (particle_index == NONE)
		return;

	particle = particle_get(particle_index);

	particle->flags = 0;
	if (TEST_FLAG(definition->flags, _particle_definition_can_animate_backwards_bit))
	{
		particle->flags |= local_random() &
			(unsigned)FLAG(_particle_datum_animates_backwards_bit);
	}
	if (TEST_FLAG(definition->flags, _particle_definition_random_horizontal_mirroring_bit))
	{
		particle->flags |= local_random() &
			(unsigned)FLAG(_particle_datum_u_mirror_bit);
	}
	if (TEST_FLAG(definition->flags, _particle_definition_random_vertical_mirroring_bit))
	{
		particle->flags |= local_random() &
			(unsigned)FLAG(_particle_datum_v_mirror_bit);
	}
	SET_FLAG(particle->flags, _particle_datum_dont_draw_first_person_bit,
		data->dont_draw_first_person);
	SET_FLAG(particle->flags, _particle_datum_dont_draw_third_person_bit,
		data->dont_draw_third_person);
	SET_FLAG(particle->flags, _particle_datum_attached_to_local_player_bit,
		data->attached_to_local_player);

	particle->definition_index = data->definition_index;
	particle->local_player_index = (byte)data->local_player_index;
	particle->object_index = data->object_index;
	particle->node_index = data->node_index;
	particle->state = _particle_state_next_sequence_initial;
	particle->last_rendered_frame_index = render_frame_index_get();

	particle->lifespan = real_local_random_range(
		definition->life_span_lower_bound,
		definition->life_span_upper_bound);
	if (particle->lifespan > PARTICLE_SHARED_LIFESPAN)
	{
		particle->lifespan = (particle->lifespan - PARTICLE_SHARED_LIFESPAN) /
			local_player_count() + PARTICLE_SHARED_LIFESPAN;
	}

	particle->frame_span = definition->frames_per_second_upper_bound != 0.0f
		? 1.0f / real_local_random_range(
			definition->frames_per_second_lower_bound,
			definition->frames_per_second_upper_bound)
		: FLT_MAX;
	particle->frame_time = -1.0f;

	particle->location = location;
	particle->position = data->position;
	particle->direction = data->direction;
	particle->rotation = data->rotation;
	particle->radius = data->radius;
	particle->color = data->color;
	particle->translational_velocity = data->velocity;

	if (particle->object_index == NONE)
	{
		real mass = point_physics_definition_get_mass(
			point_physics_definition_get(definition->physics.index),
			particle_get_radius(particle_index));

		particle->translational_velocity.i = data->initial_impulse.i * mass +
			particle->translational_velocity.i;
		particle->translational_velocity.j = data->initial_impulse.j * mass +
			particle->translational_velocity.j;
		particle->translational_velocity.k = data->initial_impulse.k * mass +
			particle->translational_velocity.k;
	}

	particle->angular_velocity = data->angular_velocity;

	if (!TEST_FLAG(definition->flags, _particle_definition_self_illuminated_bit) ||
		TEST_FLAG(definition->flags, _particle_definition_tint_from_diffuse_texture_bit))
	{
		/* (Halo 360 FPS: one that flies by itself by the first thread that moves it, particle_light) */
		if (particle->object_index == NONE && frame_loop_can())
			SET_FLAG(particle->flags, _particle_datum_to_be_lit_bit, TRUE);
		else
			particle_light(particle, &position);
	}

	if (particle_next_sequence(particle_index))
	{
		struct bitmap_group *bitmap = bitmap_group_get(definition->bitmap.index);
		struct bitmap_group_sequence *sequence = TAG_BLOCK_GET_ELEMENT(
			&bitmap->sequences,
			particle->sequence_index,
			struct bitmap_group_sequence);

		if (TEST_FLAG(definition->flags,
			_particle_definition_animation_starts_on_random_frame_bit))
		{
			particle->frame_index = (short)((TEST_FLAG(particle->flags,
					_particle_datum_animates_backwards_bit) ? 1 : NONE) +
				local_random_range(0, (short)sequence->sprites.count));
		}
		else if (TEST_FLAG(particle->flags, _particle_datum_animates_backwards_bit))
		{
			particle->frame_index = (short)sequence->sprites.count;
		}
		else
		{
			particle->frame_index = NONE;
		}
	}

	return;
}

/* port (Halo 360 FPS tick-mt): under the objects phase's shared lock while its jobs run
on several threads */
void particle_new(
	struct new_particle_data const *data)
{
	/* (port: only what the game's thread makes between the update's halves; in a tick none is under way) */
	particles_update_finish();
	tick_shared_enter();
	particle_new_unguarded(data);
	tick_shared_leave();
}

/* port: whether the particle is drawn yet (render_particles.c) */
boolean particle_drawn(
	long particle_index)
{
	struct particle_datum *particle = particle_get(particle_index);
	struct particle_definition *definition = particle_definition_get(particle->definition_index);

	/* (one that animates once a tick steps its first frame at the first tick
	of particles_update, a fraction of a tick after its creation or almost a
	whole one, and dies at a later one: it is drawn from that first step, the
	Xbox's first update) */
	if (TEST_FLAG(definition->flags, _particle_definition_animate_once_per_frame_bit) &&
		particle->frame_time != -1.0f)
	{
		return TRUE;
	}

	return particle_age_drawn(
		particle->age,
		halo_draw_side() ? particles_draw_last_update_dt : particles_last_update_dt,
		game_players_are_double_speed()
			? 1.0f / (2 * TICKS_PER_SECOND)
			: 1.0f / TICKS_PER_SECOND);
}

void particles_hand_over(
	void)
{
	particles_draw_last_update_dt = particles_last_update_dt;
}

/* one particle's update: its age, its picture's frame and its movement */
static void particle_update(
	long particle_index,
	real dt)
{
	struct particle_datum *particle = particle_get(particle_index);
	struct particle_definition *definition = particle_definition_get(particle->definition_index);
	boolean was_new = (particle->age == 0.0f);

	/* port (Halo 360 FPS draw-reads, bits 0x200 and 0x400): what the drawing noted (particle_take_marks) */
	if (draw_reads_on(_draw_reads_particles_drawn_bit | _draw_reads_particles_delete_bit) &&
		particle_take_marks(particle_index, particle))
	{
		particle_remove(particle_index);
	}
	else if (particles_updating.frame_index - particle->last_rendered_frame_index >
		MAXIMUM_PARTICLE_UNRENDERED_FRAME_COUNT &&
		particle->last_rendered_frame_index < particles_tick_frame_indices[
			(particles_tick_frame_head + 1) % NUMBEROF(particles_tick_frame_indices)])
	{
		particle_remove(particle_index);
	}
	else
	{
		particle->age = dt + particle->age;

		if (particle->age >= particle->lifespan &&
			!was_new &&
			!definition->final_sequence_count)
		{
			particle_die(particle_index);
		}
		else
		{
			if (particle_update_frame_time(particle_index, dt))
				particle_update_physics(particle_index, dt);
		}
	}

	return;
}

/* (any of the scheduler's threads) the particles of the slots first to first + count - 1, tried */
static void particles_update_try(
	void *data,
	long first,
	long count)
{
	real dt = *(real const *)data;
	long particle_index;

	particle_try.trying = TRUE;
	for (particle_index = data_next_index(particle_data, first > 0 ? first - 1 : NONE);
		particle_index != NONE && DATUM_INDEX_TO_ABSOLUTE_INDEX(particle_index) < first + count;
		particle_index = data_next_index(particle_data, particle_index))
	{
		struct particle_datum *particle = particle_get(particle_index);
		struct particle_datum before;

		/* (its light is its own whatever the try comes to) */
		particle_light_due(particle_index);
		before = *particle;
		particle_try.left = FALSE;
		particle_update(particle_index, dt);
		if (particle_try.left)
			*particle = before;
		particle_tried_indices[DATUM_INDEX_TO_ABSOLUTE_INDEX(particle_index)] = particle_try.left ? NONE : particle_index;
	}
	particle_try.trying = FALSE;

	return;
}

/* (a location's last two bytes are nothing's, and whatever the stack held is copied into them) */
static void particle_location_even(
	struct particle_datum *particle)
{
	struct location location = particle->location;

	csmemset(&particle->location, 0, sizeof(particle->location));
	particle->location.leaf_index = location.leaf_index;
	particle->location.cluster_index = location.cluster_index;

	return;
}

/* the check mode (HALO_XENON_DRAW_BLOCKS 0x100): every particle tried again from where it was, by this thread alone, and
compared with what the threads made of it */
static void particles_update_try_checked(
	real dt)
{
	static struct particle_datum *before, *threads;
	static long threads_tried[HALO_PORT_MAXIMUM_PARTICLES];
	static unsigned long updates, checked, left, faults;
	unsigned long bytes = (unsigned long)particle_data->count * sizeof(struct particle_datum);
	short index;

	if (!before)
		before = calloc(HALO_PORT_MAXIMUM_PARTICLES * 2, sizeof(*before)), threads = before + HALO_PORT_MAXIMUM_PARTICLES;
	if (!before)
	{
		frame_loop_run(_frame_loop_particles, "particles' movement", particles_update_try, &dt, particle_data->count);
		return;
	}
	csmemcpy(before, particle_data->data, bytes);
	frame_loop_run(_frame_loop_particles, "particles' movement", particles_update_try, &dt, particle_data->count);
	csmemcpy(threads, particle_data->data, bytes);
	csmemcpy(threads_tried, particle_tried_indices, sizeof(threads_tried));
	csmemcpy(particle_data->data, before, bytes);
	particles_update_try(&dt, 0, particle_data->count);
	for (index = 0; index < particle_data->count; index++)
	{
		if (!before[index].header.identifier)
			continue;
		checked++;
		particle_location_even(&threads[index]);
		particle_location_even((struct particle_datum *)particle_data->data + index);
		left += particle_tried_indices[index] == NONE;
		if (particle_tried_indices[index] != threads_tried[index] ||
			csmemcmp(&threads[index], (struct particle_datum *)particle_data->data + index, sizeof(struct particle_datum)))
		{
			if (faults++ < 10)
				platform_log("particles: FAULT: the particle in slot %d is not the same by several threads and by one", index);
		}
	}
	if (++updates % 600 == 0)
		platform_log("particles: %lu updates by several threads checked, %lu particles, %lu left to the game's thread, %lu "
			"not the same", updates, checked, left, faults);

	return;
}

/* the particles tried by several threads, where they can be (particle_try): handed out, and done by frame_loop_finish.
FALSE: none is */
static boolean particles_update_by_threads(
	void)
{
	if (!frame_loop_can())
		return FALSE;
	if (draw_blocks_on(DRAW_BLOCKS_CHECK))
		particles_update_try_checked(particles_updating.dt);
	else
	{
		frame_loop_start(_frame_loop_particles, "particles' movement", particles_update_try, &particles_updating.dt,
			particle_data->count);
	}

	return TRUE;
}

void particles_update(
	real dt)
{
	particles_update_finish();
	profile_enter(particles_update_section);

	/* port: (particle_drawn) */
	particles_last_update_dt = dt;

	{
		long tick;

		particles_leftover_ticks += dt * TICKS_PER_SECOND;
		particles_update_ticks = (long)particles_leftover_ticks;
		particles_leftover_ticks -= (real)particles_update_ticks;
		for (tick = 0;
			tick < MIN(particles_update_ticks, (long)NUMBEROF(particles_tick_frame_indices));
			tick++)
		{
			particles_tick_frame_head =
				(particles_tick_frame_head + 1) % NUMBEROF(particles_tick_frame_indices);
			particles_tick_frame_indices[particles_tick_frame_head] = render_frame_index_get();
		}
	}

	/* (Halo 360 FPS: by several threads first, what stays within each particle: particle_try) */
	particles_updating.dt = dt;
	particles_updating.frame_index = render_frame_index_get();
	particles_updating.tried = particles_update_by_threads();
	particles_updating.begun = TRUE;
	if (!particles_updating.tried)
		particles_update_finish();

	profile_exit(particles_update_section);

	return;
}

void particles_update_finish(
	void)
{
	long particle_index;
	boolean log;

	if (!particles_updating.begun)
		return;
	/* (first: an effect one of them makes asks for this again, particle_new) */
	particles_updating.begun = FALSE;
	/* (their collision tests belong to a period of the log, which game_frame has ended) */
	log = !collision_log_in_period();
	if (log)
		collision_log_continue_period(1);
	profile_scope(particles_wait_section, frame_loop_finish(_frame_loop_particles);)
	profile_scope_enter(particles_left_section)
	for (particle_index = data_next_index(particle_data, NONE);
		particle_index != NONE;
		particle_index = data_next_index(particle_data, particle_index))
	{
		long *tried_index = &particle_tried_indices[DATUM_INDEX_TO_ABSOLUTE_INDEX(particle_index)];

		if (particles_updating.tried && *tried_index == particle_index)
			*tried_index = NONE;
		else
		{
			particle_light_due(particle_index);
			particle_update(particle_index, particles_updating.dt);
		}
	}
	if (draw_reads_on(_draw_reads_particles_drawn_bit | _draw_reads_particles_delete_bit))
		particles_marks_clear();
	profile_scope_exit(particles_left_section)
	if (log)
		collision_log_end_period();

	return;
}

/* ---------- private code */

/* port: a tick's update in one step (the Xbox's frame, which a fixed timestep keeps)
draws what it leaves, as did the Xbox, and so does any particle created after
it (age 0). Otherwise a particle is drawn once its age is past a tick: past it,
not at it, because the frames' steps can add up to a particle's span of exactly
a tick, and one that lives a tick then lasts until the next update. */
static boolean particle_age_drawn(
	real age,
	real update_dt,
	real tick_dt)
{
	if (update_dt >= tick_dt * (1.0f - PARTICLE_DRAW_TICK_TOLERANCE) && age <= update_dt)
		return TRUE;

	return age > tick_dt * (1.0f + PARTICLE_DRAW_TICK_TOLERANCE);
}
