/*
FRAME_LOOPS.H

Halo 360 FPS (2026-12-21, the work of a frame on all hardware threads): a loop over many small items that the
game's thread runs in a frame, shared among the scheduler's threads (job_sched.h) in pieces and done when the call returns.
For what runs between the step's objects and the drawing: the particles' and the trails' movement (game_frame), the poses kept
after a step, and the lights' colours at its end.

What a piece may do: read anything the game's thread is not changing meanwhile (in frame_loop_run it only waits and takes
pieces), and write its own items. Per-thread state is asked for by halo_side() as in the step's and the drawing's blocks. What an item needs
beyond that (something shared changed, a random number, an order) it leaves for the game's thread, after the loop.
*/
#ifndef __FRAME_LOOPS_H
#define __FRAME_LOOPS_H

typedef void (*frame_loop_proc)(void *data, long first, long count);

/* the loops, each with its own measured time an item (the scheduler's kinds from here on: the step 3 and 4, culling 9,
the particles' drawing 10, camera early 11, the drawing's parts 12, copies, joining and markings 14) */
enum
{
	_frame_loop_lights = 5,
	_frame_loop_poses = 8,
	_frame_loop_particles = 13,
	_frame_loop_trails = 15
};

/* proc over the items 0 .. count - 1, in pieces cut by what an item took the last times: a piece at least twenty times what
handing it out costs, and at least three pieces a thread when there is that much to do. Returns nonzero when done; 0, and
nothing is run, when no graph of the frame is open (the caller then does its work as it always did) */
int frame_loop_run(int loop, const char *name, frame_loop_proc proc, void *data, long count);
/* the same in two halves (2026-12-22): handed out, and the game's thread goes on with something else, which must neither
change what the pieces read nor look at what they write; done when frame_loop_finish returns (the game's thread helps).
One of a kind at a time, both halves in the same frame of the scheduler; finish without a start does nothing */
int frame_loop_start(int loop, const char *name, frame_loop_proc proc, void *data, long count);
void frame_loop_finish(int loop);
/* whether frame_loop_run would run one now */
int frame_loop_can(void);

#endif
