/*
DRAW_BLOCKS_CULLING.C

Halo 360 FPS draw-blocks (2026-12-18), HALO_XENON_DRAW_BLOCKS bit 0x2 (draw_blocks.h): the structure's surface culling
(structure_culling_traverse) as blocks of the frame's graph, in place of draw_mt_culling.c's job on the helper thread
(the same inputs and output, the same places). The blocks read the camera, the frustum, the rendered clusters (the
portal walk's, done before they are handed out) and the map; each writes only its own bits, put together in
render.environment_surface_* at the join, whose readers all come after (structure_render.c,
structure_visibility_build_surfaces). Between the hand-out and the join the game's thread runs the passes begin ..
objects, which change none of their inputs (draw-mt's checks).

One block until 2026-12-21, then as many as the time the last ones took is worth (the visible clusters' buckets in even
shares, structure_culling_walk_buckets): in a frame without a step the game's thread stood 1.4 ms at that one block, since
such a frame has nothing else to do before it. A surface seen by two blocks counts once: the bits are put together, then
counted. The walk by one thread stops at MAXIMUM_RENDERED_ENVIRONMENT_SURFACES, the nearest clusters first; when the
blocks' surfaces come to as many, that walk is made instead.

(2026-12-22) The camera early's walk (camera_early.c) is followed by such blocks too: until then its one block did all the
culling, 2 ms of the 3 the game's thread waited for in a heavy step of Two Betrayals. How many they are is said before the walk,
from the last window's buckets; each one's share is set when the walk is done; what they saw is put together at the join.

Check (bit 0x100): at the join the walk is done again here and compared; a difference is a FAULT line. The planted
miss (0x200) hands the block out at the window's start, before the portal walk: it then culls against the clusters
of the window before, which the check must name.
*/
#include <string.h>

void platform_log(char const *format, ...);

#include "cseries/cseries.h"
#include "cseries/errors.h"
#include "cseries/profile.h"
#include "render/render.h"
#include "structures/structure_bsp_definitions.h"
#include "scenario/scenario.h"
#include "draw_blocks.h"
#include "scheduler/job_sched.h"
#include "structure_culling.h"
#include "cull_fast_game.h"

#define JOIN_LIMIT_US 500000
#define CULLING_KIND 9          /* (the scheduler's kinds: tick 3 and 4; its measured time by kind) */

#define FLAG_LONGS BIT_VECTOR_SIZE_IN_LONGS(MAXIMUM_SURFACES_PER_STRUCTURE)
/* a slice's bits, its own lines */
struct slice
{
	unsigned long flags[FLAG_LONGS] __attribute__((aligned(128)));
	long first, end, count;      /* (the buckets, of all the visible clusters'; the surfaces seen of them) */
	unsigned long ns;
};

static struct
{
	struct structure_bsp *structure;
	int group;                   /* handed out, not joined (the frame's group) */
	int planted;                 /* handed out by the plant at the window's start */
	int slice_count;
	int following, followed;     /* the camera early's blocks after its walk, handed out with it; they have their shares */
	long buckets;                /* of the last walk */
	struct structure_culling_walk walk;
	struct sched_block blocks[SCHED_SLOTS];
	struct slice slices[SCHED_SLOTS];
} cb;

static unsigned long check_flags[FLAG_LONGS];
static unsigned long blocks, windows, checked, differ, inline_runs, whole;
static boolean warned_about_limit;

static void culling_block(struct sched_block *block, struct sched_thread *self)
{
	struct slice *slice = &cb.slices[block->first];
	const double began = job_sched_now_us();

	(void)self;
	draw_blocks_block_began(DRAW_BLOCKS_KIND_CULLING);
	memset(slice->flags, 0, BIT_VECTOR_SIZE_IN_BYTES(cb.structure->surfaces.count));
	slice->count = 0;
	structure_culling_walk_buckets(cb.structure, &cb.walk, slice->first, slice->end, slice->flags, &slice->count);
	{
		const double us = job_sched_now_us() - began;

		/* (the console's clock goes round every 86 seconds: across that, nothing) */
		slice->ns = us > 0.0 && us < 1e6 ? (unsigned long)(us * 1000.0) : 0;
	}
}

/* counters the culling shares with the game's thread's other drawing (as draw_mt_culling.c) */
static int shared_counters_on(void)
{
	if (profile_global_enable)
		return 1;
	return 0;
}

/* as many as threads, each worth twenty times what handing it out costs */
static int slices_worth(long buckets)
{
	const float bucket_ns = job_sched_kind_ns(CULLING_KIND);
	int slices = bucket_ns > 0.0f ? (int)((float)buckets * bucket_ns / (float)job_sched_target_ns(job_sched_overhead_ns(), 0)) : 1;

	return slices < 1 ? 1 : slices > job_sched_made() ? job_sched_made() : slices;
}

static void slices_make(struct sched_block *made, int slices, long buckets)
{
	const float bucket_ns = job_sched_kind_ns(CULLING_KIND);
	int index;

	memset(made, 0, sizeof(*made) * (size_t)slices);
	for (index = 0; index < slices; index++)
	{
		cb.slices[index].first = cb.slices[index].end = 0;
		made[index].proc = culling_block;
		made[index].first = index;
		made[index].count = 1;
		made[index].kind = CULLING_KIND;
		made[index].cost_ns = bucket_ns > 0.0f ? (unsigned int)((float)(buckets / slices) * bucket_ns) : 500000u;
	}
}

/* the walk's buckets in even shares */
static void slices_share(int slices)
{
	const long buckets = cb.walk.first_buckets[cb.walk.cluster_count];
	int index;

	for (index = 0; index < slices; index++)
	{
		cb.slices[index].first = buckets * index / slices;
		cb.slices[index].end = buckets * (index + 1) / slices;
	}
	cb.slice_count = slices;
	cb.buckets = buckets;
	blocks += (unsigned long)slices;
	windows++;
}

static int hand_out(struct structure_bsp *structure)
{
	struct sched_graph graph;
	int slices;

	/* (the plant's comes before the portal walk: over the clusters of the window before, the miss the check must name) */
	if (structure_culling_debugging() || !structure_culling_walk_begin(structure, &cb.walk))
		return 0;
	cb.structure = structure;
	slices = slices_worth(cb.walk.first_buckets[cb.walk.cluster_count]);
	slices_make(cb.blocks, slices, cb.walk.first_buckets[cb.walk.cluster_count]);
	slices_share(slices);
	graph.blocks = cb.blocks;
	graph.count = slices;
	job_sched_priorities(&graph);
	cb.group = job_sched_frame_add(&graph, -1);
	if (!cb.group)
	{
		inline_runs++;
		return 0;
	}
	return 1;
}

/* all the slices' bits in one list; how many are set. A word of each is read, they are put together in registers and written
once: list after list into the one that is made, each word waited for what the list before had just written there (57 us of a
picture in Keyes, and 23 for the count) */
static long slices_join(unsigned long *flags, long longs)
{
	const unsigned long *from[SCHED_SLOTS];
	long count = 0, at;
	int index;

	/* (a slice that was not made: the first one once more, which adds nothing) */
	for (index = 0; index < SCHED_SLOTS; index++)
		from[index] = cb.slices[index < cb.slice_count ? index : 0].flags;
#pragma clang loop vectorize(disable)
	for (at = 0; at < longs; at++)
	{
		const unsigned long word = from[0][at] | from[1][at] | from[2][at] | from[3][at] | from[4][at] | from[5][at];

		flags[at] = word;
		if (word)
			count += __builtin_popcountl(word);
	}
	return count;
}
typedef char slices_join_takes_six[SCHED_SLOTS == 6 ? 1 : -1];

/* the slices' bits put together in the view's (render's, or the camera early's), and counted: FALSE when they come to as many
as a walk stops at */
static boolean slices_take(struct render_globals *view)
{
	const long longs = BIT_VECTOR_SIZE_IN_LONGS(cb.structure->surfaces.count);
	unsigned long ns = 0;
	long count;
	int index;

	for (index = 0; index < cb.slice_count; index++)
		ns += cb.slices[index].ns;
	if (ns)
		job_sched_kind_measured(CULLING_KIND, (unsigned long)cb.walk.first_buckets[cb.walk.cluster_count], ns);
	if (cb.slice_count == 1)
	{
		memcpy(view->environment_surface_flags, cb.slices[0].flags, (size_t)longs * sizeof(long));
		count = cb.slices[0].count;
	}
	else
		count = slices_join(view->environment_surface_flags, longs);
	view->environment_surface_count = count;
	return count < MAXIMUM_RENDERED_ENVIRONMENT_SURFACES;
}

/* ---------- after the camera early's walk (draw_blocks.h) */

int draw_blocks_culling_follow(struct sched_block *made, int most)
{
	struct structure_bsp *structure = global_structure_bsp_get();
	int slices;

	cb.following = cb.followed = 0;
	if (!draw_blocks_on(DRAW_BLOCKS_CULLING) || cb.group || !structure || structure_culling_debugging() ||
		!structure_culling_usable(structure) || shared_counters_on())
		return 0;
	slices = slices_worth(cb.buckets);
	slices = slices > most ? most : slices;
	if (slices < 2)
		return 0;                    /* (no more than one is worth: the walk's own block does it) */
	slices_make(made, slices, cb.buckets);
	cb.structure = structure;
	return cb.following = slices;
}

int draw_blocks_culling_follow_begin(struct structure_bsp *structure)
{
	if (!cb.following || structure != cb.structure || !structure_culling_walk_begin(structure, &cb.walk))
		return 0;
	slices_share(cb.following);
	cb.followed = 1;
	return 1;
}

void draw_blocks_culling_follow_take(struct render_globals *view)
{
	const int followed = cb.followed;

	cb.following = cb.followed = 0;
	if (followed && !slices_take(view))
	{
		whole++;
		memset(view->environment_surface_flags, 0, BIT_VECTOR_SIZE_IN_BYTES(cb.structure->surfaces.count));
		view->environment_surface_count = 0;
		structure_culling_traverse(cb.structure);
	}
}

void draw_blocks_culling_plant(void)
{
	struct structure_bsp *structure = global_structure_bsp_get();

	if (cb.group || !structure || !job_sched_frame_is_open() || !structure_culling_usable(structure) || shared_counters_on())
		return;
	/* (the planted miss: before the portal walk wrote this window's clusters) */
	if (hand_out(structure))
		cb.planted = 1;
}

int draw_blocks_culling_traverse(struct structure_bsp *structure, int *result)
{
	if (!draw_blocks_on(DRAW_BLOCKS_CULLING))
		return 0;
	if (cb.group)
	{
		/* (the plant's block is out already: its result is taken at the join) */
		*result = cb.planted ? TRUE : structure_culling_traverse(structure);
		return 1;
	}
	if (!job_sched_frame_is_open() || !structure_culling_usable(structure) || shared_counters_on() || !hand_out(structure))
	{
		*result = structure_culling_traverse(structure);
		return 1;
	}
	*result = TRUE;
	return 1;
}

int draw_blocks_culling_join(void)
{
	struct structure_bsp *structure = cb.structure;
	unsigned long bytes;

	if (!draw_blocks_on(DRAW_BLOCKS_CULLING))
		return 0;
	if (!cb.group)
		return 1;
	if (!job_sched_frame_wait(cb.group, JOIN_LIMIT_US))
	{
		/* (not done in the limit: the walk here; the late block writes only its own bits) */
		cb.group = 0, cb.planted = 0;
		memset(render.environment_surface_flags, 0, BIT_VECTOR_SIZE_IN_BYTES(structure->surfaces.count));
		render.environment_surface_count = 0;
		structure_culling_traverse(structure);
		return 1;
	}
	cb.group = 0;
	cb.planted = 0;
	bytes = BIT_VECTOR_SIZE_IN_BYTES(structure->surfaces.count);
	if (!slices_take(&render))
	{
		whole++;
		memset(render.environment_surface_flags, 0, bytes);
		render.environment_surface_count = 0;
		structure_culling_traverse(structure);
	}
	if (draw_blocks_on(DRAW_BLOCKS_CHECK))
	{
		/* the same walk again here, at the join: an input the block read before it was ready, or changed while it ran,
		shows as a difference */
		const long count = render.environment_surface_count;

		memcpy(check_flags, render.environment_surface_flags, bytes);
		memset(render.environment_surface_flags, 0, bytes);
		render.environment_surface_count = 0;
		structure_culling_traverse(structure);
		checked++;
		if (render.environment_surface_count != count || memcmp(check_flags, render.environment_surface_flags, bytes))
		{
			if (differ++ < 10)
				platform_log("draw blocks: culling: FAULT: check %lu: the block's surfaces differ from the walk at the join: "
					"%ld against %ld", checked, count, render.environment_surface_count);
		}
	}
	if (render.environment_surface_count >= MAXIMUM_RENDERED_ENVIRONMENT_SURFACES && !warned_about_limit)
	{
		error(_error_silent, "a frame stopped at %d structure triangles", MAXIMUM_RENDERED_ENVIRONMENT_SURFACES);
		warned_about_limit = TRUE;
	}
	{
		static unsigned long line_at;

		if (windows - line_at >= 600)
		{
			platform_log("draw blocks: culling: %lu windows in %lu blocks, in order here %lu, too many surfaces %lu, checked %lu, "
				"differ %lu", windows, blocks, inline_runs, whole, checked, differ);
			line_at = windows;
		}
	}
	return 1;
}
