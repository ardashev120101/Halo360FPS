/*
HALO_SIDE_RULE.H

Halo 360 FPS (draw-reads): the one rule for which side a thread's
per-side state is (halo_side, tick_jobs.c), for tick blocks and drawing blocks alike. A block run by a scheduler loop
(slot 1 and up) is on side 1 + its slot while blocks of either kind may run; the game's thread (slot 0, or no slot)
keeps the drawing's side as before (0, or 1 for the old split drawing's side). A slot runs one block at a time and a
block marks begin and end inside one call, so a slot's tick and drawing blocks share its side.
*/
#ifndef __HALO_SIDE_RULE_H
#define __HALO_SIDE_RULE_H

/* (the small tests on the Mac compile this without the game's prefix, which says it for the game) */

static inline int halo_side_rule(int tick_blocks_running, int draw_blocks_running, int slot, int draw_side)
{
	if (tick_blocks_running || draw_blocks_running)
	{
		if (slot > 0)
			return 1 + slot;
	}
	return draw_side;
}

#endif
