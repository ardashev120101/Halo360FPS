/*
DRAW_MT_CULLING.C

Halo 360 FPS (2026-12-16 as draw-mt's job on its helper thread; since 2026-12-19 only the places the surface culling is
asked for and joined): structure_visibility_compute asks draw_mt_culling_traverse in place of
structure_culling_traverse, and render_window joins before structure_render_preprocess. The camera early's walk (camera_early.c,
draw-blocks bit 0x10) has blocks of its own after it, or culls in place, into its copy; draw-blocks' culling block (bit 0x2,
draw_blocks_culling.c) hands
the culling out to the frame's graph; else it is done here, in place, as the game always did. (Draw-mt's helper thread,
HALO_XENON_DRAW_MT, went 2026-12-19.)
*/
#include "cseries/cseries.h"
#include "render/render.h"
#include "structures/structure_bsp_definitions.h"
#include "draw_mt_culling.h"
#include "draw_blocks.h"
#include "camera_early.h"
#include "structure_culling.h"

int draw_mt_culling_traverse(struct structure_bsp *structure)
{
	int result;

	/* (draw-blocks bit 0x10: the camera early's block may hand nothing out: blocks that came with it do the culling after its
	walk, or else it culls in place; either way into its copy) */
	if (camera_early_walking())
		return draw_blocks_culling_follow_begin(structure) ? TRUE : structure_culling_traverse(structure);
	/* (draw-blocks bit 0x2: a block of the frame's graph) */
	if (draw_blocks_culling_traverse(structure, &result))
		return result;
	return structure_culling_traverse(structure);
}

void draw_mt_culling_join(void)
{
	draw_blocks_culling_join();
}
