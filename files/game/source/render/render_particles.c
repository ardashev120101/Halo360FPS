/*
RENDER_PARTICLES.C

symbols in this file:
0017BD20 00b0:
	_local_player_is_first_person (0000)
0017BDD0 0030:
	_compare_rendered_particles (0000)
0017BE00 0490:
	_render_particles (0000)
0030E180 05f8:
	_render_particles_section (0000)
*/

/* ---------- headers */

#include <stdlib.h>

#include "camera/director.h"
#include "cseries/cseries.h"
#include "cseries/profile.h"
#include "effects/particles.h"
#include "game/players.h"
#include "interface/first_person_weapons.h"
#include "render.h"
#include "render_cameras_internal.h"
#include "render_particles.h"
#include "render_sprite.h"
#include "tag_files/tag_groups.h"
#include "units/unit_definitions.h"
#include "units/units.h"
#include "drawing/view_fov.h" /* port: game/source/drawing/view_fov.c */
#include "drawing/draw_reads.h" /* Halo 360 FPS: game/source/drawing/draw_reads.c (the drawing only draws) */
#include "drawing/draw_mt_particles.h" /* Halo 360 FPS: game/source/drawing/draw_mt_particles.c (HALO_XENON_DRAW_MT_PARTICLES) */
#include "drawing/draw_mt_particle_chunks.h" /* Halo 360 FPS: game/source/drawing/draw_mt_particle_chunks.c */
#include "scheduler/cut_even.h" /* Halo 360 FPS: game/source/scheduler/cut_even.h */
#include "drawing/sprite_set_pieces.h" /* Halo 360 FPS: game/source/drawing/sprite_set_pieces.c */
#include "drawing/draw_view.h" /* Halo 360 FPS: the cameras as at the hand-over on a job (game/source/drawing/draw_view.h); last */

/* ---------- constants */

enum
{
	/* render_particles lists every visible particle in an array of this size
	without a bound check, so it must stay the size of the native builds'
	particle pool (effects/particles.c, halo_port_capacity.h) */
	MAXIMUM_RENDERED_PARTICLES = HALO_PORT_MAXIMUM_PARTICLES,
	/* the native builds' (halo_port_capacity.h: the Xbox's 512 on Android
	and the Xbox builds) */
	MAXIMUM_RENDERED_PARTICLE_GROUPS = HALO_PORT_MAXIMUM_RENDERED_PARTICLE_GROUPS,
};

/* ---------- macros */

/* ---------- structures */

struct rendered_particle_datum
{
	short particle_index;
	short definition_index;
	short cluster_index;
	boolean attached_to_first_person_weapon;
	/* port (Halo 360 FPS): what it costs to build, in particles that have their light already */
	byte cost;
};

typedef char rendered_particle_size_assert[
	sizeof(struct rendered_particle_datum) == 8 ? 1 : -1];

/* ---------- prototypes */

/* ---------- globals */

static struct profile_section render_particles_section =
{
	"render_particles",
	NONE,
	TRUE,
};

/* ---------- public code */

boolean local_player_is_first_person(
	short local_player_index)
{
	boolean result =
		director_get_perspective(local_player_index) ==
		_director_perspective_first_person;

	if (!result)
	{
		long player_index = local_player_get_player_index(local_player_index);
		struct player_datum *player = player_get(player_index);

		if (player->unit_index != NONE)
		{
			struct unit_datum *unit = unit_get(player->unit_index);

			if (unit->object.parent_object_index != NONE &&
				unit->unit.parent_seat_index != NONE)
			{
				struct unit_datum *parent_unit =
					unit_get(unit->object.parent_object_index);
				struct unit_seat *seat = TAG_BLOCK_GET_ELEMENT(
					&unit_definition_get(parent_unit->definition_index)->unit.seats,
					unit->unit.parent_seat_index,
					struct unit_seat);

				if (TEST_FLAG(seat->flags, _unit_seat_gunner_bit))
					result = TRUE;
			}
		}
	}

	return result;
}

static int __cdecl compare_rendered_particles(
	void const *left_pointer,
	void const *right_pointer)
{
	struct rendered_particle_datum const *left = left_pointer;
	struct rendered_particle_datum const *right = right_pointer;
	int result = left->definition_index - right->definition_index;

	if (!result)
	{
		result = left->cluster_index - right->cluster_index;
		if (!result)
		{
			result =
				left->attached_to_first_person_weapon -
				right->attached_to_first_person_weapon;
		}
	}

	return result;
}

/* (Halo 360 FPS job system, game/source/drawing/draw_mt_particle_chunks.c: the pass cut in three, the visible particles
listed, sorted and grouped (render_particles_gather), then the groups built (render_particles_build), so that they
can be built in chunks on several threads, and last what they leave in their shaders (render_particles_shaders).
render_particles does all three, as before.) */
struct render_particles_list
{
	struct rendered_particle_datum particles[MAXIMUM_RENDERED_PARTICLES];
	short group_particle_counts[MAXIMUM_RENDERED_PARTICLE_GROUPS];
	short group_firsts[MAXIMUM_RENDERED_PARTICLE_GROUPS];
	long group_costs[MAXIMUM_RENDERED_PARTICLE_GROUPS];
	/* the mean radius of those drawn, for the shader: each written by the thread that builds the group */
	real group_radii[MAXIMUM_RENDERED_PARTICLE_GROUPS];
	/* what each particle of a group in pieces adds to its set (sprite_set_pieces.h), as many as `particles`; NULL: no group is ever cut */
	struct sprite_set_place *places;
	short particle_count, group_count;
};

/* (a particle made since the last update gets its light where it is built, some 25 us beside the 3 of the building:
Keyes' fights, halo_dd92) */
#define UNLIT_PARTICLE_COST 8

/* the listed particles counted into their groups (rendered_particles_count_into_groups) */
enum
{
	MOST_COUNTED_GROUPS = 512,
	COUNTED_GROUP_PLACES = 1024,   /* (a power of two, twice as many) */
	COUNTED_GROUP_SHIFT = 32 - 10
};

struct rendered_particles_counting
{
	struct rendered_particle_datum ordered[MAXIMUM_RENDERED_PARTICLES];
	unsigned short group_of[MAXIMUM_RENDERED_PARTICLES];
	unsigned int keys[MOST_COUNTED_GROUPS];
	long costs[MOST_COUNTED_GROUPS];
	short counts[MOST_COUNTED_GROUPS];
	short next[MOST_COUNTED_GROUPS];      /* where the group's next particle goes */
	short by_key[MOST_COUNTED_GROUPS];
	short places[COUNTED_GROUP_PLACES];   /* by a hash of the key: 1 + the group, 0 none */
};

/* (on the heap, made by the game's thread at the first hand-over: the console's program has little room left) */
static struct render_particles_list *chunks_list;
static struct rendered_particles_counting *particles_counting;

struct render_particles_list *render_particles_list_shared(
	void)
{
	if (!chunks_list && (chunks_list = malloc(sizeof(*chunks_list))) != NULL)
		chunks_list->places = malloc(MAXIMUM_RENDERED_PARTICLES * sizeof(*chunks_list->places));
	if (!particles_counting)
		particles_counting = malloc(sizeof(*particles_counting));
	return chunks_list;
}

/* port (Halo 360 FPS, 2026-12-23): the listed particles in their order (compare_rendered_particles) and cut into groups, by
counting. A fight has a thousand of them in some tens of groups; the sort compared them two by two, a good part of the 1.2 to
1.4 ms the list took, and all the particles' blocks wait for the list (0.3 to 0.6 ms now, halo_dd95d). Those
of one group keep the pool's order, which the sort left to chance. FALSE: no room for it, and nothing has changed */
static boolean rendered_particles_count_into_groups(
	struct render_particles_list *list)
{
	struct rendered_particles_counting *counting = particles_counting;
	long group_count = 0, index, gap;
	short first = 0;

	if (!counting)
		return FALSE;
	csmemset(counting->places, 0, sizeof(counting->places));
	for (index = 0; index < list->particle_count; index++)
	{
		struct rendered_particle_datum const *particle = &list->particles[index];
		/* (unsigned, and in the same order: the definition, the cluster from NONE on, the hand) */
		unsigned int const key = (unsigned int)(unsigned short)(particle->definition_index ^ 0x8000) << 16 |
			((unsigned int)(particle->cluster_index + 1) << 1 & 0xFFFE) | (particle->attached_to_first_person_weapon != 0);
		unsigned int place = key * 2654435769u >> COUNTED_GROUP_SHIFT;
		long group;

		while ((group = counting->places[place]) != 0 && counting->keys[group - 1] != key)
			place = (place + 1) & (COUNTED_GROUP_PLACES - 1);
		if (!group)
		{
			if (group_count >= MOST_COUNTED_GROUPS)
				return FALSE;
			counting->keys[group_count] = key;
			counting->costs[group_count] = 0;
			counting->counts[group_count] = 0;
			counting->by_key[group_count] = (short)group_count;
			group = ++group_count;
			counting->places[place] = (short)group;
		}
		counting->group_of[index] = (unsigned short)(group - 1);
		counting->counts[group - 1]++;
		counting->costs[group - 1] += particle->cost;
	}
	/* (the groups by their keys, no two the same) */
	for (gap = 121; gap; gap /= 3)
		for (index = gap; index < group_count; index++)
		{
			short const group = counting->by_key[index];
			long at = index;

			for (; at >= gap && counting->keys[counting->by_key[at - gap]] > counting->keys[group]; at -= gap)
				counting->by_key[at] = counting->by_key[at - gap];
			counting->by_key[at] = group;
		}
	for (index = 0; index < group_count; index++)
	{
		short const group = counting->by_key[index];

		list->group_firsts[index] = counting->next[group] = first;
		list->group_particle_counts[index] = counting->counts[group];
		list->group_costs[index] = counting->costs[group];
		first += counting->counts[group];
	}
	for (index = 0; index < list->particle_count; index++)
		counting->ordered[counting->next[counting->group_of[index]]++] = list->particles[index];
	csmemcpy(list->particles, counting->ordered, list->particle_count * sizeof(list->particles[0]));
	list->group_count = (short)group_count;
	return TRUE;
}

short render_particles_gather(
	struct render_particles_list *list)
{
	short group_count = 0;

	list->particle_count = 0;
	list->group_count = 0;
	if (!render_particles_enabled)
		return 0;
	{
		short local_player_index = render.local_player_index;
		long particle_index;

		if (local_player_index == NONE ||
			!local_player_is_first_person(local_player_index))
		{
			local_player_index = MAXIMUM_LOCAL_PLAYERS;
		}

		for (particle_index = data_next_index(particle_data, NONE);
			particle_index != NONE;
			particle_index = data_next_index(particle_data, particle_index))
		{
			struct particle_datum *particle = particle_get(particle_index);
			boolean owned_by_local_player =
				particle->local_player_index == local_player_index;

			/* port: particle_drawn holds back a particle until a tick's
			update has passed, as the Xbox's frame a tick did */
			/* port: not the first-person weapon's with it hidden (view_fov.c) */
			if (particle_drawn(particle_index) &&
				render_location_visible(&particle->location) &&
				viewmodel_draws_geometry(owned_by_local_player &&
					TEST_FLAG(particle->flags, _particle_datum_dont_draw_third_person_bit)) &&
				(!TEST_FLAG(
					particle->flags,
					_particle_datum_dont_draw_first_person_bit) ||
					!owned_by_local_player) &&
				(!TEST_FLAG(
					particle->flags,
					_particle_datum_dont_draw_third_person_bit) ||
					owned_by_local_player))
			{
				struct rendered_particle_datum *rendered_particle =
					&list->particles[list->particle_count++];

				rendered_particle->cost = TEST_FLAG(particle->flags, _particle_datum_to_be_lit_bit)
					? UNLIT_PARTICLE_COST : 1;
				rendered_particle->particle_index = (short)particle_index;
				rendered_particle->definition_index =
					(short)particle->definition_index;
				rendered_particle->cluster_index =
					particle->location.cluster_index;
				/* port: a charge stuck to the viewmodel is drawn with it.
				One that also shows on the body was left on the world's
				view, and the near plane cut it down. */
				rendered_particle->attached_to_first_person_weapon =
					owned_by_local_player &&
					(TEST_FLAG(
						particle->flags,
						_particle_datum_dont_draw_third_person_bit) ||
					TEST_FLAG(
						particle->flags,
						_particle_datum_attached_to_local_player_bit));
			}
		}

	}
	if (list->particle_count > 0 && rendered_particles_count_into_groups(list))
		return list->group_count;
	if (list->particle_count > 0)
	{
		short rendered_particle_count = list->particle_count;

		qsort(
			list->particles,
			list->particle_count,
			sizeof(struct rendered_particle_datum),
			compare_rendered_particles);

		{
			struct rendered_particle_datum *rendered_particle =
				list->particles;
			short *current_sprite_group = NULL;
			short previous_definition_index = NONE;
			short previous_cluster_index = NONE;
			boolean previous_attached_to_first_person_weapon = FALSE;

			while (rendered_particle_count-- > 0)
			{
				if (rendered_particle->definition_index ==
						previous_definition_index &&
					rendered_particle->cluster_index ==
						previous_cluster_index &&
					rendered_particle->attached_to_first_person_weapon ==
						previous_attached_to_first_person_weapon)
				{
					(*current_sprite_group)++;
					list->group_costs[group_count - 1] += rendered_particle->cost;
				}
				else
				{
					if (group_count >= MAXIMUM_RENDERED_PARTICLE_GROUPS)
						break;

					current_sprite_group =
						&list->group_particle_counts[group_count++];
					*current_sprite_group = 1;
					list->group_costs[group_count - 1] = rendered_particle->cost;
					previous_definition_index =
						rendered_particle->definition_index;
					previous_cluster_index =
						rendered_particle->cluster_index;
					previous_attached_to_first_person_weapon =
						rendered_particle->attached_to_first_person_weapon;
				}

				rendered_particle++;
			}
		}

	}
	{
		short group_index, first = 0;

		for (group_index = 0; group_index < group_count; group_index++)
		{
			list->group_firsts[group_index] = first;
			first += list->group_particle_counts[group_index];
		}
	}
	list->group_count = group_count;
	return group_count;
}

/* what each group costs to build (the chunks' cuts), and how many particles it has */
long const *render_particles_group_costs(
	struct render_particles_list const *list)
{
	return list->group_costs;
}

short render_particles_group_size(
	struct render_particles_list const *list,
	short group_index)
{
	return list->group_particle_counts[group_index];
}

int render_particles_cut(
	struct render_particles_list const *list,
	int parts,
	long least,
	long least_piece,
	struct cut_end *ends)
{
	/* (no memory for the pieces' places: the groups stay whole) */
	return cut_even(list->group_costs, list->places ? list->group_particle_counts : NULL, list->group_count, parts, least, least_piece, ends);
}

/* every group built: the mean radius of a group's particles goes to its shader, as the depth map's scale. Groups of one
definition share the shader, and the last of them wins, as it does when one thread builds them in their order */
void render_particles_shaders(
	struct render_particles_list const *list)
{
	short group_index;

	for (group_index = 0; group_index < list->group_count; group_index++)
	{
		struct particle_definition *definition = particle_definition_get(
			list->particles[list->group_firsts[group_index]].definition_index);

		definition->shader.secondary_map_radius = list->group_radii[group_index];
	}
}

int render_particles_build(
	struct render_particles_list *list,
	struct cut_end const *first_end,
	struct cut_end const *end,
	struct sprite_set_piece *pieces)
{
	struct build_sprite_data sprite_data;
	real_point3d position;
	real_vector3d direction;
	int piece_count = 0;

	{
		short group_index;

		for (group_index = first_end->things; group_index < end->things + (end->within > 0); group_index++)
		{
			/* port (Halo 360 FPS): the particles of this group that are built here, all of them or a piece */
			short const skipped = group_index == first_end->things ? first_end->within : 0;
			short const particles_end = group_index < end->things ? list->group_particle_counts[group_index] : end->within;
			struct rendered_particle_datum *rendered_particle =
				list->particles + list->group_firsts[group_index] + skipped;
			struct sprite_set_place *place = list->places + list->group_firsts[group_index] + skipped;
			struct sprite_set_piece *piece = NULL;
			struct particle_definition *definition =
				particle_definition_get(
					rendered_particle->definition_index);
			short particle_count = particles_end - skipped;
			real total_radius = 0.0f;
			short built_particle_count = 0;

			if (particle_count < list->group_particle_counts[group_index])
			{
				piece = &pieces[piece_count++];
				piece->set = group_index;
				piece->draw_count = 0;
				piece->big = NULL;
				csmemset(place, 0, particle_count * sizeof(*place));
				draw_mt_chunks_piece(piece);
			}
			build_sprites_begin(
				&sprite_data,
				particle_count,
				definition->bitmap.index,
				&definition->shader,
				rendered_particle->attached_to_first_person_weapon
					? FLAG(_build_sprites_first_person_bit)
					: 0);

			for (; particle_count-- > 0; place++)
			{
				struct particle_datum *particle =
					particle_get(rendered_particle->particle_index);
				real radius =
					particle_get_radius(rendered_particle->particle_index);

				if (particle->object_index != NONE)
				{
					real_matrix4x3 const *node_matrix;

					if (TEST_FLAG(
						particle->flags,
						_particle_datum_attached_to_local_player_bit))
					{
						node_matrix =
							first_person_weapon_get_node_matrix(
								particle->local_player_index,
								particle->node_index);
					}
					else if (object_try_and_get(particle->object_index))
					{
						node_matrix = object_get_node_matrix(
							particle->object_index,
							particle->node_index);
					}
					else
					{
						/* (Halo 360 FPS draw-mt particles: on the helper, deleted at the join; draw-reads bit
						0x400: noted for the tick's particles_update) */
						particle_object_gone(rendered_particle->particle_index);
						rendered_particle++;
						continue;
					}

					matrix4x3_transform_point(
						node_matrix,
						&particle->position,
						&position);
					matrix4x3_transform_normal(
						node_matrix,
						&particle->direction,
						&direction);
				}
				else
				{
					position = particle->position;
					direction = particle->direction;
					/* January explicitly reasserts the detached sentinel here. (Halo 360 FPS draw-reads bit
					0x200: not again by the drawing; it is NONE already) */
					if (!draw_reads_on(_draw_reads_particles_drawn_bit))
						particle->object_index = NONE;
				}

				{
					real diameter =
						render_frustum_sphere_diameter_in_pixels(
							&render.frustum,
							&position,
							radius);

					if (diameter > definition->lod_cutoff)
					{
						real fade;
						real scale;
						real remaining_life;
						unsigned long flags;
						word particle_flags;

						fade = 1.0f;
						built_particle_count++;
						scale =
							(radius + radius) *
							definition->runtime_oo_width;
						remaining_life =
							particle->lifespan - particle->age;
						total_radius += radius;

						if (diameter < definition->minimum_pixels)
						{
							scale =
								(definition->minimum_pixels / diameter) * scale;
						}

						if (definition->fade_in_time > 0.0f &&
							particle->age < definition->fade_in_time)
						{
							fade = particle->age / definition->fade_in_time;
						}

						if (definition->fade_out_time > 0.0f &&
							remaining_life < definition->fade_out_time)
						{
							fade *=
								remaining_life / definition->fade_out_time;
						}

						/* port (Halo 360 FPS): one made since the last update has its light by now too */
						particle_light_due(rendered_particle->particle_index);
						flags = 0;
						particle_flags = particle->flags;
						SET_FLAG(
							flags,
							_build_sprite_u_mirror_bit,
							TEST_FLAG(
								particle_flags,
								_particle_datum_u_mirror_bit));
						SET_FLAG(
							flags,
							_build_sprite_v_mirror_bit,
							TEST_FLAG(
								particle_flags,
								_particle_datum_v_mirror_bit));

						if (piece)
							sprite_data.centroid = *global_origin3d;
						build_sprite(
							&sprite_data,
							definition->sprite_orientation,
							particle->sequence_index,
							particle->frame_index,
							&position,
							&direction,
							particle->rotation,
							scale,
							&particle->color,
							fade,
							flags);
						/* (a piece's places one by one, for the whole set's sum: nought and this one's added is this one's) */
						if (piece)
						{
							place->x = sprite_data.centroid.x;
							place->y = sprite_data.centroid.y;
							place->z = sprite_data.centroid.z;
							place->radius = radius;
						}

						/* (Halo 360 FPS draw-reads bit 0x200: noted for the tick's particles_update) */
						particle_note_drawn(rendered_particle->particle_index, render.frame_index);
					}
				}

				rendered_particle++;
			}

			if (!piece)
				list->group_radii[group_index] = built_particle_count ?
					total_radius / built_particle_count : 0.0f;
			build_sprites_end(&sprite_data);
			if (piece)
			{
				piece->sprite_count = sprite_data.sprite_count;
				piece->radius_count = built_particle_count;
				draw_mt_chunks_piece(NULL);
			}
		}
	}

	return piece_count;
}

void render_particles_pieces_join(
	struct render_particles_list *list,
	struct sprite_set_piece const *const *pieces,
	int piece_count)
{
	int first, end;

	for (first = 0; first < piece_count; first = end)
	{
		short const group_index = pieces[first]->set;
		struct sprite_set_place mean;
		real_point3d centroid;

		for (end = first + 1; end < piece_count && pieces[end]->set == group_index; end++)
			;
		if (sprite_set_pieces_mean(pieces + first, end - first, list->places + list->group_firsts[group_index],
			list->group_particle_counts[group_index], &mean) > 0)
		{
			centroid.x = mean.x;
			centroid.y = mean.y;
			centroid.z = mean.z;
			build_sprites_centre_to_world(&centroid);
			rasterizer_dynamic_unlit_geometry_pieces_join(pieces + first, end - first, &centroid);
		}
		list->group_radii[group_index] = mean.radius;
	}

	return;
}

void render_particles(
	void)
{
	/* (on the stack, as before: the chunks' list is render_particles_list_shared's) */
	struct render_particles_list list;

	profile_enter(render_particles_section);
	list.places = NULL;
	if (render_particles_gather(&list) > 0)
	{
		struct cut_end const first = { 0, 0 }, end = { list.group_count, 0 };

		render_particles_build(&list, &first, &end, NULL);
		render_particles_shaders(&list);
	}
	profile_exit(render_particles_section);
	return;
}

/* ---------- private code */
