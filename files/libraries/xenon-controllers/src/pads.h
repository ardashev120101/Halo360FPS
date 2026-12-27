/*
PADS.H

Xbox 360 controllers for a program on libxenon: everything a program needs to know of this library (README.md says what
it does and why).

A program
  - calls pads_start() once, after usb_init();
  - calls pads_poll() on one thread, the one that reads its input: there, and in every wait of that thread (it looks at
    the controllers every 4 ms at most, and never waits for the lock);
  - calls pads_poll_now() on the same thread just before it hands a picture over;
  - calls pads_frame() each time just before it reads the controllers, once for all of them;
  - reads them: pads_present(), pads_there(), pads_axis(), pads_button();
  - calls pads_vibrate() in each frame in which motors are to run;
  - calls pads_leaving() wherever a thread is about to let go of the lock round libxenon's USB code (struct pads_program).
All of it belongs to that one thread, but for pads_leaving(), which is for whoever has the lock, and pads_vibrate(),
pads_looked_at() and pads_fresh_at(), which any thread may call.

No thread is made here and no memory taken, but what libxenon's own USB code takes for a controller's requests. The looks of a
frame together take some 0.23 ms. One takes longer when something is plugged in, a quarter of a second at least, for libxenon
sets it up inside that look (README.md, "When something is plugged in"); and when a line goes into the log ("The log").
*/
#ifndef PADS_H
#define PADS_H

#include <stdint.h>
#include <input/input.h>   /* libxenon: struct controller_data_s */

#ifdef __cplusplus
extern "C" {
#endif

/* libxenon has places for four controllers. A "place" is libxenon's: the light on the controller shows it. A "pad" is the
   program's: the first player's is 0 (pads_several) */
enum { PADS = 4 };

/* SDL 3's numbers. The sticks go from -32768 to 32767, down and right are positive; the triggers from 0 to 32767 */
enum pads_axis { PADS_LEFT_X, PADS_LEFT_Y, PADS_RIGHT_X, PADS_RIGHT_Y, PADS_LEFT_TRIGGER, PADS_RIGHT_TRIGGER };
enum pads_button
{
	PADS_A, PADS_B, PADS_X, PADS_Y, PADS_BACK, PADS_GUIDE, PADS_START, PADS_LEFT_STICK, PADS_RIGHT_STICK, PADS_LEFT_SHOULDER,
	PADS_RIGHT_SHOULDER, PADS_UP, PADS_DOWN, PADS_LEFT, PADS_RIGHT, PADS_BUTTONS
};

/* What the program gives. All of it may be left out (0): then the program has one thread that touches USB, and controllers
   are read as libxenon has them */
struct pads_program
{
	/* The lock round libxenon's USB code. The USB drives' code is the same code: whoever reads a file from such a drive
	   must hold it, too. lock: 1 when this thread has it now, 0 when another has it; it must not wait */
	int (*lock)(void);
	void (*unlock)(void);

	/* Read in the place of libxenon's get_controller_data, the same way: 1 and a state when there is a new one. For what
	   stands between the controllers and the program, such as the menus of the Xbox button. Called under the lock, by
	   whichever thread has it */
	int (*read)(struct controller_data_s *state, int place);

	/* While this is not 0 every controller reads at rest and no motor runs: a menu that is not the program's is open */
	const volatile int *still;

	int deaf;   /* 1: the program hears nothing of the controllers, for a test with nobody there. They are read and counted */
	int say;    /* 1: lines in the log (README.md, "The log"). 0: from pads_start() on none but those of a failure */

	/* For measuring: a controller's state is taken over; and the lock was not to be had at a look: how old the newest
	   state is by then, in ticks of the time base (known 0: it was being written just now) */
	void (*heard)(int place, const struct controller_data_s *state);
	void (*late)(uint32_t age, int known);
};

void pads_start(const struct pads_program *program);   /* (copied) */

/* 1 when the time for a look had come: it was made, or the thread that has the lock makes it (pads_leaving). 0: the last time is
   less than 4 ms ago */
int pads_poll(void);
void pads_poll_now(void);

/* Under the lock, by the thread that is about to let go of it. When a look could not be made meanwhile, it is made here.
   Costs one comparison otherwise */
void pads_leaving(void);

/* A press that came and went since the last call is shown until the next one. (Two of one button between two looks at the bus are
   one, and only a few reports are kept for whoever looks seldom: a program that would not look for more than some 25 ms, because it
   draws for so long, calls pads_poll() while it draws, too) */
void pads_frame(void);

/* 0, as at the start: there is one player, and pad 0 is the controller somebody played with last, whichever it is.
   1: two or more play at this console, and each controller is a pad of its own: 0 is the one a button was pressed on last.
   To be said each time before the pads are read. Either change waits until nothing is held anywhere */
void pads_several(int several);

int pads_present(int pad);     /* a controller has been heard for it since the start */
int pads_there(int pad);       /* 0 once that one has been switched off or unplugged, until it is back */
int pads_axis(int pad, int axis);
int pads_button(int pad, int button);   /* (PADS_GUIDE: always 0. The Xbox button is the system's: struct pads_program, read) */
int pads_any_button(int button);        /* on the controller somebody played with last, whoever's it is */

/* The motors of a pad's controller run for so long (40 seconds at the most), 0 to 65535 each: left the heavy one, right the light one. To be said
   anew in every frame, for a little longer than one: when nothing is said any more they stop. The stop goes out with a look: before
   long work without pads_poll() say 0, and go on calling it for some 30 ms */
void pads_vibrate(int pad, unsigned int left, unsigned int right, unsigned int milliseconds);

/* For measuring, in ticks of the time base's low word: when pads_poll() looked last; and when the look at the bus was that brought
   the state a program reads now (0: none yet). What a controller said in it can be older, by as much as lay between that look and
   the one before */
uint32_t pads_looked_at(void);
uint32_t pads_fresh_at(void);

/* For a test: as if the controller in this place had said so */
void pads_pretend(int place, const struct controller_data_s *state);

#ifdef __cplusplus
}
#endif
#endif
