/*
RENDER.C

symbols in this file:
001743B0 0020:
	_render_effects (0000)
001743D0 0010:
	_render_initialize (0000)
001743E0 0010:
	_render_initialize_for_new_map (0000)
001743F0 0010:
	_render_dispose_from_old_map (0000)
00174400 0010:
	_render_dispose (0000)
00174410 0110:
	_render_nonplayer_frame (0000)
00174520 00f0:
	_render_frame_pregame (0000)
00174610 0020:
	_render_frame_present (0000)
00174630 0070:
	_render_location_visible (0000)
001746A0 0050:
	_rendered_cluster_get (0000)
001746F0 03f0:
	_render_window (0000)
00174AE0 03f0:
	_render_player_frame (0000)
00174ED0 00f0:
	_render_frame (0000)
0029F44C 001f:
	??_C@_0BP@JNDFGHKA@c?3?2halo?2SOURCE?2render?2render?4c?$AA@ (0000)
0029F470 0061:
	??_C@_0GB@NHJDHKGO@location?9?$DOcluster_index?$DO?$DN0?5?$CG?$CG?5lo@ (0000)
0029F4D8 0052:
	??_C@_0FC@DLFICDJP@rendered_cluster_index?$DO?$DN0?5?$CG?$CG?5ren@ (0000)
0029F530 0052:
	??_C@_0FC@NBMIPGBN@window?9?$DOrender_camera?4viewport_b@ (0000)
0029F588 0051:
	??_C@_0FB@IDPOBHAJ@window?9?$DOrender_camera?4viewport_b@ (0000)
0029F5DC 002c:
	??_C@_0CM@LKHLGDKF@window?9?$DOrender_camera?4viewport_b@ (0000)
0029F608 002c:
	??_C@_0CM@HBCHLAAA@window?9?$DOrender_camera?4viewport_b@ (0000)
0029F638 006d:
	??_C@_0GN@PKELCNNH@?$CBmemcmp?$CI?$CGwindow?9?$DOrender_camera?4w@ (0000)
0029F6A8 0071:
	??_C@_0HB@BCLIBPGM@?$CBmemcmp?$CI?$CGwindow?9?$DOrender_camera?4v@ (0000)
0029F720 0048:
	??_C@_0EI@NGOLLMDP@?$CD?$CD?$CD?5ERROR?5something?5is?5wrong?5wit@ (0000)
0030D4D2 0004:
	_render_contrails_enabled (0000)
	_render_particles_enabled (0001)
	_render_particle_systems_enabled (0002)
	_render_weather_particle_systems_enabled (0003)
004B8B22 0001:
	_render_invalid_fog_warning_displayed (0000)
*/

/* ---------- headers */

#include "cseries.h"
#include "cseries/errors.h"
#include "render.h"
#include "render_cameras_internal.h"
#include "render_particles.h"
#include "objects.h"
#include "render_sprite.h"
#include "scenario.h"
#include "structure_bsp_definitions.h"
#include "effects/particles.h"
#include "effects/player_effects.h"
#include "structures/structure_visibility.h"
#include "rasterizer.h"
#include "rasterizer/rasterizer_lights.h"
#include "rasterizer/xbox/rasterizer_xbox_state.h" /* Halo 360 FPS: rasterizer_set_stencil_mode */
#include "profile.h"
#include "progress_bar.h"
#include "ui_widget.h"
#include "bink_playback.h"
#include "cutscene/cinematics.h" /* Halo 360 FPS: cinematic_render_behind_menu */
#include "game.h"
#include "game_engine.h"
#include "interface/first_person_weapons.h"
#include "interface/interface.h"
#include "editor_stubs.h"
#include "render_debug.h"
#include "objects/object_lights_rendering.h"
#include "effects/particle_systems.h"
#include "effects/weather_particle_systems.h"
#include "main/main.h"
#include "structures/structures.h"
/* port: static transparent part links for the newly loaded model tags. */
#include "models/models.h"
#include "drawing/structure_culling.h" /* port: game/source/drawing/structure_culling.c */
#include "drawing/draw_mt_culling.h" /* Halo 360 FPS: game/source/drawing/draw_mt_culling.c (the culling's two places) */
#include "drawing/draw_mt_particle_chunks.h" /* Halo 360 FPS: game/source/drawing/draw_mt_particle_chunks.c (draw-blocks 0x4) */
#include "drawing/draw_blocks.h" /* Halo 360 FPS: game/source/drawing/draw_blocks.c (HALO_XENON_DRAW_BLOCKS) */
#include "drawing/draw_parts.h" /* Halo 360 FPS: game/source/drawing/draw_parts.c */
#include "drawing/film_bounds.h" /* Halo 360 FPS: game/source/drawing/film_bounds.c */
#include "sound/sound_manager.h" /* Halo 360 FPS: sound_render_due */
#include "drawing/camera_early.h" /* Halo 360 FPS draw-blocks: game/source/drawing/camera_early.c */
#include "drawing/view_fov.h" /* port: game/source/drawing/view_fov.c */
#include "drawing/screen_notes.h" /* Halo 360 FPS: game/source/drawing/screen_notes.c */
#include "drawing/draw_reads.h" /* Halo 360 FPS: game/source/drawing/draw_reads.c */
#include "sky_behind.h" /* Halo 360 FPS */

/* ---------- constants */

enum
{
	_render_target_primary = 0,
	_render_target_secondary,
};

enum
{
	_decal_layer_primary = 0,
	_decal_layer_secondary,
	_decal_layer_light,
	_decal_layer_alpha_tested,
	_decal_layer_water,
};

enum
{
	_render_planar_fog_mode_fully_fogged = 2,
};

/* ---------- macros */

#define RASTERIZER_TARGET_RENDER_PRIMARY_WIDTH halo_screen_width()
#define RASTERIZER_TARGET_RENDER_PRIMARY_HEIGHT 480

/* ---------- structures */

/* ---------- prototypes */

#define RW(pass, ...) { __VA_ARGS__ }

static void render_nonplayer_frame(
	const struct render_window *window,
	long window_type);
static void render_window(
	short local_player_index,
	const struct render_camera *camera,
	const struct render_frustum *frustum,
	const struct render_camera *rasterizer_camera,
	const struct render_frustum *rasterizer_frustum,
	short rasterizer_target,
	boolean has_mirror);
static void render_player_frame(
	struct render_window *window,
	const point2d *screenshot_combined_index);

void render_sky_prepare(
	void);
void render_sky_draw(
	void);

/* ---------- globals */

struct render_globals render;

/* port (Halo 360 FPS, piece 5): the count of frames drawn, for the game's thread. render is the
drawing's: render_frame raises render.frame_index, and the game's thread reads it for its particles
(particles.c: the frame a particle was last drawn in, the frames drawn at each tick). With the drawing's
side on the game's thread reads the count that render_hand_over makes before each frame's drawing job
(main.c main_draw_hand_over), while no job runs: the count as it will be after that job, which is what
the game's thread read when it waited for the job. (A job that draws no frame or more than one, a
screenshot's, is off by that much until the next hand-over.) */
static long render_frame_index_handed_over;

void render_hand_over(
	void)
{
	if (halo_draw_side_on() && !halo_draw_side())
	{
		render_frame_index_handed_over = render.frame_index + 1;
	}

	return;
}

long render_frame_index_get(
	void)
{
	return halo_draw_side_on() && !halo_draw_side() ? render_frame_index_handed_over : render.frame_index;
}

static boolean render_invalid_fog_warning_displayed;

extern short global_screenshot_count;

boolean render_contrails_enabled = TRUE;
boolean render_particles_enabled = TRUE;
boolean render_particle_systems_enabled = TRUE;
boolean render_weather_particle_systems_enabled = TRUE;

/* ---------- public code */

void render_effects(
	boolean enable)
{
	render_weather_particle_systems_enabled = enable;
	render_particle_systems_enabled = enable;
	render_particles_enabled = enable;
	render_contrails_enabled = enable;
}

void render_initialize(
	void)
{
	render_objects_initialize();
	/* port: the structure culling tests display.structure_culling asks for */
	structure_culling_initialize();
}

void render_initialize_for_new_map(
	void)
{
	/* port: preserve retail's energy-then-two-sided-glass compositing. */
	models_fix_transparent_part_links();
	render_objects_initialize_for_new_map();
}

void render_dispose_from_old_map(
	void)
{
	render_objects_dispose_from_old_map();
}

void render_dispose(
	void)
{
	render_objects_dispose();
}

static void render_nonplayer_frame(
	const struct render_window *window,
	long window_type)
{
	struct rasterizer_window_begin_parameters parameters;

	profile_render_window_start(FALSE);
	memset(&parameters, 0, sizeof(parameters));

	render.camera = window->render_camera;
	render_camera_build_frustum(&render.camera, NULL, &render.frustum, TRUE);

	parameters.camera = window->rasterizer_camera;
	render_camera_build_frustum(&parameters.camera, NULL, &parameters.frustum, TRUE);

	parameters.rasterizer_target = _render_target_primary;
	parameters.suppress_clear = window_type == 0;
	parameters.window_index = NONE;
	rasterizer_window_begin(&parameters);

	switch (window_type)
	{
	case 0:
		/* letterbox bars and split screen dividers: laid out from the
		viewport, so not centered like the menus on a wide screen */
		interface_draw_fullscreen_overlays();
		rasterizer_debug_draw();
		break;

	case 1:
		halo_screen_ui_offset(TRUE);
		game_engine_nonplayer_post_rasterize();
		halo_screen_ui_offset(FALSE);
		break;

	default:
		match_assert("c:\\halo\\SOURCE\\render\\render.c", 287, !"unreachable");
		break;
	}

	rasterizer_window_end();
	profile_render_window_end();

	return;
}

/* port (Halo 360 FPS): the menus' widgets, not while the game's thread works on them (HALO_XENON_SPLIT_DRAW) */
static void render_menus(
	short local_player_index,
	rectangle2d const *window_bounds)
{
#ifdef HALO_XENON
	{ extern void xenon_ui_lock(void); xenon_ui_lock(); }
#endif
	render_ui_widgets(local_player_index, window_bounds);
#ifdef HALO_XENON
	{ extern void xenon_ui_unlock(void); xenon_ui_unlock(); }
	{ extern void hud_hires_sheets_ahead(long picture); hud_hires_sheets_ahead(render.frame_index); }
#endif

	return;
}

void render_frame_pregame(
	struct render_window const *window,
	struct bitmap_data *bitmap)
{
	struct rasterizer_frame_begin_parameters parameters;
	struct rasterizer_window_begin_parameters rasterizer_parameters;

	render.frame_index++;

	rasterizer_frame_begin(&parameters);
	rasterizer_windows_begin();
	profile_render_window_start(FALSE);

	memset(&rasterizer_parameters, 0, sizeof(rasterizer_parameters));

	render.camera = window->render_camera;
	render_camera_build_frustum(&render.camera, NULL, &render.frustum, TRUE);

	rasterizer_parameters.camera = window->rasterizer_camera;
	render_camera_build_frustum(&rasterizer_parameters.camera, NULL, &rasterizer_parameters.frustum, TRUE);

	rasterizer_parameters.rasterizer_target = 0;
	rasterizer_window_begin(&rasterizer_parameters);

	halo_screen_ui_offset(TRUE);
	render_menus(0, &window->rasterizer_camera.viewport_bounds);
	halo_screen_ui_offset(FALSE);
	bink_playback_render();

	{
		real progress;
		if (game_map_loading_in_progress(&progress))
		{
			screen_note_loading(); /* Halo 360 FPS: (for the performance overlay) */
			progress_bar_display(progress);
		}
	}

	rasterizer_window_end();
	profile_render_window_end();
	rasterizer_windows_end();
	rasterizer_frame_end();

	return;
}

void render_frame_present(
	const point2d *screenshot_index,
	struct bitmap_data *bitmap)
{
	rasterizer_present(bitmap, screenshot_index);

	return;
}

boolean render_location_visible(
	struct location *location)
{
	match_assert("c:\\halo\\SOURCE\\render\\render.c", 584, location->cluster_index>=0 && location->cluster_index<global_structure_bsp_get()->clusters.count);
	return TEST_FLAG(render.visible_cluster_flags[location->cluster_index>>5], location->cluster_index&31);
}

struct rendered_cluster *rendered_cluster_get(
	short rendered_cluster_index)
{
	/* (Halo 360 FPS draw-blocks: the walk's view, render or the camera early's copy, camera_early.h) */
	match_assert("c:\\halo\\SOURCE\\render\\render.c", 592, rendered_cluster_index>=0 && rendered_cluster_index<render_walk_view->rendered_cluster_count);
	return &render_walk_view->rendered_clusters[rendered_cluster_index];
}

/* ---------- Halo 360 FPS draw-parts: the window's passes as parts (game/source/drawing/draw_parts.h) */

/* what each cluster's decals took, by layer (four of them: the water's are drawn by the game's thread) */
static struct draw_part_costs render_decal_costs;

static void render_window_decals_of(
	short layer,
	long first,
	long count)
{
	long index;
	unsigned long before = draw_parts_now_ns();

	rasterizer_decals_begin(layer);
	for (index = first; index < first + count; index++)
	{
		short cluster_index = rendered_cluster_get((short)index)->cluster_index;
		unsigned long now;

		rasterizer_decals_draw(cluster_index);
		now = draw_parts_now_ns();
		if (layer != _decal_layer_water)
			draw_part_cost_note(&render_decal_costs, layer * MAXIMUM_CLUSTERS_PER_STRUCTURE + cluster_index, now - before);
		before = now;
	}
	rasterizer_decals_end();

	return;
}

static void render_window_decals_light(long first, long count) { render_window_decals_of(_decal_layer_light, first, count); }
static void render_window_decals_alpha_tested(long first, long count) { render_window_decals_of(_decal_layer_alpha_tested, first, count); }
static void render_window_decals_primary(long first, long count) { render_window_decals_of(_decal_layer_primary, first, count); }
static void render_window_decals_secondary(long first, long count) { render_window_decals_of(_decal_layer_secondary, first, count); }

/* a layer in its place: its parts, or drawn here */
static void render_window_decals(
	int kind,
	short layer)
{
	if (kind == NONE || !draw_parts_place(kind))
		render_window_decals_of(layer, 0, render.rendered_cluster_count);

	return;
}

static void render_window_structure_specular(
	long first,
	long count)
{
	structure_render_specular_lightmaps();
	structure_render_reflection_lightmap_masks();
	structure_render_reflection_mirrors();
	structure_render_reflections();

	return;
}

/* Halo 360 FPS draw-parts: the stencil modes this file sets (rasterizer_xbox.c, rasterizer_set_stencil_mode) */
enum
{
	_render_stencil_mode_none = 0,
	_render_stencil_mode_reject = 2
};

static void render_window_sky(long first, long count) { sky_behind_begin(); render_sky_draw(); sky_behind_end(); }
static void render_window_lightmaps(long first, long count) { structure_render_lightmaps(); }
static void render_window_structure_diffuse(long first, long count) { structure_render_diffuse_texture(); }
static void render_window_structure_transparent(long first, long count) { structure_render_transparent_geometry(); }
static void render_window_fog(long first, long count) { structure_render_fog(); }
static void render_window_lens_tests(long first, long count) { rasterizer_lens_flares_submit_occlusion_tests(); }
static void render_window_lens_flares(long first, long count) { film_bounds_begin(); rasterizer_lens_flares_draw(); film_bounds_end(); }
/* the HUD, and the screen's flash over it (a hit). (A part begins with the stencil test the weapon in the player's hands left on for
the passes after it: nothing of the HUD is hidden by the weapon) */
static void render_window_interface(
	long first,
	long count)
{
	rasterizer_set_stencil_mode(_render_stencil_mode_none);
	interface_draw_hud();
	rasterizer_screen_flash();

	return;
}

/* a pass that is one part */
static void render_window_add_pass(
	int kind,
	draw_part_proc proc)
{
	draw_part_add(kind, proc, 0, 0, draw_parts_kind_ns(kind));

	return;
}

static void render_window_add_decals(
	int kind,
	short layer,
	draw_part_proc proc)
{
	unsigned int costs[MAXIMUM_CLUSTERS_PER_STRUCTURE];
	short index, count = MIN(render.rendered_cluster_count, MAXIMUM_CLUSTERS_PER_STRUCTURE);

	for (index = 0; index < count; index++)
		costs[index] = draw_part_cost(&render_decal_costs,
			layer * MAXIMUM_CLUSTERS_PER_STRUCTURE + rendered_cluster_get(index)->cluster_index);
	draw_parts_cut(kind, proc, costs, count);

	return;
}

/* the state a window's parts begin with is this one, with what an earlier pass sets for all those after it: the weapon in
the player's hands is drawn before the other objects and leaves the stencil test on, so that nothing is drawn over it. (No
weapon drawn: the stencil is clear and the test lets everything through.) Found 2026-12-21 by the part check, which names whatever else a pass counts on */
static boolean render_window_begin_parts(
	void)
{
	boolean parts;

	/* (a field of view of its own for the weapon in the hand, display.viewmodel_fov, changes the cameras while the weapon is drawn, and every part
	reads those: then each pass is drawn in its place) */
	if (viewmodel_projection_would_apply())
		return FALSE;
	rasterizer_set_stencil_mode(_render_stencil_mode_reject);
	parts = draw_parts_begin();
	rasterizer_set_stencil_mode(_render_stencil_mode_none);

	return parts;
}

/* what waits for nothing that this window makes: the HUD, once the camera stands (it only reads what the step left it, unless a test has
put that back into the drawing: draw_reads.h). Out before anything else is prepared, while the other threads have nothing to do */
static void render_window_beside_parts(
	void)
{
	RW(hand_out, if (draw_reads_on(_draw_reads_hud_bit) && draw_reads_on(_draw_reads_motion_sensor_bit))
	{
		render_window_add_pass(_draw_part_interface, render_window_interface);
		draw_parts_hand_out_beside();
	})

	return;
}

/* the picture's beginning: the weapon in the player's hands (its marks in the stencil keep its pixels from everything after
it) and the level's first pass. Recorded, placed and shown to the graphics chip while this thread prepares the objects: until
2026-12-22 the chip began when everything had its place, two milliseconds later in a fight, and the late pictures of a fight
were late by one to three */
static void render_window_first_parts(
	void)
{
	RW(hand_out, render_first_person_weapon_add_part();
	render_window_add_pass(_draw_part_lightmaps, render_window_lightmaps);
	draw_parts_hand_out_first();)
	/* (and this thread draws on from what the passes in the parts would have left it) */
	rasterizer_set_stencil_mode(_render_stencil_mode_reject);
	RW(objects, draw_parts_place(_draw_part_first_person);)
	RW(lightmaps, draw_parts_place(_draw_part_lightmaps);)
	draw_parts_show();

	return;
}

/* every other pass from the sky to the fog, in the frame's order */
static void render_window_add_parts(
	void)
{
	render_window_add_pass(_draw_part_sky, render_window_sky);
	render_objects_add_parts();
	if (rasterizer_lens_flares_in_window())
		render_window_add_pass(_draw_part_lens_tests, render_window_lens_tests);
	render_object_shadows_add_parts();
	lights_add_parts(FALSE);
	render_window_add_decals(_draw_part_decals_light, _decal_layer_light, render_window_decals_light);
	render_window_add_decals(_draw_part_decals_alpha_tested, _decal_layer_alpha_tested, render_window_decals_alpha_tested);
	render_window_add_pass(_draw_part_structure_diffuse, render_window_structure_diffuse);
	render_window_add_decals(_draw_part_decals_primary, _decal_layer_primary, render_window_decals_primary);
	render_window_add_decals(_draw_part_decals_secondary, _decal_layer_secondary, render_window_decals_secondary);
	lights_add_parts(TRUE);
	render_window_add_pass(_draw_part_structure_specular, render_window_structure_specular);
	render_window_add_pass(_draw_part_structure_transparent, render_window_structure_transparent);
	render_window_add_pass(_draw_part_fog, render_window_fog);
	draw_parts_hand_out();

	return;
}

/* the surfaces' culling done (draw-blocks) */
static void render_window_culling_join(
	void)
{
	/* Halo 360 FPS draw-blocks (bit 0x2): the surface culling's block, if handed out, done from here */
	RW(mt_join, draw_mt_culling_join();)
	camera_early_check_culling();   /* (draw-blocks bit 0x10 with 0x100) */

	return;
}

/* the particles, which other threads moved since game_frame, are where they belong (particles.c), and their blocks of the
particles pass (draw-blocks bit 0x4) are handed out: done from here to the pass's place. (The pass's others, the weather above
all, are out since the window's beginning.) Where the window's drawing is in parts, after those the transparent queue waits for
have their place: the graphics chip can begin on the picture meanwhile. (Tried 2026-12-23, halo_dd95d: before them, as the list,
its groups and the pass are the picture's longest chain and the threads take what was handed out first. This thread then stood
0.27 ms less at the particles, a picture with a step in Two Betrayals' fight, and 0.2 ms more at the parts' end: the threads
are full either way; and the chip, which was at its limit there, got the objects later: 22 pictures late in place of none) */
static void render_window_start_particles(
	void)
{
	particles_update_finish();
	draw_mt_chunks_start_particles();

	return;
}

static void render_window(
	short local_player_index,
	const struct render_camera *camera,
	const struct render_frustum *frustum,
	const struct render_camera *rasterizer_camera,
	const struct render_frustum *rasterizer_frustum,
	short rasterizer_target,
	boolean has_mirror)
{
	struct rasterizer_window_begin_parameters parameters;

	profile_render_window_start(TRUE);
	/* Halo 360 FPS draw-blocks: the planted misses' place (HALO_XENON_DRAW_BLOCKS 0x200, 0x400; Mac tests only) */
	draw_blocks_window_begin();
	render.scene_index++;
	memset(&parameters, 0, sizeof(parameters));

	render.local_player_index = local_player_index;
	render.camera = *camera;
	render.frustum = *frustum;
	object_functions_set_for_render(TRUE);
	parameters.camera = *rasterizer_camera;
	parameters.frustum = *rasterizer_frustum;
	parameters.rasterizer_target = rasterizer_target;
	parameters.has_mirror = has_mirror;
	parameters.window_index = render.window_index;
	parameters.fog = render.fog;

	/* Halo 360 FPS draw-blocks (bit 0x10): the camera early's walk and culling, if its camera is this one */
	RW(visibility, if (!camera_early_take_walk()) { structure_visibility_compute(); camera_early_check_walk(); })
	RW(begin, player_effect_screen_flash_for_frame(local_player_index, &parameters.screen_flash);
	screen_note_flash(&parameters.screen_flash); /* Halo 360 FPS: (for the performance overlay) */
	rasterizer_window_begin(&parameters);)

	if (!bink_playback_in_progress())
	{
		/* Halo 360 FPS draw-parts (draw_parts.h): the passes from the sky to the fog recorded by several threads. What they
		read is made first, by this thread; then every pass and slice is handed out, and below each pass's parts are given
		their place in the frame. When there is no room for that, each pass is drawn in its place as it always was */
		boolean parts = render_window_begin_parts();

		if (parts)
			render_window_beside_parts();
		/* (the particles pass's weather, particle systems and trails begin here: they need the camera alone) */
		RW(sky, build_sprite_prepare_for_window();
		draw_mt_chunks_start();
		render_sky_prepare();)
		if (parts)
		{
			RW(first_person, first_person_weapon_render_update();)
			RW(lights_pre, lights_preprocess_scene();)
			render_window_culling_join();
			RW(structure_pre, structure_render_preprocess();)
			render_window_first_parts();
			RW(objects, render_objects_prepare();)
			RW(hand_out, render_window_add_parts();)
		}
		if (!SKY_BEHIND)
			RW(sky, if (!draw_parts_place(_draw_part_sky)) render_window_sky(0, 0);)
		if (!parts)
		{
			RW(first_person, first_person_weapon_render_update();)
			RW(lights_pre, lights_preprocess_scene();)
		}
		/* Halo 360 FPS (2026-12-22): in parts, the weapon in the player's hands and the level's first pass have their place by now
		(render_window_first_parts), and the other objects come after that: what a wall hides of them the graphics chip then
		leaves out before its pixels are worked out. The Xbox drew all objects before the level; which comes first does not show,
		each pixel is the nearest thing's */
		RW(objects, if (!parts) render_objects();)
		if (!parts)
		{
			render_window_culling_join();
			render_window_start_particles();
			RW(structure_pre, structure_render_preprocess();)
		}
		RW(lightmaps, if (!parts) structure_render_lightmaps();)
		RW(objects, if (parts) draw_parts_place(_draw_part_objects);)
		/* Halo 360 FPS: (where neither the objects nor the level hide it: sky_behind.h) */
		if (SKY_BEHIND)
			RW(sky, if (!draw_parts_place(_draw_part_sky)) render_window_sky(0, 0);)
		RW(lens_occlusion, if (!draw_parts_place(_draw_part_lens_tests)) rasterizer_lens_flares_submit_occlusion_tests();)
		RW(shadows, if (!draw_parts_place(_draw_part_shadows)) render_object_shadows();)
		RW(lights_diffuse, if (!draw_parts_place(_draw_part_lights_diffuse)) lights_render_diffuse();)
		RW(decals, render_window_decals(_draw_part_decals_light, _decal_layer_light);)
		RW(decals, render_window_decals(_draw_part_decals_alpha_tested, _decal_layer_alpha_tested);)
		RW(structure_diffuse, if (!draw_parts_place(_draw_part_structure_diffuse)) structure_render_diffuse_texture();)
		RW(decals, render_window_decals(_draw_part_decals_primary, _decal_layer_primary);)
		RW(decals, render_window_decals(_draw_part_decals_secondary, _decal_layer_secondary);)
		RW(lights_specular, if (!draw_parts_place(_draw_part_lights_specular)) lights_render_specular();)
		RW(structure_specular, if (!draw_parts_place(_draw_part_structure_specular)) render_window_structure_specular(0, 0);)
		RW(structure_transparent, if (!draw_parts_place(_draw_part_structure_transparent)) structure_render_transparent_geometry();)
		RW(fog, if (!draw_parts_place(_draw_part_fog)) structure_render_fog();)
		RW(post_rasterize, game_engine_post_rasterize_objects();)
		if (parts)
		{
			draw_parts_show();
			render_window_start_particles();
			/* (and what neither the picture's beginning nor the transparent queue waits for, after the particles: the threads
			take what was handed out first. Two Betrayals, 2026-12-22: this thread stood 3.8 ms a picture at the particles, whose
			blocks began when all the others had been taken) */
			draw_parts_hand_out();
			/* (the frame's sound work, main.c: the graphics chip and the other threads have theirs) */
			RW(sound, sound_render_due();)
		}
		/* (what the objects and the structure put in the transparent queue is in it from here on) */
		RW(wait_queue, draw_parts_wait(DRAW_PARTS_QUEUE);)
		RW(particles, if (!draw_mt_chunks_join())
		{
			draw_mt_chunks_in_place(0);
			weather_particle_systems_render();
			render_particles();
			particle_systems_render();
			render_contrails_normal();
			draw_mt_chunks_in_place(1);
		})
		RW(transparent_draw, film_bounds_window(); /* Halo 360 FPS: (what follows is only laid over the picture) */
		rasterizer_transparent_geometry_draw(TRUE);
		/* (draw-parts: the queue is sorted, and what is left of it is handed out in slices; the flares' tests are done, and their
		sprites go with it) */
		if (parts)
		{
			rasterizer_transparent_geometry_add_parts();
			if (rasterizer_lens_flares_in_window())
				render_window_add_pass(_draw_part_lens_flares, render_window_lens_flares);
			draw_parts_hand_out();
		})

		RW(decals, render_window_decals(NONE, _decal_layer_water);)

		RW(detail_objects, structure_render_detail_objects();)
		RW(transparent_draw, if (!draw_parts_place(_draw_part_transparent)) rasterizer_transparent_geometry_draw(FALSE);
		rasterizer_transparent_geometry_stop();)
		RW(fog_screen, film_bounds_begin_fog(); structure_render_fog_screen(); film_bounds_end();)
		RW(lens_draw, if (!draw_parts_place(_draw_part_lens_flares)) rasterizer_lens_flares_draw();
		rasterizer_lens_flares_draw_sun_glow();)
		/* port: the 3D view tone mapped (display.hdr) and antialiased
		(display.anti_aliasing), before the HUD and menus are drawn over it */
		RW(tone_map, if (rasterizer_target == _render_target_primary)
		{
			halo_screen_tone_map(
				rasterizer_camera->viewport_bounds.x0,
				rasterizer_camera->viewport_bounds.y0,
				rasterizer_camera->viewport_bounds.x1,
				rasterizer_camera->viewport_bounds.y1);
			halo_screen_anti_alias(
				rasterizer_camera->viewport_bounds.x0,
				rasterizer_camera->viewport_bounds.y0,
				rasterizer_camera->viewport_bounds.x1,
				rasterizer_camera->viewport_bounds.y1);
		})
		RW(interface, interface_draw_screen_effect();
		if (!draw_parts_place(_draw_part_interface)) render_window_interface(0, 0);
		/* (the menus draw letters too, on this thread) */
		draw_parts_wait(1ul << _draw_part_interface);)
		/* Halo 360 FPS: (the bars of a film that is paused, under the pause menu) */
		cinematic_render_behind_menu();
		/* port: the view's menus centred in it (a quarter's are 320 wide) */
		halo_screen_ui_offset_view(rasterizer_camera->viewport_bounds.x1 - rasterizer_camera->viewport_bounds.x0);
		RW(ui, render_menus(local_player_index, &rasterizer_camera->viewport_bounds);)
		halo_screen_ui_offset(FALSE);
	}

	RW(wait_parts, draw_parts_end();)   /* (draw-parts: every part is recorded) */
	/* (and a window that drew no structure: a film) */
	draw_mt_culling_join();
	draw_mt_chunks_join();
	RW(end, bink_playback_render();
	render_camera_debug_frustum(&render.camera, &render.frustum);
	render_debug();
	editor_render();
	rasterizer_debug_draw();
	rasterizer_window_end();)
	profile_render_window_end();
	object_functions_set_for_render(FALSE);

	return;
}

/* Halo 360 FPS draw-blocks (game/source/drawing/camera_early.c): the player window's camera (its z_far by the fog) and
frustums, as render_player_frame always made them, into `render_walk_view` (render, or the camera early's copy when its
block calls this) */
void render_player_view(
	struct render_window *window,
	const point2d *screenshot_combined_index,
	real_rectangle2d *frustum_bounds,
	struct render_frustum *frustum,
	struct render_frustum *rasterizer_frustum)
{
	struct render_camera *camera = &window->render_camera;
	struct render_globals *view = render_walk_view;

	structure_visibility_find_camera(camera);
	view->fog.runtime_flags = 0;
	scenario_get_atmospheric_fog(
		window->local_player_index,
		(word)view->visible_sky_index,
		&camera->position,
		&view->fog);
	structure_get_planar_fog((short)view->cluster_index, &view->fog);

	if (view->fog.atmospheric_maximum_distance != 0.0f &&
		view->visible_sky_index == NONE &&
		view->fog.planar_maximum_distance > view->fog.atmospheric_maximum_distance)
	{
		view->fog.planar_maximum_distance = view->fog.atmospheric_maximum_distance;
	}

	if (view->fog.atmospheric_maximum_density == 1.0f &&
		view->fog.atmospheric_maximum_distance != 0.0f)
	{
		window->render_camera.z_far = MIN(
			window->render_camera.z_far,
			view->fog.atmospheric_maximum_distance);
	}

	if (view->fog.planar_mode == _render_planar_fog_mode_fully_fogged &&
		view->fog.planar_maximum_distance != 0.0f)
	{
		window->render_camera.z_far = MIN(
			window->render_camera.z_far,
			view->fog.planar_maximum_distance);
	}

	if (window->render_camera.z_far <= window->render_camera.z_near)
	{
		if (!render_invalid_fog_warning_displayed)
		{
			error(2, "### ERROR something is wrong with the fog in the sky tag or the fog tag");
			render_invalid_fog_warning_displayed = TRUE;
		}

		window->render_camera.z_far = window->render_camera.z_near + 0.01f;
	}

	match_assert(
		"c:\\halo\\SOURCE\\render\\render.c",
		187,
		!memcmp(&window->render_camera.viewport_bounds,
			&window->rasterizer_camera.viewport_bounds,
			sizeof(rectangle2d)));
	match_assert(
		"c:\\halo\\SOURCE\\render\\render.c",
		188,
		!memcmp(&window->render_camera.window_bounds,
			&window->rasterizer_camera.window_bounds,
			sizeof(rectangle2d)));

	render_camera_build_frustum_bounds(camera, frustum_bounds);

	if (screenshot_combined_index != NULL)
	{
		long tile_count;

		tile_count = global_screenshot_count * global_screenshot_size;
		if (tile_count > 0)
		{
			real tile_width;
			real tile_height;
			real_rectangle2d adjusted_bounds;

			tile_width = (frustum_bounds->x1 - frustum_bounds->x0) / (real)tile_count;
			tile_height = (frustum_bounds->y1 - frustum_bounds->y0) / (real)tile_count;
			adjusted_bounds.x0 =
				(real)screenshot_combined_index->x * tile_width + frustum_bounds->x0;
			adjusted_bounds.y0 =
				(real)(tile_count - screenshot_combined_index->y - 1) * tile_height + frustum_bounds->y0;
			adjusted_bounds.x1 = adjusted_bounds.x0 + tile_width;
			adjusted_bounds.y1 = adjusted_bounds.y0 + tile_height;
			*frustum_bounds = adjusted_bounds;
		}
	}

	render_camera_build_frustum(camera, frustum_bounds, frustum, TRUE);
	render_camera_build_frustum(
		&window->rasterizer_camera,
		frustum_bounds,
		rasterizer_frustum,
		TRUE);
}

static void render_player_frame(
	struct render_window *window,
	const point2d *screenshot_combined_index)
{
	struct render_camera *camera;
	boolean has_mirror;
	real_rectangle2d frustum_bounds;
	struct render_frustum frustum;
	struct render_frustum rasterizer_frustum;
	struct render_mirror mirror;

	camera = &window->render_camera;
	has_mirror = FALSE;
	render_player_view(window, screenshot_combined_index, &frustum_bounds, &frustum, &rasterizer_frustum);

	if (main_get_window_count() == 1)
	{
		if (structure_visibility_find_mirror(camera, &frustum, &mirror))
		{
			short saved_cluster_index;
			struct render_camera mirror_camera;
			struct render_frustum mirror_frustum;

			saved_cluster_index = (short)render.cluster_index;
			match_assert("c:\\halo\\SOURCE\\render\\render.c", 225, window->render_camera.viewport_bounds.x0==0);
			match_assert("c:\\halo\\SOURCE\\render\\render.c", 226, window->render_camera.viewport_bounds.y0==0);
			match_assert("c:\\halo\\SOURCE\\render\\render.c", 227, window->render_camera.viewport_bounds.x1==RASTERIZER_TARGET_RENDER_PRIMARY_WIDTH);
			match_assert("c:\\halo\\SOURCE\\render\\render.c", 228, window->render_camera.viewport_bounds.y1==RASTERIZER_TARGET_RENDER_PRIMARY_HEIGHT);

			render_camera_mirror(camera, &mirror, &mirror_camera);
			render_camera_build_frustum(
				&mirror_camera,
				&frustum_bounds,
				&mirror_frustum,
				TRUE);

			rasterizer_profile_enable(FALSE);
			render.cluster_index = mirror.cluster_index;
			render_window(
				NONE,
				&mirror_camera,
				&mirror_frustum,
				&mirror_camera,
				&mirror_frustum,
				_render_target_secondary,
				FALSE);
			render.cluster_index = saved_cluster_index;
			rasterizer_profile_enable(TRUE);
			has_mirror = TRUE;
		}
	}

	render_window(
		window->local_player_index,
		camera,
		&frustum,
		&window->rasterizer_camera,
		&rasterizer_frustum,
		_render_target_primary,
		has_mirror);

	return;
}

void render_frame(
	struct render_window *windoze,
	short window_count,
	const point2d *screenshot_page_index,
	const point2d *screenshot_index,
	struct bitmap_data *screenshot_bitmap,
	real time_delta_since_tick_sec)
{
	struct rasterizer_frame_begin_parameters parameters;
	short window_index;
	struct render_window *window;
	point2d screenshot_combined_index;

	render.frame_index++;
	render.time_delta_since_tick_sec = time_delta_since_tick_sec;
	memset(&parameters, 0, sizeof(parameters));
	/* continuous between ticks (render_interpolation.c) */
	parameters.game_time_sec = render_interpolation_game_time_sec(game_time_get());
	rasterizer_frame_begin(&parameters);
	rasterizer_windows_begin();

	for (window_index = 0; window_index < window_count; window_index++)
	{
		long window_type;

		window = &windoze[window_index];
		render.window_index = window_index;
		if (window->console_window)
		{
			window_type = 0;
		}
		else if (window->local_player_index != NONE)
		{
			if (screenshot_index != NULL && screenshot_page_index != NULL)
			{
				screenshot_combined_index.x =
					screenshot_page_index->x * global_screenshot_size + screenshot_index->x;
				screenshot_combined_index.y =
					screenshot_page_index->y * global_screenshot_size + screenshot_index->y;
			}

			render_player_frame(
				window,
				screenshot_index != NULL ? &screenshot_combined_index : NULL);
			continue;
		}
		else
		{
			window_type = 1;
		}

		render_nonplayer_frame(window, window_type);
	}

	halo_screen_ui_offset(TRUE);
	progress_bar_eachframe();
	halo_screen_ui_offset(FALSE);
	rasterizer_windows_end();
	rasterizer_frame_end();

	return;
}

/* ---------- private code */
