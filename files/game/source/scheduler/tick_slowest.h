/*
TICK_SLOWEST.H

Halo 360 FPS (2026-12-22): every tick whose objects phase (objects_update) takes much longer than usual gets a line in the
log that takes it apart. The "tick jobs" lines say what ten seconds were like on average; the single phase that makes a
picture late (Two Betrayals: 9 to 19 ms over the others, once in some ten seconds) is not to be seen in them.

The phase is measured in laps: each call ends the lap before. An item (an object made, a blow dealt) is a lap of its own,
and each step's longest item is named. For the game's thread; outside objects_update the calls do nothing.
*/
#ifndef __TICK_SLOWEST_H
#define __TICK_SLOWEST_H

enum
{
	_slowest_clusters = 0,          /* objects made active and inactive: the players see other clusters than before */
	_slowest_decals,                /* those clusters' decals made and let go */
	_slowest_list,                  /* the roots' list, and the jobs' phase begun */
	_slowest_jobs,
	_slowest_applied,               /* what the jobs left for the game's thread: tick_jobs.c's steps, in its order */
	_slowest_damage = _slowest_applied + 5,
	_slowest_hits = _slowest_applied + 9,
	_slowest_riders = _slowest_applied + 11,   /* the riders, and the roots made active meanwhile */
	_slowest_lines,                 /* the log's lines, once in ten seconds */
	_slowest_new,                   /* objects made this tick: their first update */
	_slowest_deleted,
	_slowest_rest,
	_slowest_garbage,
	NUMBER_OF_SLOWEST_STEPS
};

void tick_slowest_begin(void);
/* the time since the last call was this step's */
void tick_slowest_lap(int step);
/* the same, and it was one item: definition_index says which (a tag's index, or NONE) */
void tick_slowest_item(int step, long definition_index);
void tick_slowest_end(void);

#endif
