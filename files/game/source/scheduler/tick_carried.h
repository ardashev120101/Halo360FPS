/*
TICK_CARRIED.H

Halo 360 FPS tick-mt (2026-12-22): what a unit carries is updated in its carrier's job (tick_carried.c). A list of the objects
phase's roots is made: _begin, _note for each object that would stand in it, _give once it is complete; the jobs then ask a
place of the list what goes with it.
*/

#ifndef __TICK_CARRIED_H
#define __TICK_CARRIED_H

struct object_header_datum;

/* a new list is being made, of at most so many roots */
void tick_carried_begin(int most_roots);

/* an object that would stand in the list as a root: 1 when a unit carries it, noted here instead */
int tick_carried_note(struct object_header_datum const *header, long object_index);
int tick_carried_count(void);

/* the list is complete: each noted one goes with its carrier's root; one whose carrier has no turn in the list is added to
it. The list's count now */
int tick_carried_give(long *roots, int root_count);

/* what goes with a place of the list, by index: the first, and the one after it (absolute indices, -1: no more) */
short tick_carried_first(int place);
short tick_carried_next(short absolute_index);

#endif
