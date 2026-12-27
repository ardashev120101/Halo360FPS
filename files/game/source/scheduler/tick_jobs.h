/*
TICK_JOBS.H

Halo 360 FPS tick-mt (2026-12-17): the game step's objects phase as jobs, one
per root object with everything attached to it. HALO_XENON_TICK_MT (off unless set):
  0  off: objects_update as today
  1  the same order on the game's thread, each root's update timed as a job (per object type: jobs, mean and longest;
     the largest job a tick), a line every 10 seconds ("tick jobs: ..."): the per-job times the design's gain model
     lacks, and the plumbing for 2
  2  the roots listed at the pass's start, each re-checked when its turn comes (still there, active, not being made,
     still a root). Alone they run in order on the game's thread, checked against 0 for equal state; with
     HALO_XENON_TICK_SCHED=1 and HALO_XENON_TICK_MT_UNSAFE=1, the console's own settings, as blocks of the frame's
     scheduler (job_sched.h), on six threads
*/

#ifndef __TICK_JOBS_H
#define __TICK_JOBS_H

int tick_objects_mode(void);

/* the update objects_update_passes calls for each root: the given one, timed when the mode is on */
boolean (*tick_objects_job(boolean (*update)(long object_index)))(long object_index);

/* mode 2: objects_update_passes' work from a list of roots (see above); the riders after it, in order */
void tick_objects_update_passes(boolean dont_update_object, boolean (*deferred)(long object_index),
	boolean (*update)(long object_index));

/* mode 2 on several threads, after the pass: the first updates of the tick's new objects as jobs, when there are several */
void tick_objects_update_new(boolean (*update)(long object_index));

/* an object made active (object_activate): during the objects phase's jobs, noted with the root whose job did it */
void tick_object_activated(long object_index);

/* whether the step's phases run by the jobs' rules: each works on its own, and what it does to others is noted and done after */
int tick_job_semantics(void);

/* the calling thread's job lets an object go, or hangs it on another (objects.c, before it is done): that job's until the phase
ends (tick_job_owns). And whether another job has done so with this one */
void tick_object_rehung(long object_index);
int tick_object_in_others_hands(long object_index);
/* of two that this phase's jobs have hung on one: whether the first's job has its turn after the second's (objects.c, object_add_to_list) */
int tick_object_hung_later(long first_object_index, long second_object_index);

/* a vehicle on the move has found this biped near it (physics.c): does it hang on somebody, and is no biped to be pushed? */
int tick_hangs_on_somebody(long object_index);
int tick_rehung_planted(void);

/* (draw-reads, item S) around the part of a frame in which drawing blocks may run on the scheduler's loops (game's
thread): such a block's per-side state is its slot's, by the tick blocks' rule (halo_side_rule.h) */
void tick_draw_blocks_phase(int begin);

/* the absolute index of the root whose job the calling thread runs, -1 none */
short tick_job_root(void);

/* the absolute index of the object one hangs on in the end, its own when it hangs on nothing; -1: one of them is gone */
short tick_root_of(long object_index);

/* once a frame, the game's thread: the line every 10 seconds */
void tick_jobs_lines(void);

#endif
