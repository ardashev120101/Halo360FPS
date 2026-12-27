/*
CAMERA_EARLY.H

Halo 360 FPS draw-blocks item 3 (2026-12-18), HALO_XENON_DRAW_BLOCKS bit
0x10 (draw_blocks.h), off by default: the camera early. At the end of the frame's last tick, its camera effect (a shot's
or a blast's shake) made last, the game's thread copies what the drawn camera is made from (the player's
director and observer, the interpolation's camera snapshots, the head of `render`) and hands out one block. That block
makes a second copy of the drawn camera from those copies (the director's first-person camera and the observer's
update run on the copies; the tick and the sound keep reading theirs, untouched), the window's camera and frustum as
render_player_frame makes them, and then the portal walk and the surface culling into a copy of `render`'s walk
fields (render_walk_view). The drawing joins it at its start and, at the player's window, takes the copy's walk and
culling in place of its own only if its camera, frustum and leaf are the same bytes as the block's; otherwise it
walks as before. So the picture is the same either way; the gain is the walk and the culling off the game's thread, done
beside what it does between the tick and the drawing.

Check (0x100): the copy's walk and culling are compared with the drawing's own (done anyway): a difference is a
FAULT. Planted miss (0x1000): the copy is taken whatever the drawing's camera is (with the check: FAULT lines).
*/
#ifndef __CAMERA_EARLY_H
#define __CAMERA_EARLY_H

struct render_globals;

/* the walk's and the culling's view of `render` (structure_visibility.c, structure_culling.c, render.c's
rendered_cluster_get and render_player_view): &render, or the block's copy while the block walks. Only one walk runs at
a time: the block's ends before the drawing starts (camera_early_drawing_begin waits for it) */
extern struct render_globals *render_walk_view;
/* the block's copy */
extern struct render_globals render_walk_early;
/* structure_visibility.c: its own globals' copy (to_early 1: the game's to the block's; 0: back), and the check */
void structure_visibility_early_copy(int to_early);
int structure_visibility_early_differs(struct render_globals const *early);

/* the main loop, before game_time_update: this frame's time step (as director_update and observer_update get it) */
void camera_early_frame_begin(float seconds);
/* game_time_update, after a tick's camera effect is made (game's thread): the block handed out on the frame's last tick */
void camera_early_after_shake(void);
/* game_tick, before the objects phase: the planted miss's place (0x1000) */
void camera_early_before_objects(void);
/* the main loop, at the drawing's start (game's thread): the block waited for */
void camera_early_drawing_begin(void);
/* draw_blocks_frame_end (the frame's graph closed) */
void camera_early_frame_end(void);
/* render_window, in place of structure_visibility_compute (game's thread): 1 the block's walk and culling taken */
int camera_early_take_walk(void);
/* render_window, after the walk and after the culling's join (check 0x100): the block's copy compared */
void camera_early_check_walk(void);
void camera_early_check_culling(void);

/* the block's own thread while it runs (the observer's and the walk's copies answer it); 0 everywhere else */
int camera_early_here(void);
/* the block is walking (draw_mt_culling.c: the culling done in place, not handed out) */
int camera_early_walking(void);

/* (any thread) a write to the texture or sound caches (lruv_block_new, predicted_resources_precache): on the block's
thread it is a FAULT, counted and logged. The block only reads; the caches are the game's thread's (the crash of job db3,
2026-12-19: the block's observer precached a new cluster's textures while the game's thread's own observer did) */
void camera_early_cache_write(const char *what);

/* a line of counts (draw_blocks_lines) */
void camera_early_line(void);

#endif
