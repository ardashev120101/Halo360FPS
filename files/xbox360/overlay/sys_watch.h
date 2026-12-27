/* sys_watch: the controllers as the system layer sees them (2026-12-15). Plain C: no console calls, the time is
   given.

   The program reads each port through sys_watch_read, in the same call and with the same state libxenon handed
   over, so nothing is delayed. On the way:
     - the Xbox button (libxenon's "logo") is taken out: the program never sees it;
     - it works as on the Xbox 360 (2026-12-23): while it is down nothing happens and the program goes on. Let go
       before 3 s, on any port, it opens the blade, owned by that port (or, for a program that says so, is "go home");
       still down at 3 s it opens the power menu, and no blade;
     - while either is open every port reads all released (a state is handed over once, then nothing changes),
       and the owner's buttons drive the menu;
     - after it closes, a port with something still held reads released until everything on it is let go.
   Only ports a controller has reported on are handed anything: a program that makes one pad of all four (Halo)
   must not have a held stick replaced by an empty port's released state.
   Choosing Restart, Turn off, Back to launcher or Turn off controller leaves the menu open and every port released
   (the program stays paused) until sys_watch_finish: the program carries the action out first.
   Two presses at once: the first to be let go, or to be held 3 s, opens its menu and owns it (ports are read in order, so
   the lower port within one poll); the other press is ignored, also after that menu has closed, and that port reads
   released. */
#ifndef SYS_WATCH_H
#define SYS_WATCH_H

#include <stdint.h>
#include <input/input.h>
#include "sys_menu.h"

#define SYS_PORTS 4
#define SYS_HOLD_US 3000000ull      /* Microsoft KB 906948: hold the Xbox Guide button for three seconds */
#define SYS_REPEAT_FIRST_US 450000ull
#define SYS_REPEAT_NEXT_US 110000ull
#define SYS_STICK_FAR 20000         /* of 32767: the left stick counts as up or down (the launcher's figure) */
#define SYS_TRIGGER_UP 30           /* of 255: a trigger under this counts as let go */

struct sys_port
{
	struct controller_data_s real;  /* the last state libxenon handed over */
	int seen;
	int guide;                      /* the Xbox button is down */
	uint64_t guide_at;              /* since when */
	int guide_spent;                /* this press has nothing left to do: it became a hold, or a menu has closed since */
	int rest_given;                 /* while blocked: the released state has been handed over */
	int swallow;                    /* after a menu: released until everything is let go */
	int real_owed;                  /* unblocked again: hand the real state over once */
	int way;                        /* the owner's up (-1) or down (1) held, 0 none */
	uint64_t repeat_at;
	int a, b;                       /* held, for edges */
};

struct sys_watch
{
	struct sys_menu menu;
	struct sys_port ports[SYS_PORTS];
	enum sys_action action;         /* asked for by the last read, SYS_ACTION_NONE if not */
	int action_port;
	int busy;                       /* an action was chosen and is not finished: the menu stays, its buttons do nothing */
	int (*wireless)(int port);      /* 1 when that port's controller is wireless (can be turned off); NULL: none is */
	int press_home;                 /* a press of the Xbox button opens no blade: it is "go home" (sys_watch_start) */
	int home;                       /* the last read saw such a press end (let go before 3 s): its port + 1, else 0 */
};

/* press_home 0: a press opens the guide blade (a game); 1: a press is handed to the program as "go home" (home; the
   launcher: it is the home screen). A press is told when it is let go before the 3 s that make it a hold; a hold opens the
   power menu either way. */
void sys_watch_start(struct sys_watch *watch, int has_launcher, int press_home);
/* fresh: libxenon handed over a state now (real is it); 0: nothing new (real is ignored). Returns 1 when *out is a
   state for the program, 0 when the program keeps its last one, as get_controller_data does. */
int sys_watch_read(struct sys_watch *watch, int port, int fresh, const struct controller_data_s *real, uint64_t now_us,
	struct controller_data_s *out);
/* the chosen action is over (or was not done): the menu closes, as with B */
void sys_watch_finish(struct sys_watch *watch);
/* everything let go: buttons up, triggers under SYS_TRIGGER_UP (the sticks do not count) */
int sys_pad_all_up(const struct controller_data_s *pad);

#endif
