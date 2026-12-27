/*
XENON_SPLIT_DRAW.H

Halo 360 FPS, coarse split piece 5: a frame's drawing as a job for hardware
thread 2 (xenon_split_draw.c), HALO_XENON_SPLIT_DRAW=1 or 2; off unless set (3 and 4,
the drawing's copy of the state and the overlap, were removed on 2026-12-16).
G is the game's thread (hardware thread 0), D the drawing thread (2).
*/
#ifndef XENON_SPLIT_DRAW_H
#define XENON_SPLIT_DRAW_H

/* the setting in force: 0 off. The first call starts the drawing thread (main.c's first hand-over) */
int xenon_split_draw_on(void);
/* D: 1 in a job with setting 2 */
int xenon_on_draw_thread(void);
/* G: `job` handed to D, and waited for. 0: the split is off, or this is not G: the caller does the job itself */
int xenon_split_draw_run(void (*job)(void));
/* D, inside a job: `call` made by G (which waits for the job) and waited for; 1 made, 0 not (not D in a job, or
G did not take it in time: withdrawn). Halo 360 FPS draw-reads: a texture's first use loaded by G */
int xenon_split_draw_call_game(void (*call)(void *), void *argument);
/* G, at each frame's start, right before it reads the controller */
void xenon_frame_begins(void);
/* (xenon_present_wait.c) G, before the read with no drawing thread; and at each present's hand-over */
void xenon_present_gate_read(void);
void xenon_present_gate_handed(unsigned int kicked, int frame_a_refresh);

/* the ten-second status's line */
void xenon_split_draw_status(void);

/* the hardware thread that writes draw calls down for T1 (xenon_d3d.inl): 2 from a job's hand-over to its end, 0
otherwise */
extern volatile unsigned int xenon_draw_writer;

#endif
