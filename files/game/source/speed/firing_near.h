/*
FIRING_NEAR.H

Halo 360 FPS (2026-12-21): for each firing position of an encounter, which groups have a position within 4 units' walk of
it, kept from the first time it is asked until another part of the level is loaded.

An actor whose target is out of sight looks for a place to search (the evaluation "pursue", asked while it chooses the
actions uncover and search), and asks of every position whether one of its squad's fighting positions is that near
(source/ai/actor_firing_position.c, actor_nearby_firing_positions): a path search each, 75 in a30's cliff fight, 4.6 to
10.2 ms of one think. The answer hangs on the positions and the level's
surfaces alone: that search ignores broken surfaces, has no destination (so the actor's size is not asked) and nothing
that attracts or repels. Which groups the actor may use is asked of the kept answer, so it is the same as before.
*/
#ifndef __FIRING_NEAR_H
#define __FIRING_NEAR_H

/* (scenario.c) a part of the level is loaded: nothing is known yet; and before its tags go away */
void firing_near_structure_bsp_loaded(
	void);
void firing_near_dispose(
	void);

/* the groups near a position, a bit each (FLAG(group_index)). FALSE: not kept (no memory, or a group past the bits): the
long way is asked. Any thread may ask: two that find the same place empty write the same answer */
boolean firing_near_groups(
	long encounter_index,
	short position_index,
	unsigned long *groups);

#endif
