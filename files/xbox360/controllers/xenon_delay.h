/*
XENON_DELAY.H

Halo 360 FPS: how old the controller is in the picture on the screen, measured
in the game as it runs (xenon_delay.c). For each frame that carried a game step:
from the moment the game's thread read the controller for that frame, whose
answer the step used, to the moment the display took the frame's picture at a
vertical blank. A few reads of the clock a frame; always on.

Not in it: the controller's own report, the television, and the blend between
two steps (the first picture after a step shows little of it yet). These are the
same with every HALO_XENON_SPLIT_DRAW, which this is there to compare. Of the
report, the line gives apart how old the state was at the read, from the last
poll of the bus (xenon_input.c, every 4 ms in the game's thread's waits): the
user feels that too. Still not counted: the bus's own visits to the controller
(the "usb visits" line) and the controller's radio.

The stamp goes the frame's way: read and steps on the game's thread; handed over
with the drawing job where there is one; written down with the present
(xenon_d3d.inl); and met by the display's take of the picture on the drawing
layer's thread, one present later (stage 3 of xenon_lag_frame); with the early
flip (xgpu.c HALO_XENON_FLIP_OWN) the display may have taken it before that
present, and xgpu.c says when (xenon_screen_taken_at).
*/
#ifndef XENON_DELAY_H
#define XENON_DELAY_H

struct delay_stamp
{
	unsigned long read_at;   /* the time base's lower half */
	unsigned long state_age; /* how old the controller's state was then, since its poll; ticks */
	int steps;               /* game steps since that read */
};

/* the game's thread: it is about to read the controller for a frame; a game step begins */
void xenon_delay_read(void);
void xenon_delay_step(void);
/* the game's thread, no job running: the job handed over next draws the frame made since the last read */
void xenon_delay_hand_over(void);
/* the thread that presents: the stamp of the frame it presents */
struct delay_stamp xenon_delay_of_frame(void);
/* the drawing layer's thread, before each present */
void xenon_delay_present(struct delay_stamp stamp);
/* (measurement build) the delay of the picture shown by the last present,
microseconds; 0: its frame had no step, or none was shown */
unsigned long xenon_delay_last(void);

#endif
