/*
TICK_BESIDE.H

Halo 360 FPS tick-mt (2026-12-22): soldiers who stand in one place are updated one after another, in one job; and so are the devices of a group that a machine turns by itself
(since 2026-12-25; tick_beside.c).
*/

#ifndef __TICK_BESIDE_H
#define __TICK_BESIDE_H

/* a list of the objects phase's roots is complete: who of them stands in another's place, or goes by what another turns. most: the roots there is ever room for */
void tick_beside_find(long const *roots, int count, int most);

/* the place of the list whose job has this one's turn: its own, or that of the first of those who belong together */
int tick_beside_first(int place);

/* the one whose turn comes after it in that job (a place of the list), -1: no more */
int tick_beside_next(int place);

/* whether two roots (absolute indices) of the last list stand in one place and have their turns in one job: what the first did is seen by the second, as in
the original loop, and not only once the phase is over (tick_job_owns). (Devices do not ask: they look at nothing of each other's but their group, tick_was.c) */
int tick_beside_together(short root, short other);

/* the list's turns are over: the next phase, the soldiers' thinks, has none of it (a think's soldier is his own, whoever stood beside him) */
void tick_beside_forget(void);

/* a line in the log when there were any since the last */
void tick_beside_line(void);

#endif
