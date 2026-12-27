/* The system layer: what a libxenon program links in so that the Xbox button works as on the Xbox 360 (2026-12-15).

   A program makes three calls:
     sys_start(&program)      once, at its start, after usb_init
     sys_pad_read(&d, port)   in place of libxenon's get_controller_data, the same way: 1 and a state when there is
                              a new one for the program, 0 when it keeps its last
     sys_draw(xe)             each frame, just before the frame's last resolve to the screen (sys_gpu.h)
   No thread of its own, no lock, no wait: everything happens inside those calls.

   The Xbox button does what it does on the Xbox 360. Pressed and let go, on any controller, it opens the guide blade
   (or, if the program says so, is its "go home": enum sys_press); held 3 s it opens the power menu, and no blade. Until
   one or the other is settled nothing shows and the program goes on. The controller that opened a menu drives it, every
   controller reads released while it is open, and the program is told (on_pause) so it can stop its clock and sound. The
   Xbox button itself never reaches the program.

   Choosing Restart, Turn off or Back to launcher keeps the menu up and the program paused until the action is
   carried out or given up (sys_action_done).

   Test builds (off unless set when compiling):
     -DSYS_ACTIONS_LOG_ONLY=1        Restart, Turn off and the rest are only logged
     -DSYS_TEST_SCRIPT='"5:2:press,..."'   presses made by the layer itself, as if from a controller:
                                     "<seconds from sys_start>:<player 1-4>:<press|hold|up|down|left|right|a|b|x>", comma
                                     separated. press: the Xbox button for 0.15 s (the blade opens as it is let go);
                                     hold: for 3.5 s (the power menu opens at 3 s); the others for 0.15 s. */
#ifndef SYS_H
#define SYS_H

#include <input/input.h>
#include "sys_look.h"
#include "sys_menu.h"

/* struct sys_program's layout, raised with every change to it: sys_start refuses a program built for another one
   (which only happens when a build mixes an old object with a new layer). */
#define SYS_PROGRAM_VERSION 3

/* what a program's on_action says it did */
enum sys_done
{
	SYS_DONE_DEFAULT = 0,   /* nothing: the layer does its own (Restart, Turn off: the power controller at once) */
	SYS_DONE_NOW = 1,       /* done, or tried and failed, already: the menu closes */
	SYS_DONE_LATER = 2      /* it will be done at a point of the program's own (Halo: between two frames); the menu
	                           stays and the program stays paused until it calls sys_action_done */
};

/* what a press of the Xbox button does in a program (a hold opens the power menu in every one) */
enum sys_press
{
	SYS_PRESS_BLADE = 0,    /* the guide blade opens (a game) */
	SYS_PRESS_HOME = 1      /* no blade: the press is the program's "go home" (on_home; the launcher, which is the home
	                           screen, 2026-12-15) */
};

struct sys_program
{
	int version;                      /* SYS_PROGRAM_VERSION */
	const char *name;                 /* for the log */
	int has_launcher;                 /* show "Back to launcher" (0 in the launcher itself) */
	struct sys_texts texts;           /* what the blade says about the program */
	/* the blade or the power menu opened (1) or closed (0): stop or start the clock and the sound. Called from
	   sys_pad_read, on whichever thread reads the controllers. May be NULL. */
	void (*on_pause)(int paused);
	/* an item chosen, for the controller on port `port` (0-3), called from sys_pad_read: enum sys_done. May be NULL
	   (the layer's own ways). "Turn off controller" is the layer's own and is not passed on. */
	enum sys_done (*on_action)(enum sys_action action, int port);
	enum sys_press press;             /* (last, so a program that does not set it gets SYS_PRESS_BLADE) */
	/* SYS_PRESS_HOME: the Xbox button pressed and let go before 3 s on port `port`, no menu up. Called from
	   sys_pad_read. May be NULL. */
	void (*on_home)(int port);
};

void sys_start(const struct sys_program *program);
int sys_pad_read(struct controller_data_s *d, int port);
/* the blade or the power menu is open */
int sys_paused(void);
/* after SYS_DONE_LATER: the action did not end the program (it failed, or there was nothing to quit to). The menu
   closes at the next controller read. Any thread. */
void sys_action_done(void);
/* For a test run (a program's own setting, e.g. Halo's HALO_XENON_SYSTEM_TEST), after sys_start: presses in
   SYS_TEST_SCRIPT's form, their seconds counted from this call; power_logged 1: Restart and Turn off are only logged
   (Back to launcher is carried out), 0: carried out, -1: unchanged. */
void sys_test(const char *script, int power_logged);

/* set by sys_gpu_start when the menus can be drawn; until then the Xbox button opens nothing (a menu nobody sees
   would pause the program) */
extern volatile int sys_drawing;

/* the system/ commit the layer was built from (its build passes -DSYS_COMMIT) */
extern const char sys_commit[];

#endif
