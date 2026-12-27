/*
DRAW_VIEW.H

Halo 360 FPS (2026-12-16, job system, the particles' chunks): the cameras the
particles pass reads, copied when its jobs are handed over (right after the culling's join), so the jobs can run
beside the passes that change the cameras for a while (the view-model projection in objects, shadows and lens
occlusion) and read the values the pass would have read in its own place. The pass's files (render_particles.c,
render_contrails.c, render_sprite.c, particle_systems.c, weather_particle_systems.c, rasterizer_xbox_dynavobgeom.c)
include this header after all others: their `render` and `global_window_parameters` then mean the copy on a job of
the pass, the real ones anywhere else. The copy holds render's head (frame_index .. visible_sky_index): those files
read only fields of the head. At the pass's own place the
copy is compared with the real ones (draw_view_compare): a difference is counted and named.
*/
#ifndef __DRAW_VIEW_H
#define __DRAW_VIEW_H

struct render_globals;
struct rasterizer_window_begin_parameters;

struct render_globals *draw_view_render(void);
struct rasterizer_window_begin_parameters *draw_view_window(void);
/* the game's thread: copy now (1), forget (0) */
void draw_view_take(int take);
/* the game's thread, where the pass stands: the number of bytes that differ from the copy (0: the jobs read what the
pass would have), the first one's offset in *where (render's head, or 100000 + the window's) */
long draw_view_compare(long *where);

#ifndef DRAW_VIEW_NO_MACROS
#define render (*draw_view_render())
#define global_window_parameters (*draw_view_window())
#endif

#endif
