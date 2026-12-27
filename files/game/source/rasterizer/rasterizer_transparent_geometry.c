/*
RASTERIZER_TRANSPARENT_GEOMETRY.C

symbols in this file:
00173AB0 00a0:
	_rasterizer_transparent_geometry_initialize (0000)
00173B50 0030:
	_rasterizer_transparent_geometry_begin (0000)
00173B80 0030:
	_rasterizer_transparent_geometry_new_group (0000)
00173BB0 0030:
	_rasterizer_transparent_geometry_new_group2 (0000)
00173BE0 0020:
	_rasterizer_transparent_geometry_get_groups2 (0000)
00173C00 00a0:
	_rasterizer_transparent_geometry_next_group (0000)
00173CA0 0010:
	_rasterizer_transparent_geometry_get_groups (0000)
00173CB0 0050:
	_rasterizer_transparent_geometry_get_group_from_presorted_index (0000)
00173D00 00c0:
	_rasterizer_transparent_geometry_get_group_presorted_index (0000)
00173DC0 0040:
	_rasterizer_transparent_geometry_get_group_pending_status (0000)
00173E00 0060:
	_rasterizer_transparent_geometry_set_group_pending_status (0000)
00173E60 0070:
	_rasterizer_transparent_geometry_get_primary_vertex_type (0000)
00173ED0 0010:
	_rasterizer_transparent_geometry_end (0000)
00173EE0 0080:
	_rasterizer_transparent_geometry_dispose (0000)
00173F60 0010:
	_rasterizer_transparent_geometry_stop (0000)
00173F70 0030:
	_rasterizer_sort_internal (0000)
00173FA0 0180:
	_group_sorted_indices_cmpfn (0000)
00174120 00b0:
	_rasterizer_sort_external (0000)
001741D0 01e0:
	_rasterizer_transparent_geometry_draw (0000)
0029F19C 0039:
	??_C@_0DJ@FPHMGBGH@?$CD?$CD?$CD?5ERROR?5failed?5to?5allocate?5tra@ (0000)
0029F1D8 003c:
	??_C@_0DM@PHFAKDJD@c?3?2halo?2SOURCE?2rasterizer?2raster@ (0000)
0029F214 001b:
	??_C@_0BL@MKAECLFF@next_group_sorted_index?$DO?$DN0?$AA@ (0000)
0029F230 004f:
	??_C@_0EP@FBJFLNLL@group?9?$DOsorted_index?$DO?$DN0?5?$CG?$CG?5group?9@ (0000)
0029F280 0053:
	??_C@_0FD@BILDLJMA@group_presorted_index?$DO?$DN0?5?$CG?$CG?5grou@ (0000)
0029F2D8 006f:
	??_C@_0GP@EGPBNBIE@?$CI?$CIunsigned?5long?$CJgroup?9?$CIunsigned?5@ (0000)
0029F348 0035:
	??_C@_0DF@OBMEADDC@?$CD?$CD?$CD?5ERROR?5transparent?5geometry?5g@ (0000)
0029F380 0057:
	??_C@_0FH@DJGEIAGF@group_index2?5?$CG?$CG?5?$CI?$CKgroup_index2?$CJ?$DO@ (0000)
0029F3D8 0057:
	??_C@_0FH@MLHLDOCN@group_index1?5?$CG?$CG?5?$CI?$CKgroup_index1?$CJ?$DO@ (0000)
0029F430 0013:
	??_C@_0BD@KIEBCHPI@?$CBfirst_person_flag?$AA@ (0000)
0029F444 0007:
	??_C@_06OGEFEFJ@?$CBwater?$AA@ (0000)
004B8AD8 0002:
	_transparent_geometry_group_index (0000)
004B8ADC 0030:
	_transparent_geometry_group_pending_flags (0000)
004B8B0C 0004:
	_transparent_geometry_groups (0000)
004B8B10 0004:
	_transparent_geometry_groups2 (0000)
004B8B14 0004:
	_transparent_geometry_group_count (0000)
004B8B18 0004:
	_transparent_geometry_group_count2 (0000)
004B8B1C 0004:
	_transparent_geometry_group_sorted_indices (0000)
004B8B20 0002:
	_transparent_geometry_next_group_sorted_index (0000)
*/

/* ---------- headers */

#include "cseries.h"
#include "cseries/errors.h"
#include "rasterizer.h"
#include "rasterizer_console_vars.h"
#include "rasterizer_geometry.h"
#include "rasterizer_transparent_geometry.h"
#include "rasterizer/xbox/rasterizer_xbox_internal.h"
#include "rasterizer/xbox/rasterizer_xbox_state.h"
#include "shaders/shader_definitions.h"
#include "shaders/shaders.h"
#include "cache/cache_files.h" /* Halo 360 FPS: (the timed groups' names) */
#include "drawing/view_fov.h" /* port: game/source/drawing/view_fov.c */
#include "drawing/draw_mt_particles.h" /* Halo 360 FPS: game/source/drawing/draw_mt_particles.c (HALO_XENON_DRAW_MT_PARTICLES) */
#include "drawing/draw_mt_particle_chunks.h" /* Halo 360 FPS: game/source/drawing/draw_mt_particle_chunks.c (HALO_XENON_JOBS) */
#include "drawing/draw_parts.h" /* Halo 360 FPS: game/source/drawing/draw_parts.c */
#include "drawing/film_bounds.h" /* Halo 360 FPS: game/source/drawing/film_bounds.c */
#include <stdlib.h> /* (Halo 360 FPS: the staging's malloc) */

/* ---------- constants */

enum
{
	_shader_type_transparent_water = 7,
	_rasterizer_geometry_first_person_bit = 7,
	_rasterizer_target_render_primary = 0,
};

/* ---------- macros */

/* ---------- structures */

/* January's assert strings name this type and its sorted_index field, and pin
the stride: the group array is walked with a 0xA0 element size. */
struct transparent_geometry_group
{
	unsigned long geometry_flags;
	long object_index;
	long source_object_index;
	struct shader *shader;
	byte opaque10[0x44];
	long dynamic_vertex_buffer_index;
	struct vertex_buffer const *vertex_buffer;
	byte opaque5c[0x14];
	real z_sort;
	byte opaque74[0x1C];
	long sorted_index;
	byte opaque94[9];
	boolean cortana_hack;
	byte opaque9e[2];
};

typedef char transparent_geometry_group_size_assert[
	sizeof(struct transparent_geometry_group) == 0xA0 ? 1 : -1];
typedef char transparent_geometry_group_geometry_flags_offset_assert[
	offsetof(struct transparent_geometry_group, geometry_flags) == 0x0 ? 1 : -1];
typedef char transparent_geometry_group_object_index_offset_assert[
	offsetof(struct transparent_geometry_group, object_index) == 0x4 ? 1 : -1];
typedef char transparent_geometry_group_source_object_index_offset_assert[
	offsetof(struct transparent_geometry_group, source_object_index) == 0x8 ? 1 : -1];
typedef char transparent_geometry_group_shader_offset_assert[
	offsetof(struct transparent_geometry_group, shader) == 0xC ? 1 : -1];
typedef char transparent_geometry_group_dynamic_vertex_buffer_index_offset_assert[
	offsetof(struct transparent_geometry_group, dynamic_vertex_buffer_index) == 0x54 ? 1 : -1];
typedef char transparent_geometry_group_vertex_buffer_offset_assert[
	offsetof(struct transparent_geometry_group, vertex_buffer) == 0x58 ? 1 : -1];
typedef char transparent_geometry_group_z_sort_offset_assert[
	offsetof(struct transparent_geometry_group, z_sort) == 0x70 ? 1 : -1];
typedef char transparent_geometry_group_sorted_index_offset_assert[
	offsetof(struct transparent_geometry_group, sorted_index) == 0x90 ? 1 : -1];
typedef char transparent_geometry_group_cortana_hack_offset_assert[
	offsetof(struct transparent_geometry_group, cortana_hack) == 0x9D ? 1 : -1];

/* ---------- prototypes */
static void rasterizer_sort_external(
	void);

/* ---------- globals */

static short transparent_geometry_group_index = 0;
static unsigned long transparent_geometry_group_pending_flags[
	BIT_VECTOR_SIZE_IN_LONGS(RASTERIZER_MAXIMUM_TRANSPARENT_GEOMETRY_GROUPS)] = { 0 };
static struct transparent_geometry_group *transparent_geometry_groups = NULL;
static struct transparent_geometry_group *transparent_geometry_groups2 = NULL;
static long transparent_geometry_group_count = 0;
static long transparent_geometry_group_count2 = 0;
static short *transparent_geometry_group_sorted_indices = NULL;
static short transparent_geometry_next_group_sorted_index = 0;
/* Halo 360 FPS: where each group stands in the order one thread would have made them in (draw_parts.h): several threads make them, and which of them is
first differs from picture to picture. By it, groups at the same distance keep one order (rasterizer_sort_external) */
static unsigned long transparent_geometry_group_made[RASTERIZER_MAXIMUM_TRANSPARENT_GEOMETRY_GROUPS];
/* Halo 360 FPS: since the last line of the log: the most of them in a picture, and those there was no place for, which are not drawn */
static long transparent_geometry_groups_most;
static unsigned long transparent_geometry_groups_left_out;


/* ---------- public code */

boolean rasterizer_transparent_geometry_initialize(
	void)
{
	boolean success = TRUE;

	transparent_geometry_groups = debug_malloc(
		RASTERIZER_MAXIMUM_TRANSPARENT_GEOMETRY_GROUPS * sizeof(struct transparent_geometry_group),
		FALSE, "c:\\halo\\SOURCE\\rasterizer\\rasterizer_transparent_geometry.c", 0x29);
	transparent_geometry_group_sorted_indices = debug_malloc(
		RASTERIZER_MAXIMUM_TRANSPARENT_GEOMETRY_GROUPS * sizeof(short),
		FALSE, "c:\\halo\\SOURCE\\rasterizer\\rasterizer_transparent_geometry.c", 0x2B);
	transparent_geometry_groups2 = debug_malloc(
		RASTERIZER_MAXIMUM_TRANSPARENT_GEOMETRY_GROUPS2 * sizeof(struct transparent_geometry_group),
		FALSE, "c:\\halo\\SOURCE\\rasterizer\\rasterizer_transparent_geometry.c", 0x2E);

	transparent_geometry_group_count2 = 0;
	transparent_geometry_group_count = 0;

	if (!transparent_geometry_groups ||
		!transparent_geometry_group_sorted_indices ||
		!transparent_geometry_groups2)
	{
		error(_error_silent, "### ERROR failed to allocate transparent geometry buffer");
		success = FALSE;
	}

	success = success && rasterizer_transparent_geometry_initialize_aux_buffer();

	return success;
}

void rasterizer_transparent_geometry_begin(
	void)
{
	rasterizer_transparent_geometry_forget_models(transparent_geometry_group_count); /* port (Halo 360 FPS) */
	if (transparent_geometry_group_count > transparent_geometry_groups_most) /* port (Halo 360 FPS) */
		transparent_geometry_groups_most = transparent_geometry_group_count;
	transparent_geometry_group_count = 0;
	transparent_geometry_next_group_sorted_index = 0;
	memset(transparent_geometry_group_pending_flags, 0,
		sizeof(transparent_geometry_group_pending_flags));
	transparent_geometry_group_count2 = 0;

	return;
}

void rasterizer_transparent_geometry_end(
	void)
{
	return;
}

short rasterizer_transparent_geometry_get_primary_vertex_type(
	struct transparent_geometry_group const *group)
{
	short vertex_type = NONE;

	match_assert("c:\\halo\\SOURCE\\rasterizer\\rasterizer_transparent_geometry.c", 0xF4, group);

	if (group->vertex_buffer)
	{
		vertex_type = group->vertex_buffer->type;
	}
	else if (group->dynamic_vertex_buffer_index!=NONE)
	{
		vertex_type = rasterizer_dynamic_vertices_get_type(group->dynamic_vertex_buffer_index);
	}
	else
	{
		error(_error_silent, "### ERROR transparent geometry group has no vertices");
	}

	return vertex_type;
}

void rasterizer_transparent_geometry_set_group_pending_status(
	struct transparent_geometry_group const *group,
	boolean pending)
{
	short group_presorted_index = rasterizer_transparent_geometry_get_group_presorted_index(group);

	if (group_presorted_index!=NONE)
		BIT_VECTOR_SET_FLAG(transparent_geometry_group_pending_flags, group_presorted_index, !pending);

	return;
}

boolean rasterizer_transparent_geometry_get_group_pending_status(
	struct transparent_geometry_group const *group)
{
	short group_presorted_index = rasterizer_transparent_geometry_get_group_presorted_index(group);
	boolean pending = TRUE;

	if (group_presorted_index!=NONE)
		pending = !BIT_VECTOR_TEST_FLAG(transparent_geometry_group_pending_flags, group_presorted_index);

	return pending;
}

short rasterizer_transparent_geometry_get_group_presorted_index(
	struct transparent_geometry_group const *group)
{
	short group_presorted_index = NONE;

	if (group>=transparent_geometry_groups &&
		group<transparent_geometry_groups+transparent_geometry_group_count)
	{
		group_presorted_index = (short)(group-transparent_geometry_groups);

		match_assert("c:\\halo\\SOURCE\\rasterizer\\rasterizer_transparent_geometry.c", 0xCB,
			group_presorted_index>=0 && group_presorted_index<transparent_geometry_group_count);
		match_assert("c:\\halo\\SOURCE\\rasterizer\\rasterizer_transparent_geometry.c", 0xCC,
			((unsigned long)group-(unsigned long)transparent_geometry_groups)%sizeof(struct transparent_geometry_group)==0);
	}

	return group_presorted_index;
}

void *rasterizer_transparent_geometry_get_group_from_presorted_index(
	short group_presorted_index)
{
	match_assert("c:\\halo\\SOURCE\\rasterizer\\rasterizer_transparent_geometry.c", 0xBC,
		group_presorted_index>=0 && group_presorted_index<transparent_geometry_group_count);

	return (byte *)transparent_geometry_groups + group_presorted_index*0xA0;
}

void *rasterizer_transparent_geometry_get_groups2(
	short *group_count)
{
	if (group_count)
		*group_count = (short)transparent_geometry_group_count2;

	return transparent_geometry_groups2;
}

struct transparent_geometry_group *rasterizer_transparent_geometry_next_group(
	struct transparent_geometry_group const *group)
{
	short next_group_sorted_index;
	short group_sorted_index;
	struct transparent_geometry_group *next_group = (struct transparent_geometry_group *)group;

	if (group)
	{
		group_sorted_index = (short)group->sorted_index;
		next_group_sorted_index = (short)(group_sorted_index + 1);

		match_assert("c:\\halo\\SOURCE\\rasterizer\\rasterizer_transparent_geometry.c", 0x89,
			group->sorted_index>=0 && group->sorted_index<transparent_geometry_group_count);

		if (next_group_sorted_index<transparent_geometry_group_count)
		{
			match_assert("c:\\halo\\SOURCE\\rasterizer\\rasterizer_transparent_geometry.c", 0x8D,
				next_group_sorted_index>=0);

			next_group = transparent_geometry_groups +
				transparent_geometry_group_sorted_indices[next_group_sorted_index];
		}
		else
		{
			next_group = NULL;
		}
	}

	return next_group;
}

void *rasterizer_transparent_geometry_get_groups(
	void)
{
	return transparent_geometry_groups;
}

/* Halo 360 FPS job system (game/source/drawing/draw_mt_particle_chunks.c): the particles' chunks stage their groups by
slot (each slot written by one chunk at a time), from one pool shared by all (a place taken with one atomic add), and
the game's thread adds them at the join slot by slot, each slot's in the order made: the pass's order. */
#define STAGED_SLOTS 16
/* (on the heap, made by the game's thread before the first chunk's job: the console's program has little room left) */
static struct transparent_geometry_group *staged_groups;
static long *staged_next;

boolean rasterizer_transparent_geometry_staging_ready(
	void)
{
	if (!staged_groups)
		staged_groups = malloc(sizeof(*staged_groups) * RASTERIZER_MAXIMUM_TRANSPARENT_GEOMETRY_GROUPS);
	if (!staged_next)
		staged_next = malloc(sizeof(*staged_next) * RASTERIZER_MAXIMUM_TRANSPARENT_GEOMETRY_GROUPS);
	return staged_groups && staged_next;
}
static long staged_used, staged_past_room;
static struct { long first, last, count; } staged_slots[STAGED_SLOTS];   /* (first and last valid when count) */

struct transparent_geometry_group *rasterizer_transparent_geometry_staged_group(
	int slot)
{
	long index;

	if (slot < 0 || slot >= STAGED_SLOTS || !staged_groups)
		return NULL;
	index = __atomic_fetch_add(&staged_used, 1, __ATOMIC_RELAXED);
	if (index >= RASTERIZER_MAXIMUM_TRANSPARENT_GEOMETRY_GROUPS)
	{
		__atomic_add_fetch(&staged_past_room, 1, __ATOMIC_RELAXED);
		return NULL;
	}
	staged_next[index] = NONE;
	if (!staged_slots[slot].count++)
		staged_slots[slot].first = index;
	else
		staged_next[staged_slots[slot].last] = index;
	staged_slots[slot].last = index;
	staged_groups[index].sorted_index = NONE;
	return staged_groups + index;
}

/* (the last group a slot was given, NULL when none; and how many it has) */
struct transparent_geometry_group *rasterizer_transparent_geometry_staged_last(
	int slot,
	long *count)
{
	*count = slot >= 0 && slot < STAGED_SLOTS ? staged_slots[slot].count : 0;

	return *count ? staged_groups + staged_slots[slot].last : NULL;
}

long rasterizer_transparent_geometry_staged_join(
	int slots,
	boolean keep,
	long *dropped)
{
	long added = 0;
	int slot;

	*dropped = staged_past_room;
	for (slot = 0; slot < slots && slot < STAGED_SLOTS; slot++)
	{
		long index;

		for (index = staged_slots[slot].count ? staged_slots[slot].first : NONE; keep && index != NONE;
			index = staged_next[index])
		{
			if (transparent_geometry_group_count < RASTERIZER_MAXIMUM_TRANSPARENT_GEOMETRY_GROUPS)
			{
				struct transparent_geometry_group *group = transparent_geometry_groups + transparent_geometry_group_count;

				*group = staged_groups[index];
				group->sorted_index = transparent_geometry_group_count;
				transparent_geometry_group_made[transparent_geometry_group_count] = draw_parts_order();
				transparent_geometry_group_count++;
				added++;
			}
			else
			{
				(*dropped)++;
			}
		}
		staged_slots[slot].count = 0;
	}
	staged_used = 0;
	staged_past_room = 0;
	if (keep)
		__sync_fetch_and_add(&transparent_geometry_groups_left_out, (unsigned long)*dropped);
	return added;
}

/* (Halo 360 FPS job system's check: the queue's groups from first up to end, hashed by what the drawing made of them:
the flags, the objects, the depth the sort uses (from the vertices' centre) and the shader's place in the tags. The
rest holds addresses in the dynamic buffers and the heap, which vary run to run on the Mac (the whole group hashed
differed between two runs of the pass in its place, 32 of 32 ticks, 2026-12-16)) */
long rasterizer_transparent_geometry_count(
	void)
{
	return transparent_geometry_group_count;
}

static unsigned long hash_bytes(unsigned long hash, const void *data, unsigned long size)
{
	unsigned char const *bytes = data;
	unsigned long k;

	for (k = 0; k < size; k++)
		hash = (hash ^ bytes[k]) * 16777619ul;
	return hash;
}

unsigned long rasterizer_transparent_geometry_hash(
	long first,
	long end)
{
	unsigned long hash = 2166136261ul;
	long index;

	for (index = first; index < end && index < transparent_geometry_group_count; index++)
	{
		struct transparent_geometry_group const *group = &transparent_geometry_groups[index];

		hash = hash_bytes(hash, &group->geometry_flags, sizeof(group->geometry_flags));
		hash = hash_bytes(hash, &group->object_index, sizeof(group->object_index));
		hash = hash_bytes(hash, &group->source_object_index, sizeof(group->source_object_index));
		hash = hash_bytes(hash, &group->z_sort, sizeof(group->z_sort));
		hash = hash_bytes(hash, &group->cortana_hack, sizeof(group->cortana_hack));
	}
	return hash & 0xFFFFFFFFul;
}

struct transparent_geometry_group *rasterizer_transparent_geometry_new_group(
	void)
{
	struct transparent_geometry_group *group = NULL;
	long group_index;

	if (draw_mt_chunks_current())
		return rasterizer_transparent_geometry_staged_group(draw_mt_chunks_stage_slot(draw_mt_chunks_current()));
	/* (Halo 360 FPS: parts of the frame are recorded by several threads, draw_parts.h: a place each; an object's groups stay
	in their order, which is what links them) */
	if (draw_part_again())
		return NULL;                  /* (its groups are in the queue from the first time) */
	group_index = __sync_fetch_and_add(&transparent_geometry_group_count, 1);

	if (group_index<RASTERIZER_MAXIMUM_TRANSPARENT_GEOMETRY_GROUPS)
	{
		group = transparent_geometry_groups + group_index;
		group->sorted_index = group_index;
		transparent_geometry_group_made[group_index] = draw_parts_order();
	}
	else
	{
		__sync_fetch_and_sub(&transparent_geometry_group_count, 1);
		__sync_fetch_and_add(&transparent_geometry_groups_left_out, 1);
	}

	return group;
}

/* Halo 360 FPS: (for the log's line, on the game's thread; both begin anew) */
void rasterizer_transparent_geometry_use(
	long *most,
	unsigned long *left_out)
{
	*most = transparent_geometry_groups_most;
	*left_out = __sync_lock_test_and_set(&transparent_geometry_groups_left_out, 0);
	transparent_geometry_groups_most = 0;
}

struct transparent_geometry_group *rasterizer_transparent_geometry_new_group2(
	void)
{
	struct transparent_geometry_group *group = NULL;
	long group_index;

	if (draw_part_again())
		return NULL;                  /* Halo 360 FPS: (as above) */
	group_index = __sync_fetch_and_add(&transparent_geometry_group_count2, 1);

	if (group_index<RASTERIZER_MAXIMUM_TRANSPARENT_GEOMETRY_GROUPS2)
	{
		group = transparent_geometry_groups2 + group_index;
		group->sorted_index = group_index;
	}
	else
	{
		__sync_fetch_and_sub(&transparent_geometry_group_count2, 1);
	}

	return group;
}

void rasterizer_transparent_geometry_stop(
	void)
{
	rasterizer_set_stencil_mode(0);

	return;
}

void rasterizer_transparent_geometry_dispose(
	void)
{
	rasterizer_transparent_geometry_dispose_aux_buffer();

	if (transparent_geometry_groups)
		debug_free(transparent_geometry_groups,
			"c:\\halo\\SOURCE\\rasterizer\\rasterizer_transparent_geometry.c", 0x111);
	transparent_geometry_groups = NULL;

	if (transparent_geometry_group_sorted_indices)
		debug_free(transparent_geometry_group_sorted_indices,
			"c:\\halo\\SOURCE\\rasterizer\\rasterizer_transparent_geometry.c", 0x114);
	transparent_geometry_group_sorted_indices = NULL;

	if (transparent_geometry_groups2)
		debug_free(transparent_geometry_groups2,
			"c:\\halo\\SOURCE\\rasterizer\\rasterizer_transparent_geometry.c", 0x118);
	transparent_geometry_groups2 = NULL;

	transparent_geometry_group_count2 = 0;
	transparent_geometry_group_count = 0;

	return;
}

/* ---------- private code */

static void rasterizer_sort_internal(
	struct transparent_geometry_group *group)
{
	match_assert(
		"c:\\halo\\SOURCE\\rasterizer\\rasterizer_transparent_geometry.c",
		0x192,
		group);

	return;
}

static int __cdecl group_sorted_indices_cmpfn(
	void const *group_index1_pointer,
	void const *group_index2_pointer)
{
	short const *group_index1 = group_index1_pointer;
	short const *group_index2 = group_index2_pointer;
	struct transparent_geometry_group *group1;
	struct transparent_geometry_group *group2;
	long comparison = 0;

	match_assert(
		"c:\\halo\\SOURCE\\rasterizer\\rasterizer_transparent_geometry.c",
		0x1AA,
		group_index1 && (*group_index1)>=0 && (*group_index1)<transparent_geometry_group_count);
	match_assert(
		"c:\\halo\\SOURCE\\rasterizer\\rasterizer_transparent_geometry.c",
		0x1AB,
		group_index2 && (*group_index2)>=0 && (*group_index2)<transparent_geometry_group_count);

	group1 = transparent_geometry_groups + *group_index1;
	group2 = transparent_geometry_groups + *group_index2;

	if (shader_is_water_decal(group1->shader))
	{
		comparison = -1;
		goto cortana_tiebreak;
	}
	if (shader_is_water_decal(group2->shader))
	{
		comparison = 1;
		goto cortana_tiebreak;
	}

	if (!group1->shader || group1->shader->base.type!=_shader_type_transparent_water)
	{
		if (group2->shader && group2->shader->base.type==_shader_type_transparent_water)
		{
			comparison = 1;
			goto cortana_tiebreak;
		}

		if ((group1->geometry_flags & FLAG(_rasterizer_geometry_first_person_bit)) &&
			!(group2->geometry_flags & FLAG(_rasterizer_geometry_first_person_bit)))
		{
			comparison = 1;
			goto cortana_tiebreak;
		}

		if (!(group2->geometry_flags & FLAG(_rasterizer_geometry_first_person_bit)) ||
			(group1->geometry_flags & FLAG(_rasterizer_geometry_first_person_bit)))
		{
			if (group1->z_sort>group2->z_sort)
			{
				comparison = 1;
				goto cortana_tiebreak;
			}
			if (!(group1->z_sort<group2->z_sort))
			{
				if (group1->source_object_index>group2->source_object_index)
				{
					comparison = 1;
					goto cortana_tiebreak;
				}
				if (group1->source_object_index>=group2->source_object_index)
				{
					goto cortana_tiebreak;
				}
			}
		}
	}
	comparison = -1;

	cortana_tiebreak:
	if (group1->cortana_hack && !group2->cortana_hack)
	{
		return 1;
	}
	if (group2->cortana_hack && !group1->cortana_hack)
	{
		return -1;
	}

	return comparison;
}

/* Halo 360 FPS: (as they were made, a thread's own in the order of their places) */
static int __cdecl group_made_cmpfn(
	void const *group_index1_pointer,
	void const *group_index2_pointer)
{
	unsigned long const made1 = transparent_geometry_group_made[*(short const *)group_index1_pointer];
	unsigned long const made2 = transparent_geometry_group_made[*(short const *)group_index2_pointer];

	return made1<made2 ? -1 : made1>made2;
}

static void rasterizer_sort_external(
	void)
{
	short group_index;

	for (group_index = 0; group_index<transparent_geometry_group_count; group_index++)
	{
		rasterizer_sort_internal(transparent_geometry_groups + group_index);
		transparent_geometry_group_sorted_indices[group_index] = group_index;
	}

	/* Halo 360 FPS: in the order one thread would have made them first; those at the same distance then keep it (the console's own qsort, xenon_sort.c, is
	one that does, as the PC's is). Two sheets of glass lying alike changed places for one picture in 57, at the bridges of Two Betrayals */
	qsort(
		transparent_geometry_group_sorted_indices,
		transparent_geometry_group_count,
		sizeof(*transparent_geometry_group_sorted_indices),
		group_made_cmpfn);
	qsort(
		transparent_geometry_group_sorted_indices,
		transparent_geometry_group_count,
		sizeof(*transparent_geometry_group_sorted_indices),
		group_sorted_indices_cmpfn);

	/* port: move model packets next to their glass surface, leaving other
	   packets on their original side of every surface. */
	rasterizer_transparent_geometry_order_models(
		transparent_geometry_group_sorted_indices, transparent_geometry_group_count);

	for (group_index = 0; group_index<transparent_geometry_group_count; group_index++)
	{
		transparent_geometry_groups[transparent_geometry_group_sorted_indices[group_index]].sorted_index = group_index;
	}

	return;
}

/* before a group is drawn: the first of the first person's changes the projection, and the rest are its own */
static void transparent_geometry_group_prepare(
	struct transparent_geometry_group const *group,
	boolean water,
	boolean *first_person_flag)
{
	if (TEST_FLAG(group->geometry_flags, _rasterizer_geometry_first_person_bit))
	{
		match_assert(
			"c:\\halo\\SOURCE\\rasterizer\\rasterizer_transparent_geometry.c",
			0x154,
			!water);
		match_assert(
			"c:\\halo\\SOURCE\\rasterizer\\rasterizer_transparent_geometry.c",
			0x155,
			global_window_parameters.rasterizer_target==_rasterizer_target_render_primary);
		if (!*first_person_flag)
		{
			/* port: the first-person weapon's projection (view_fov.c) */
			viewmodel_projection_begin();
			rasterizer_set_stencil_mode(0);
			rasterizer_set_frustum_z(
				rasterizer_globals.first_person_weapon_near_clip_distance,
				rasterizer_globals.first_person_weapon_far_clip_distance);
			*first_person_flag = TRUE;
		}
	}
	else
	{
		match_assert(
			"c:\\halo\\SOURCE\\rasterizer\\rasterizer_transparent_geometry.c",
			0x163,
			!*first_person_flag);
	}

	return;
}

/* Halo 360 FPS draw-parts (game/source/drawing/draw_parts.h): what a group took to draw, by what it is: a custom draw (the
glows of plasma, tens of sprites each) or a shader's. Added up by the slices of a window, and the next one's cut by it */
enum
{
	_transparent_cost_shader = 0,
	_transparent_cost_custom,
	NUMBER_OF_TRANSPARENT_COSTS
};
static struct
{
	unsigned long ns[NUMBER_OF_TRANSPARENT_COSTS], groups[NUMBER_OF_TRANSPARENT_COSTS];
} transparent_costs;

#ifdef HALO_XENON
/* (HALO_XENON_PASS_TIMES=2, a measurement switch) the GPU's time on each group goes to the log under its shader's name */
static void transparent_geometry_group_timed(
	struct transparent_geometry_group const *group)
{
	static struct { void const *shader; char const *name; } known[256];
	static volatile long known_count;
	long index, count = known_count;

	if (!group->shader)
	{
		xenon_d3d_pass("(a widget's own drawing)");
		return;
	}
	for (index = 0; index < count && known[index].shader != group->shader; index++)
		;
	if (index == count)
	{
		struct tag_iterator iterator;
		long tag_index;
		char const *name = "(a shader without a name)", *nearest = NULL;

		/* (a particle's shader lies inside the particle's own tag: the tag that begins last before it) */
		tag_iterator_new(&iterator, NONE);
		while ((tag_index = tag_iterator_next(&iterator)) != NONE)
		{
			char const *begins = (char const *)tag_get(tag_get_group_tag(tag_index), tag_index);

			if (begins && begins <= (char const *)group->shader && (!nearest || begins > nearest))
			{
				char const *path = tag_get_name(tag_index), *last = strrchr(path, '\\');

				nearest = begins;
				name = last ? last + 1 : path;
			}
		}
		/* (two threads at once: one name in two places, or one lost and looked for again) */
		if (count < 256)
		{
			known[count].name = name;
			__sync_synchronize();
			known[count].shader = group->shader;
			known_count = count + 1;
		}
		xenon_d3d_pass(name);
		return;
	}
	xenon_d3d_pass(known[index].name);

	return;
}
#endif

/* groups first to first + count - 1 of the sorted queue, on whichever thread */
static void transparent_geometry_draw_slice(
	long first,
	long count)
{
	unsigned long ns[NUMBER_OF_TRANSPARENT_COSTS] = {0}, groups[NUMBER_OF_TRANSPARENT_COSTS] = {0};
	unsigned long before = draw_parts_now_ns();
	boolean first_person_flag = FALSE;
	long index;

	rasterizer_transparent_geometry_groups_begin();
	for (index = first; index < first + count; index++)
	{
		struct transparent_geometry_group *group =
			transparent_geometry_groups + transparent_geometry_group_sorted_indices[index];
		short cost = group->shader ? _transparent_cost_shader : _transparent_cost_custom;
		unsigned long now;

		transparent_geometry_group_prepare(group, FALSE, &first_person_flag);
#ifdef HALO_XENON
		if (xenon_d3d_pass_level() > 1)
			transparent_geometry_group_timed(group);
#endif
		rasterizer_transparent_geometry_group_draw(group, FALSE);
		now = draw_parts_now_ns();
		ns[cost] += now - before;
		groups[cost]++;
		before = now;
	}
	rasterizer_transparent_geometry_groups_end();
	if (first_person_flag)
	{
		viewmodel_projection_end();
		rasterizer_set_frustum_z(0.0f, 0.0f);
	}
	for (index = 0; index < NUMBER_OF_TRANSPARENT_COSTS; index++)
	{
		__sync_fetch_and_add(&transparent_costs.ns[index], ns[index]);
		__sync_fetch_and_add(&transparent_costs.groups[index], groups[index]);
	}

	return;
}

/* (a slice's items are counted from the first group after the water) */
static long transparent_geometry_slices_first;

static void transparent_geometry_draw_left(
	long first,
	long count)
{
	film_bounds_begin(); /* (no group here reads the picture: game/source/drawing/film_bounds.h) */
	transparent_geometry_draw_slice(transparent_geometry_slices_first + first, count);
	film_bounds_end();

	return;
}

/* what is left of the sorted queue after the water, in slices of about the same time, for the caller to hand out: they go where
draw_parts_place(_draw_part_transparent) is called, in place of rasterizer_transparent_geometry_draw(FALSE). None with
active camouflage among them: it reads the screen as it is after the groups before it, once for all the groups of an
object, so the whole is drawn in its place by one thread */
void rasterizer_transparent_geometry_add_parts(
	void)
{
	static unsigned int mean_ns[NUMBER_OF_TRANSPARENT_COSTS] = {5000, 20000};   /* (until the first are measured) */
	static unsigned int costs[RASTERIZER_MAXIMUM_TRANSPARENT_GEOMETRY_GROUPS];
	long index, count = transparent_geometry_group_count - transparent_geometry_group_index;

	for (index = 0; index < NUMBER_OF_TRANSPARENT_COSTS; index++)
	{
		if (transparent_costs.groups[index])
			mean_ns[index] = (3 * mean_ns[index] + transparent_costs.ns[index] / transparent_costs.groups[index]) / 4;
		transparent_costs.ns[index] = transparent_costs.groups[index] = 0;
	}
	for (index = 0; index < count; index++)
	{
		struct transparent_geometry_group const *group = transparent_geometry_groups +
			transparent_geometry_group_sorted_indices[transparent_geometry_group_index + index];

		if (rasterizer_transparent_geometry_group_reads_screen(group))
			return;
		costs[index] = mean_ns[group->shader ? _transparent_cost_shader : _transparent_cost_custom];
	}
	if (count > 0)
	{
		transparent_geometry_slices_first = transparent_geometry_group_index;
		draw_parts_cut(_draw_part_transparent, transparent_geometry_draw_left, costs, count);
	}

	return;
}

void rasterizer_transparent_geometry_draw(
	boolean water)
{
	long profile = water
		? _rasterizer_profile_water
		: _rasterizer_profile_queued_transparents;

	rasterizer_profile_begin((short)profile);
	if (transparent_geometry_group_count > 0)
	{
		boolean first_person_flag = FALSE;

		if (water)
		{
			rasterizer_sort_external();
			transparent_geometry_group_index = 0;
			if (global_window_parameters.window_index != NONE)
			{
				rasterizer_debug_options.transparent_pixel_counter_active = TRUE;
			}
		}

		rasterizer_transparent_geometry_groups_begin();
		rasterizer_debug_options.transparent_pixel_counter_active = FALSE;
		while (transparent_geometry_group_index < transparent_geometry_group_count)
		{
			struct transparent_geometry_group *group =
				transparent_geometry_groups +
				transparent_geometry_group_sorted_indices[
					transparent_geometry_group_index];

			if (water)
			{
				struct shader *shader = group->shader;

				if (!shader ||
					(shader->base.type != _shader_type_transparent_water &&
						!shader_is_water_decal(shader)))
				{
					break;
				}
			}

			transparent_geometry_group_prepare(group, water, &first_person_flag);
			rasterizer_transparent_geometry_group_draw(group, FALSE);
			transparent_geometry_group_index++;
		}

		if (!water && global_window_parameters.window_index != NONE)
		{
			rasterizer_debug_options.transparent_pixel_counter_active = TRUE;
		}
		rasterizer_transparent_geometry_groups_end();
		rasterizer_debug_options.transparent_pixel_counter_active = FALSE;
		if (first_person_flag)
		{
			viewmodel_projection_end();	/* port: (view_fov.c) */
			rasterizer_set_frustum_z(0.0f, 0.0f);
		}
	}
	rasterizer_profile_end((short)profile);

	return;
}
