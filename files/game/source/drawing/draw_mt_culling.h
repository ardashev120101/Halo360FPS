/*
DRAW_MT_CULLING.H

Halo 360 FPS (2026-12-16; since 2026-12-19 only the culling's two places, draw_mt_culling.c): the structure's surface
culling asked for after the portal walk (in place, or draw-blocks' block) and joined before structure_render_preprocess.
*/
#ifndef __DRAW_MT_CULLING_H
#define __DRAW_MT_CULLING_H

struct structure_bsp;

/* in place of structure_culling_traverse (structure_visibility_compute): TRUE when the surfaces are culled
or will be by the join, FALSE when the game's own walk is to do it (as structure_culling_traverse) */
int draw_mt_culling_traverse(struct structure_bsp *structure);
/* render.environment_surface_* complete from here (render_window, before structure_render_preprocess and at its end) */
void draw_mt_culling_join(void);

#endif
