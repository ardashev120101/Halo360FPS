/*
CAMERA_EARLY.C

Halo 360 FPS draw-blocks item 3 (2026-12-18): camera_early.h. HALO_XENON_DRAW_BLOCKS bit 0x10, off by default.

Timeline of a frame with the bit on (the game's thread is T0, the block B on any loop):
  1. T0, main loop: camera_early_frame_begin(dt): the frame's time step kept.
  2. T0, game_time_update, at the end of the frame's last tick, right after that tick's camera effect is made (the
     shake of a shot or a blast): the copies made (the player's director and observer, the interpolation's camera
     snapshots, render's head and the walk's own globals) and B handed out as a group of the frame's graph. From here T0
     goes on (the lights' tick, game_frame, the sound, its own director and observer) and never writes the copies.
     (Until 2026-12-23 it was handed out right after objects_update, before the tick's shake was made: with a shake in
     it the drawn camera was another one, and the walk and the culling were done twice, in up to six of ten pictures
     of a fight; and B's end lay 3 ms before step 4, so the later start costs nothing.)
  3. B: the director's first-person command and the observer's update on the copies (observer_get answers B's copy on
     B's thread only), the drawn camera from them (render_interpolation_camera_early), the window and its frustums
     (main_early_window, render_player_view) and the portal walk and the surface culling into render_walk_early
     (render_walk_view points at it from B's walk to T0's step 4; nothing else walks before that). The culling is that of
     blocks that come after B in the same group (draw_blocks_culling_follow, 2026-12-22): B sets their shares when its walk
     is done; where one block is worth it all, B culls too.
  4. T0, the drawing's start: B and those blocks waited for (it helps if they are not done; what they saw is put together
     here; every 2 s not done is a FAULT line and it waits
     again: render_walk_view must be render's again before T0 walks; after GIVE_UP_STEPS of them, 10 s, the game stops
     with a FATAL line and the error screen: a stuck block never becomes a silent freeze).
  5. T0, render_window of the player's window: its camera, frustum, leaf, cluster and sky compared field by field
     with B's; all the same: B's walk and culling copied in and the walk skipped; else the walk as before.
Bad orders: something changes the player's unit, facing or the camera's effect after step 2 (a client's correction from
its host): the cameras differ at step 5 and T0 walks as before. A frame that draws no player's window: B's copy is left
unused (the next frame's step 2 makes new copies). B never runs (no loop free): T0 runs it at step 4 (helping). B runs
while T0 begins a frame of the interpolation (game_frame's): it gets the tick's own poses all the same
(render_interpolation_object_node_matrices), as T0's director and observer do.

B never writes the texture or sound caches: the observer's precache of a new cluster is the game's thread's own
observer_update's (job db3, 2026-12-19: done in B too, both wrote the texture cache at a30's tick 323 and crashed);
camera_early_cache_write counts any such write as a FAULT.
What B writes that is not a copy: the field-of-view cache the HUD reads (render_fov_vertical, view_fov.c: T0's own
window writes it again before the HUD) and the director's perspective cache (director_get_perspective: the same value any
caller writes). It reads objects the rest of the tick may move (the observer's collision tests, as the threaded tick's
blocks do).
*/
#include <stdlib.h>
#include <string.h>

void platform_log(char const *format, ...);

#include "cseries/cseries.h"
#include "cseries/profile.h"
#include "render/render.h"
#include "render/render_cameras.h"
#include "camera/director.h"
#include "camera/observer.h"
#include "structures/structure_bsp_definitions.h"
#include "structures/structure_visibility.h"
#include "game/players.h"
#include "scenario/scenario.h"
#include "draw_blocks.h"
#include "draw_reads.h"
#include "scheduler/job_sched.h"
#include "camera_early.h"
#ifdef HALO_XENON
#include "cull_fast_game.h"
#endif

/* the walk's view (camera_early.h) */
struct render_globals render_walk_early __attribute__((aligned(128)));
struct render_globals *render_walk_view = &render;

/* elsewhere */
long game_time_ticks_left_in_frame(void);
boolean render_interpolation_camera_early_take(short local_player_index);
struct observer_result const *render_interpolation_camera_early(short local_player_index,
	struct observer_result const *observer, boolean inhibited_facing);
boolean main_early_window(short local_player_index, struct observer_result const *observer, struct render_window *window);

#define CAMERA_KIND 11          /* (the scheduler's kinds: tick 3 and 4, culling 9, particles 10) */
#define WAIT_STEP_US 2000000    /* (a FAULT line each 2 s the block is not done; job_sched_frame_wait's own default) */
/* the join's bound, in steps: 10 s. The block's measured time is 0.6-3.6 ms on the console (job db3) and at most 76 ms
on the Mac (chain_c6), so 10 s is a block that will not end; and it is short against a timed run (120 s), so the stop
and its line land inside the run that caused them */
#define GIVE_UP_STEPS 5

enum { NOT_LAST_TICK, NO_GRAPH, NOT_FIRST_PERSON, NO_TICK_EFFECT, SHARED_COUNTERS, NOT_TAKEN, REASONS };
static const char *const reason_names[REASONS] = { "not the frame's last tick", "no frame graph",
	"not a first-person director", "the camera effect not the tick's (draw-reads 0x20 off)",
	"profile or cull counters on", "no interpolation copy" };

enum { DIFF_CAMERA, DIFF_FRUSTUM, DIFF_LEAF, DIFF_STRUCTURE, DIFF_BLOCK, DIFFS };
static const char *const diff_names[DIFFS] = { "camera", "frustum", "leaf/cluster/sky", "structure", "block failed" };

static struct
{
	float dt;
	int group;                    /* handed out this frame, not yet joined */
	int ready;                    /* joined, done well, not yet taken or refused at a window */
	short local_player_index;
	struct director director;     /* the block's copy */
	struct render_window window;
	struct structure_bsp *structure;
	int ok;                       /* (the block's) */
	double began_us, ended_us, handed_us;
	/* the check (0x100): the block's results kept while the drawing walks */
	int checking;
	int following;                /* the culling's blocks after it */
	struct sched_block blocks[1 + SCHED_SLOTS];
} ce;

/* what the block spends its time on (its line) */
enum { STEP_DIRECTOR, STEP_OBSERVER, STEP_CAMERA, STEP_WINDOW, STEP_VIEW, STEP_WALK, STEPS };
static const char *const step_names[STEPS] = { "director", "observer", "drawn camera", "window", "view", "walk" };
static double step_us[STEPS], longest_us, longest_step_us[STEPS];

/* counts since the last line */
long game_time_get(void);

static unsigned long handed, skipped[REASONS], taken, differ[DIFFS], checked, check_faults, late_joins, planted;
static unsigned long cache_writes, cache_writes_logged;
static double run_us_sum, lead_us_sum;

#ifdef HALO_XENON
static volatile int camera_early_thread = -1;

static inline int hardware_thread(void)
{
	unsigned long id;

	__asm__ volatile("mfspr %0, 1023" : "=r"(id));
	return (int)(id & 7);
}

int camera_early_here(void)
{
	return camera_early_thread >= 0 && camera_early_thread == hardware_thread();
}

static void mark_here(int on)
{
	camera_early_thread = on ? hardware_thread() : -1;
}
#else
static __thread int camera_early_mark;

int camera_early_here(void)
{
	return camera_early_mark;
}

static void mark_here(int on)
{
	camera_early_mark = on;
}
#endif

void camera_early_cache_write(const char *what)
{
	if (!camera_early_here())
		return;
	/* (one block at a time: only its thread counts) */
	cache_writes++;
	if (cache_writes_logged++ < 10)
		platform_log("draw blocks: camera early: FAULT: the block wrote the game's caches (%s) at tick %ld", what,
			game_time_get());
}

int camera_early_walking(void)
{
	return render_walk_view == &render_walk_early;
}

void camera_early_frame_begin(float seconds)
{
	ce.dt = seconds;
}

/* counters the culling shares with the game's thread's other drawing (as draw_blocks_culling.c) */
static int shared_counters_on(void)
{
	if (profile_global_enable)
		return 1;
	return 0;
}

/* B (any thread): step 3 */
static void camera_early_block(struct sched_block *block, struct sched_thread *self)
{
	struct observer_result result;
	struct observer_result const *drawn;
	real_rectangle2d frustum_bounds;
	struct render_frustum frustum, rasterizer_frustum;
	double at[STEPS + 1];
	int step;

	(void)block, (void)self;
	for (step = 0; step <= STEPS; step++)
		at[step] = 0.0;
	ce.began_us = at[0] = job_sched_now_us();
	draw_blocks_block_began(DRAW_BLOCKS_KIND_CAMERA);
	ce.ok = 0;
	mark_here(1);
	director_early_command(ce.local_player_index, &ce.director, ce.dt);
	at[1] = job_sched_now_us();
	if (observer_early_update(ce.local_player_index, &ce.director.command, &result) &&
		(at[2] = job_sched_now_us(), (drawn = render_interpolation_camera_early(ce.local_player_index,
			&result, ce.director.inhibited_facing)) != NULL) &&
		(at[3] = job_sched_now_us(), main_early_window(ce.local_player_index, drawn, &ce.window)))
	{
		at[4] = job_sched_now_us();
		render_walk_view = &render_walk_early;
		render_player_view(&ce.window, NULL, &frustum_bounds, &frustum, &rasterizer_frustum);
		at[5] = job_sched_now_us();
		/* (as render_window sets them before its walk) */
		render_walk_early.local_player_index = ce.local_player_index;
		render_walk_early.camera = ce.window.render_camera;
		render_walk_early.frustum = frustum;
		draw_blocks_block_began(DRAW_BLOCKS_KIND_CULLING_EARLY);
		structure_visibility_compute();
		/* (render_walk_view stays: the culling's blocks after this one read through it, camera_early_drawing_begin) */
		ce.ok = 1;
		at[6] = job_sched_now_us();
	}
	mark_here(0);
	ce.ended_us = job_sched_now_us();
	for (step = 0; step < STEPS && at[step + 1] > 0.0; step++)
		step_us[step] += at[step + 1] - at[step];
	if (ce.ended_us - ce.began_us > longest_us)
	{
		longest_us = ce.ended_us - ce.began_us;
		for (step = 0; step < STEPS; step++)
			longest_step_us[step] = at[step + 1] > 0.0 ? at[step + 1] - at[step] : 0.0;
	}
}

/* T0: step 2 */
static void hand_out(void);

void camera_early_after_shake(void)
{
	if (draw_blocks_on(DRAW_BLOCKS_CAMERA) && !draw_blocks_on(DRAW_BLOCKS_PLANT_CAMERA))
		hand_out();
}

/* (the planted miss: handed out before the objects phase, so before the player's own update it reads) */
void camera_early_before_objects(void)
{
	if (draw_blocks_on(DRAW_BLOCKS_PLANT_CAMERA))
		hand_out();
}

static void hand_out(void)
{
	struct sched_graph graph;
	short local_player_index;
	int index;

	if (game_time_ticks_left_in_frame() != 0)
	{
		skipped[NOT_LAST_TICK]++;
		return;
	}
	if (ce.group || !job_sched_frame_is_open())
	{
		skipped[NO_GRAPH]++;
		return;
	}
	local_player_index = local_player_get_next(NONE);
	if (local_player_count() != 1 || !director_early_copy(local_player_index, &ce.director))
	{
		skipped[NOT_FIRST_PERSON]++;
		return;
	}
	if (!draw_reads_on(_draw_reads_camera_effect_bit))
	{
		skipped[NO_TICK_EFFECT]++;
		return;
	}
	if (shared_counters_on())
	{
		skipped[SHARED_COUNTERS]++;
		return;
	}
	if (!render_interpolation_camera_early_take(local_player_index))
	{
		skipped[NOT_TAKEN]++;
		return;
	}
	ce.local_player_index = local_player_index;
	observer_early_take(local_player_index, ce.dt);
	/* (render's head as the drawing will find it, the leaf the walk starts from among it; and the walk's own globals) */
	memcpy(&render_walk_early, &render, offsetof(struct render_globals, visible_cluster_flags));
	structure_visibility_early_copy(1);
	ce.structure = global_structure_bsp_get();
	memset(ce.blocks, 0, sizeof(ce.blocks));
	ce.blocks[0].proc = camera_early_block;
	ce.blocks[0].kind = CAMERA_KIND;
	ce.blocks[0].cost_ns = 1000000;   /* (one a frame: its cost orders nothing) */
	ce.following = draw_blocks_culling_follow(&ce.blocks[1], SCHED_SLOTS);
	for (index = 1; index <= ce.following; index++)
	{
		ce.blocks[0].successors[ce.blocks[0].successor_count++] = index;
		ce.blocks[index].predecessors = 1;
	}
	graph.blocks = ce.blocks;
	graph.count = 1 + ce.following;
	job_sched_priorities(&graph);
	/* (from here a loop's blocks take their slot's side, as the drawing's do: the block's collision tests are its own) */
	draw_blocks_drawing_begin();
	ce.handed_us = job_sched_now_us();
	ce.group = job_sched_frame_add(&graph, -1);
	if (!ce.group)
	{
		skipped[NO_GRAPH]++;
		return;
	}
	handed++;
}

/* T0, step 4 not done after GIVE_UP_STEPS waits: the game stops with a line (the error screen), never a silent wait */
static void give_up(void)
{
	char text[200];

	snprintf(text, sizeof(text), "draw blocks: camera early: FATAL: the block not done %d s after the drawing's start "
		"(handed out at %.0f us, began %.0f us): the game stops", GIVE_UP_STEPS * WAIT_STEP_US / 1000000, ce.handed_us,
		ce.began_us);
	platform_log("%s", text);
	display_assert(text, __FILE__, __LINE__, TRUE);
	halt_and_catch_fire();
}

/* T0: step 4 */
void camera_early_drawing_begin(void)
{
	int waits = 0;

	ce.ready = 0;
	if (!ce.group)
		return;
	while (!job_sched_frame_wait(ce.group, WAIT_STEP_US))
	{
		/* (render_walk_view is the block's until it ends: T0 cannot walk before, so giving up cannot mean walking
		anyway; the bound ends the game with a line instead of a silent wait) */
		waits++;
		platform_log("draw blocks: camera early: FAULT: the block not done %d s after the drawing's start (began %s)",
			waits * WAIT_STEP_US / 1000000, ce.began_us >= ce.handed_us ? "yes" : "no");
		if (waits >= GIVE_UP_STEPS)
			give_up();
	}
	if (waits)
		late_joins++;
	if (ce.ok)
		draw_blocks_culling_follow_take(&render_walk_early);
	render_walk_view = &render;
	ce.group = 0;
	ce.ready = 1;
	run_us_sum += ce.ended_us - ce.began_us;
	lead_us_sum += job_sched_now_us() - ce.ended_us;
}

/* T0, the frame's graph closed (every block done): a frame that did not draw leaves nothing for the next */
void camera_early_frame_end(void)
{
	render_walk_view = &render;
	ce.group = 0;
	ce.ready = 0;
}

static int same(const void *a, const void *b, size_t bytes)
{
	return !memcmp(a, b, bytes);
}

/* field by field (the structs' padding is not compared) */
static int cameras_equal(const struct render_camera *a, const struct render_camera *b)
{
	return same(&a->position, &b->position, sizeof(a->position)) && same(&a->forward, &b->forward, sizeof(a->forward)) &&
		same(&a->up, &b->up, sizeof(a->up)) && a->mirrored == b->mirrored &&
		same(&a->vertical_field_of_view, &b->vertical_field_of_view, sizeof(real)) &&
		same(&a->viewport_bounds, &b->viewport_bounds, sizeof(a->viewport_bounds)) &&
		same(&a->window_bounds, &b->window_bounds, sizeof(a->window_bounds)) &&
		same(&a->z_near, &b->z_near, sizeof(real)) && same(&a->z_far, &b->z_far, sizeof(real)) &&
		same(&a->mirror_plane, &b->mirror_plane, sizeof(a->mirror_plane));
}

static int frustums_equal(const struct render_frustum *a, const struct render_frustum *b)
{
	return same(&a->frustum_bounds, &b->frustum_bounds, sizeof(a->frustum_bounds)) &&
		same(&a->world_to_view, &b->world_to_view, sizeof(a->world_to_view)) &&
		same(&a->view_to_world, &b->view_to_world, sizeof(a->view_to_world)) &&
		same(a->world_planes, b->world_planes, sizeof(a->world_planes)) &&
		same(&a->z_near, &b->z_near, sizeof(real)) && same(&a->z_far, &b->z_far, sizeof(real)) &&
		same(a->world_vertices, b->world_vertices, sizeof(a->world_vertices)) &&
		same(&a->world_midpoint, &b->world_midpoint, sizeof(a->world_midpoint)) &&
		same(&a->world_bounds, &b->world_bounds, sizeof(a->world_bounds)) &&
		a->projection_valid == b->projection_valid &&
		same(a->projection_matrix, b->projection_matrix, sizeof(a->projection_matrix)) &&
		same(&a->projection_world_to_screen, &b->projection_world_to_screen, sizeof(a->projection_world_to_screen));
}

static void walk_outputs_copy(struct render_globals *to, const struct render_globals *from, struct structure_bsp *structure)
{
	memcpy(to->visible_cluster_flags, from->visible_cluster_flags, BIT_VECTOR_SIZE_IN_BYTES(structure->clusters.count));
	memcpy(to->rendered_clusters, from->rendered_clusters, sizeof(from->rendered_clusters[0]) * (size_t)from->rendered_cluster_count);
	to->rendered_cluster_count = from->rendered_cluster_count;
	memcpy(to->environment_surface_flags, from->environment_surface_flags, BIT_VECTOR_SIZE_IN_BYTES(structure->surfaces.count));
	to->environment_surface_count = from->environment_surface_count;
}

/* T0: step 5 (render_window, render's camera, frustum and the find_camera's fields set for this window) */
int camera_early_take_walk(void)
{
	int reason = -1, take;

	ce.checking = 0;
	if (!ce.ready || render.local_player_index == NONE)
		return 0;
	/* (the player's window: the block's copy is for this window only) */
	ce.ready = 0;
	if (render.local_player_index != ce.local_player_index || !ce.ok)
		reason = DIFF_BLOCK;
	else if (ce.structure != global_structure_bsp_get())
		reason = DIFF_STRUCTURE;
	else if (!cameras_equal(&render.camera, &render_walk_early.camera))
		reason = DIFF_CAMERA;
	else if (!frustums_equal(&render.frustum, &render_walk_early.frustum))
		reason = DIFF_FRUSTUM;
	else if (render.leaf_index != render_walk_early.leaf_index || render.cluster_index != render_walk_early.cluster_index ||
		render.visible_sky_index != render_walk_early.visible_sky_index ||
		render.visible_sky_model != render_walk_early.visible_sky_model)
		reason = DIFF_LEAF;
	if (reason >= 0)
		differ[reason]++;
	/* (the planted miss: taken whatever differs, but a failed block, which has no walk) */
	take = reason < 0 || (draw_blocks_on(DRAW_BLOCKS_PLANT_CAMERA) && reason != DIFF_BLOCK);
	if (!take)
		return 0;
	if (reason >= 0)
		planted++;
	if (draw_blocks_on(DRAW_BLOCKS_CHECK))
	{
		/* (the drawing walks anyway; camera_early_check_walk and _culling compare) */
		ce.checking = 1;
		return 0;
	}
	walk_outputs_copy(&render, &render_walk_early, ce.structure);
	structure_visibility_early_copy(0);
	taken++;
	return 1;
}

void camera_early_check_walk(void)
{
	struct structure_bsp *structure = ce.structure;

	if (!ce.checking)
		return;
	checked++;
	if (render.rendered_cluster_count != render_walk_early.rendered_cluster_count ||
		memcmp(render.visible_cluster_flags, render_walk_early.visible_cluster_flags,
			BIT_VECTOR_SIZE_IN_BYTES(structure->clusters.count)) ||
		memcmp(render.rendered_clusters, render_walk_early.rendered_clusters,
			sizeof(render.rendered_clusters[0]) * (size_t)render.rendered_cluster_count) ||
		structure_visibility_early_differs(&render_walk_early))
	{
		if (check_faults++ < 10)
			platform_log("draw blocks: camera early: FAULT: check %lu: the block's walk differs from the drawing's "
				"(%d rendered clusters against %d)", checked, render_walk_early.rendered_cluster_count,
				render.rendered_cluster_count);
		ce.checking = 0;
	}
}

void camera_early_check_culling(void)
{
	struct structure_bsp *structure = ce.structure;

	if (!ce.checking)
		return;
	ce.checking = 0;
	if (render.environment_surface_count != render_walk_early.environment_surface_count ||
		memcmp(render.environment_surface_flags, render_walk_early.environment_surface_flags,
			BIT_VECTOR_SIZE_IN_BYTES(structure->surfaces.count)))
	{
		if (check_faults++ < 10)
			platform_log("draw blocks: camera early: FAULT: check %lu: the block's culling differs from the drawing's "
				"(%ld surfaces against %ld)", checked, render_walk_early.environment_surface_count,
				render.environment_surface_count);
	}
}

void camera_early_line(void)
{
	char skipped_text[300], differ_text[200];
	int at = 0, i;

	if (!draw_blocks_on(DRAW_BLOCKS_CAMERA))
		return;
	skipped_text[0] = differ_text[0] = 0;
	for (i = 0; i < REASONS && at < (int)sizeof(skipped_text); i++)
		if (skipped[i])
			at += snprintf(skipped_text + at, sizeof(skipped_text) - (size_t)at, " %s %lu;", reason_names[i], skipped[i]);
	for (i = 0, at = 0; i < DIFFS && at < (int)sizeof(differ_text); i++)
		if (differ[i])
			at += snprintf(differ_text + at, sizeof(differ_text) - (size_t)at, " %s %lu;", diff_names[i], differ[i]);
	platform_log("draw blocks: camera early: handed out %lu (the block %.0f us, done %.0f us before the drawing's start "
		"on average; late %lu); taken at the window %lu; differs:%s; not handed out:%s; checked %lu, check differences %lu, planted %lu; "
		"cache writes in the block %lu",
		handed, handed ? run_us_sum / handed : 0.0, handed ? lead_us_sum / handed : 0.0, late_joins, taken,
		differ_text[0] ? differ_text : " -", skipped_text[0] ? skipped_text : " -", checked, check_faults, planted,
		cache_writes);
	if (handed)
	{
		char text[300];

		for (i = 0, at = 0; i < STEPS && at < (int)sizeof(text); i++)
			at += snprintf(text + at, sizeof(text) - (size_t)at, "%s%s %.0f", i ? ", " : "", step_names[i], step_us[i] / handed);
		if (at < (int)sizeof(text))
			at += snprintf(text + at, sizeof(text) - (size_t)at, "; the longest %.0f:", longest_us);
		for (i = 0; i < STEPS && at < (int)sizeof(text); i++)
			at += snprintf(text + at, sizeof(text) - (size_t)at, " %.0f", longest_step_us[i]);
		platform_log("draw blocks: camera early: us a block: %s; %d culling blocks after the last", text, ce.following);
	}
	memset(step_us, 0, sizeof(step_us));
	memset(longest_step_us, 0, sizeof(longest_step_us));
	longest_us = 0.0;
	handed = taken = checked = check_faults = late_joins = planted = cache_writes = 0;
	memset(skipped, 0, sizeof(skipped));
	memset(differ, 0, sizeof(differ));
	run_us_sum = lead_us_sum = 0.0;
}
