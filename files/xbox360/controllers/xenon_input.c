/*
XENON_INPUT.C

Halo 360 FPS, the Xbox 360 build: the game's use of the controllers' library (Halo 360 FPS xenon-controllers/, whose
README.md says what it does: the controllers asked every 4 ms, short presses kept, whose controller is whose, vibration). The
game reads it through SDL's gamepad calls (game/source/platform/input/xinput_sdl.c), whose stand-ins call the library (xenon_sdl.c). Until 2026-12-24 all of it was in this folder,
in three files.

Here is what the library needs of this program:
- the lock round libxenon's USB code, which is the drive's too (it calls pads_leaving as a thread lets go of it);
- the system layer between the controllers and the game, and whether a menu of it is open;
and what only tests and measurements of this game have:
- HALO_XENON_PAD=0: the controllers are not listened to, for runs with nobody there (on 2026-12-01 one's first state said that A was
  down, which skipped a level's opening with no one in the room). The Xbox button still opens the system layer's menus;
- presses made by the program: HALO_XENON_PRESS_TEST, HALO_XENON_LAG_PRESS;
- the time from a press to its picture: HALO_XENON_LAG.
*/

#include <stdlib.h>
#include <stdio.h>
#include <string.h>

#include "xbox360/network/xenon_random.h"
#include "libraries/xenon-controllers/src/pads.h"   /* libraries/xenon-controllers/src, copied there by the build */
#include "xenon_delay.h"
#include "xbox360/layer.h"


static unsigned long ticks_now(void)
{
	unsigned long ticks;

	__asm__ volatile("mftbl %0" : "=r"(ticks));
	return ticks;
}

/* the game's tick takes the players' controls (players_update_before_game) */
void xenon_lag_tick(void)
{

	xenon_delay_step();
}

/* ---------- what the library needs of this program */

static int holder;   /* who had the drive when it could not be had at the last look: for the recorder */

static int bus_try(void)
{
	if (xenon_files_bus_try_enter())
		return 1;
	holder = xenon_files_holder;
	return 0;
}

static void bus_was_taken(uint32_t age, int known)
{
	(void)age, (void)known, (void)holder;
}

/* a controller's state through the system layer. (Under the lock, by whichever thread has it) */
static int read_state(struct controller_data_s *state, int place)
{
	return xenon_system_pad(state, place);
}

/* (and when a finger moved goes into the random numbers) */
static int read_and_stir(struct controller_data_s *state, int place)
{
	const int fresh = read_state(state, place);

	if (fresh)
		xenon_random_stir();
	return fresh;
}

static int started;

static void start(void)
{
	struct pads_program program = { .lock = bus_try, .unlock = xenon_files_bus_leave, .read = read_and_stir, .still = &xenon_menu_open,
		.say = 1,
		.late = bus_was_taken };
	pads_start(&program);
	started = 1;
}

/* ---------- the game's thread */

/* in its waits and at its input (xenon_poll, xenon_run.c): the first time after usb_init */
void xenon_input_poll(void)
{
	static unsigned long line_at;
	unsigned long now = ticks_now();

	if (!started)
		start();
	if (!pads_poll())
		return;
	if (now - line_at >= 10000 * 49875ul)
	{
		extern void xenon_threads_busy_line(void), xenon_threads_away_line(void);

		line_at = now;
		xenon_threads_busy_line();
		xenon_threads_away_line();
	}
}

/* before the present */
void xenon_input_early(void)
{
	if (started)
		pads_poll_now();
}

/* It reads its controllers port after port, once a frame (xinput_sdl.c, XInputGetState, right after the look at the bus that this call brings). The first
port of such a round gathers the presses since the last round. (Until 2026-12-24 that was done as the frame began, before the look: a press that the
look brought was down for two frames, and on the screen of a fatal error, which begins no frame, a short one was never shown. A round that begins
behind the last one's end, as when only a second player is left, is taken for its rest: a short press waits for the next one then) */
void xenon_input_read(int port)
{
	static int last;

	if (port <= last)
		pads_frame();
	last = port;
}

/* it reads an axis (xenon_sdl.c, SDL_GetGamepadAxis): the first of these after a press is when the game has it */
int xenon_input_axis(int pad, int axis)
{
	return pads_axis(pad, axis);
}
