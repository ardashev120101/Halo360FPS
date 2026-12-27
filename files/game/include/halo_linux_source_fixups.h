/*
HALO_LINUX_SOURCE_FIXUPS.H

The port's functions that the game's sources call, declared for them.
*/

#ifndef __HALO_LINUX_SOURCE_FIXUPS_H
#define __HALO_LINUX_SOURCE_FIXUPS_H

/* Discard measured listener motion at camera cuts and lifecycle boundaries
(source/sound/sound_manager.c). NONE resets every local listener. */
void sound_listener_motion_reset(short local_player_index);

/* MCC weapon-deletion notification (game/source/other_maps/mcc_first_person.inl). */
void mcc_first_person_weapon_deleted(long weapon_index);

/* frames between the 30 Hz ticks (game/source/drawing/render_interpolation.c);
the platform layer reads the display.interpolation setting */
struct observer_result;
struct render_camera;
struct real_matrix4x3;
union real_point3d;
int halo_interpolation_enabled(void);
float game_time_get_tick_fraction(void);
void render_interpolation_tick(void);
void render_interpolation_reset(void);
void render_interpolation_frame_begin(void);
void render_interpolation_frame_end(void);
float render_interpolation_fraction(void);
struct real_matrix4x3 *render_interpolation_object_node_matrices(long object_index);
/* a point on an object (a nav marker's), moved to where the frame draws it */
void render_interpolation_object_point(long object_index, union real_point3d *point);
struct observer_result const *render_interpolation_camera(short local_player_index,
	struct observer_result const *observer);
void render_interpolation_first_person(short local_player_index, long weapon_index, long animation_graph_index,
	struct real_matrix4x3 *node_matrices, short node_count, struct render_camera const *camera);
void render_interpolation_first_person_cut(short local_player_index);
float render_interpolation_game_time_sec(long ticks);

/* the drawing's side (Halo 360 FPS, coarse split piece 5; render_interpolation.c): what the game's step
and a frame's drawing would otherwise share outside the game's state is kept twice, [0] the game's
thread's and [1] the drawing's. halo_draw_side: 1 for code run as a drawing job while that is on, else 0
(always 0 with the settings off: the console's HALO_XENON_SPLIT_DRAW=2, elsewhere the test setting
HALO_DRAW_SIDE_TEST=1, which runs the jobs on the game's own thread with the drawing's statics;
HALO_DRAW_SIDE_TEST=2 is 1 without the drawing's own random sequence, halo_draw_side_random, so that
the run's state and pictures must equal a run's with the setting off) */
int halo_draw_side(void);
/* (Halo 360 FPS tick-mt, game/source/scheduler/tick_jobs.c; from the bus branch) the side of the calling thread for state
kept once a thread: 0 the game's, 1 the drawing's, 2 to 8 the scheduler's threads (1 + the slot, job_sched.h) while
they run the tick's jobs; HALO_SIDES of them */
int halo_side(void);
/* (tick-mt) halo_side for one kind of per-side state (1 object marks, 2 structure cluster marks, 4 the collision
log, users and timers): the side, or 0 when HALO_XENON_TICK_MT_SIDES_MASK leaves that kind out (bisecting) */
int halo_side_of_slow(int kind);
/* (Halo 360 FPS tick-graph, 2026-12-18) asked in the collision log's and the marks' inner loops: with no jobs phase
running and the drawing's side off every thread is on side 0, and one load says so. halo_tg12 with every setting off
spent about 4 ms a frame more in the tick than the default, tick-mt alone 5;
the three nested calls behind each of these questions are the first suspect */
extern int halo_sides_any;
#ifdef HALO_XENON
/* (2026-12-21) And with blocks running, the answer without a call: in a30's fight these questions, asked in every step of a
ray, were 0.9 ms of the game's thread's frame after thread-local variables had become real ones (3.9 before).
halo_sides_any: 0 every thread is on side 0; 1 only blocks of the scheduler run, and a thread is on the side of the block
it runs, halo_side_here (1 + its slot; 0 outside a block and on the game's thread); 2 anything else (the test of sides in
order, the old split drawing): halo_side_of_slow, which has the whole rule (halo_side_rule.h) */
extern __thread int halo_side_here;
extern int halo_side_kinds;
#define halo_side_of(kind) (!halo_sides_any ? 0 : halo_sides_any == 1 ? (halo_side_kinds & (kind) ? halo_side_here : 0) : \
	halo_side_of_slow(kind))
#else
#define halo_side_of(kind) (halo_sides_any ? halo_side_of_slow(kind) : 0)
#endif
#define HALO_SIDES 9
int halo_draw_side_random(void);
/* (whether the drawing's side has its own random sequence at all, asked from either side) */
int halo_draw_side_random_on(void);
int halo_draw_side_on(void);
void halo_draw_side_job(int begin);
/* the game's thread, before it hands a frame's drawing over: the drawing's side's copies brought up to
date (the interpolation's snapshots, render_interpolation.c; nothing with the drawing's side off) */
void render_interpolation_hand_over(void);

/* whether the map being loaded, by the name it was loaded by, is a
downloaded one, whose scripts may call and set less: one map sharing
downloaded, or one game.downloaded_maps names (game/source/online/map_share.c) */
int map_share_map_downloaded(char const *map_name);

/* an IP address as the log may show it: a public one as a tag of the run's,
never whole (game/source/platform/network/log_address.c, log_address.h) */
const char *log_address(const unsigned char *bytes, int length, int port, char *text, int size);

/* Halo 360 FPS: a small file's first size bytes, in one go; how many of them
there were, or -1 without such a file (game/source/platform/files/xbox_files.c) */
long halo_read_file(const char *file_name, void *bytes, unsigned long size);

/* the port's menus' screen for one of ui.map's, by name, else the name
(game/source/menus/menu_tags.c) */
char const *pc_menus_screen(char const *name);
/* debug.fixed_step: a game of this machine alone runs a tick a frame
(game/source/platform/system/port_config.c; game_time.c, main.c) */
int halo_fixed_step(void);
/* the Custom Edition tag cache window, or NULL unless the
game.custom_edition setting reserved it (game/source/platform/system/xbox_memory.c) */
void *halo_custom_edition_tag_cache(void);
/* where Halo PC keeps the channels of the pixels a Custom Edition bitmap
just arrived at (an enum custom_edition_channel_order,
game/source/other_maps/cache_file_formats.h), which the renderer then samples in
this build's order; forgotten together when the map goes
(game/source/platform/graphics/xbox_textures.c) */
void halo_custom_edition_texels_channels(const void *texels, unsigned char channel_order);
void halo_custom_edition_texels_forget(void);
void halo_custom_edition_hud_meter(int active);
/* whether a Halo Custom Edition map's multiplayer vehicles are chosen by
their placements' spawn flags, as in retail Halo, and whether a vehicle
placement is placed in the running game
(game/source/other_maps/custom_edition_objects.c) */
struct scenario_object_datum;
unsigned char custom_edition_vehicles_by_placement(void);
unsigned char custom_edition_vehicle_placement_allowed(struct scenario_object_datum const *placement);

/* the width of the screen the game draws, 480 lines tall: the device's or
the display's shape, or 640 (game/source/platform/graphics/d3d8_gl.c) */
long halo_screen_width(void);
/* the screen's pixels to the Xbox's one (game/source/platform/graphics/d3d8_gl.c) */
float halo_screen_scale(void);
/* takes up a new width between frames (F11); returns the width */
long halo_screen_commit(void);
/* Halo 360 FPS: how far from the middle each of the loading screen's four
looks at the front buffer is, across or down, in texels of 640 by 480, to
make the picture as much softer as offset does with a front buffer of that
size (game/source/platform/graphics/d3d8_gl.c; xbox360/graphics/xenon_d3d_last.inl) */
float halo_front_buffer_spread(float offset, int down);
/* Halo 360 FPS: whether the front buffer holds the picture before this one, or
black where there was none; 0: anything */
int halo_front_buffer_kept(void);
/* the loading screen's two draws come now, or are done (the console has pixel programs of its own for them) */
void halo_loading_screen_draws(int now);
/* the shadow maps' pixels for each of their 128 texels each way, a power of
two (display.shadow_resolution) */
long halo_shadow_map_scale(void);
/* how many times a model's size in the 480-line screen's pixels to measure
it at (display.model_detail, source/models/models.c): level nonzero, to
choose its level of detail, otherwise whether it is drawn */
float halo_model_detail_scale(int level);
/* whether display.model_detail is "stock" (game/source/platform/graphics/d3d8_gl.c), for
each permutation's level (game/source/drawing/model_detail.c) */
int halo_model_detail_stock(void);
/* while TRUE, drawing shifts right to center 640-column layouts */
void halo_screen_ui_offset(unsigned char centered);
/* the same for a player's view of a split screen (its width): a half
screen's 640 columns are centred as the screen's, a quarter's 320 in the
quarter; the shift in effect */
void halo_screen_ui_offset_view(long view_width);
long halo_screen_ui_offset_current(void);
/* (game/source/menus/menu_functions.c, for source/interface/ui_widget.c) the
network lobby, which reads every controller's events however many players
there are: another controller's START joins it, a player's B leaves it (its
handlers know each controller), where a screen of player 1's would read
theirs alone; and ADD PLAYER's screen, whose quarters are each a
controller's: the screen takes every controller's events, its widgets their
own controller's alone */
struct widget_instance;
unsigned char pc_menu_screen_reads_every_controller(struct widget_instance const *widget);
unsigned char pc_menu_screen_routes_by_controller(struct widget_instance const *widget);
/* names a model lighting vertex program, whose draws can be lit for each
pixel (game/source/platform/graphics/d3d8_gl.c, display.per_pixel_lighting) */
void halo_vertex_shader_lighting(unsigned long handle);
/* display.anti_aliasing's pass over a window's 3D view, before the HUD and
menus (source/render/render.c): the window's bounds on the screen */
void halo_screen_anti_alias(short x0, short y0, short x1, short y1);
/* display.hdr's tone mapping of a window's 3D view, before its
anti-aliasing (source/render/render.c) */
void halo_screen_tone_map(short x0, short y0, short x1, short y1);
/* network.client_timeout_seconds, in milliseconds (game/source/platform/system/port_config.c) */
unsigned long network_client_timeout_milliseconds(void);
/* a dedicated server (halo --server: port/linux/src/server_mode.c,
game/source/online/server_director.c; docs/dedicated_server.md): whether this
run is one; its start, before the game's (shell_xbox.c); its frames' pace
(main.c); the game's fatal error ended with (main.c); and the console's
output, which it logs and captures for its commands' replies (terminal.c) */
int halo_server_mode(void);
void server_mode_start(void);
void server_mode_pace_frame(void);
void server_fatal(char const *text);
void server_console_output(const char *text);
/* ... whether debug.txt's lines go to the standard error too
(server.log_debug_echo: errors.c) */
int halo_server_debug_echo(void);
/* ... the level its rotation plays next, NULL if none (game_engine.c) */
char const *server_director_first_level(void);
/* the deflection of a stick (0 the left, 1 the right) read as none, of
32767: input.left_stick_dead_zone and input.right_stick_dead_zone, else the
game's own (game/source/platform/input/xinput_sdl.c) */
short halo_stick_dead_range(short stick);
/* the mouse in the menus (source/interface/ui_widget.c) */
#include "halo_ui_pointer.h"
/* the debug camera's mouse and keys (source/camera/director.c): whether the
middle button, R and F are held, and the wheel's notches since the last call
(game/source/platform/input/xinput_sdl.c) */
int halo_linux_debug_camera_input(int *middle, int *up, int *down, float *wheel);

#endif
