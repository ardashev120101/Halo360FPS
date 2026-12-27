/* sys: the system layer on the console (sys.h): the controllers through sys_watch, the test presses, the actions
   and what the drawing side (sys_gpu.c) reads. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ppc/timebase.h>
#include <xenon_smc/xenon_smc.h>
#include "sys.h"
#include "sys_shared.h"
#include "sys_watch.h"

#ifndef SYS_COMMIT
#define SYS_COMMIT "unknown"
#endif

const char sys_commit[] = SYS_COMMIT;
volatile int sys_drawing;
static volatile int finish_asked;   /* sys_action_done: the menu closes at the next read */

/* libxenon's controller power-off and wired-or-wireless question: in Halo 360 FPS's own build of the
   controller code, absent from the installed libxenon. Weak:
   without them "Turn off controller" is not offered. */
int usbctrl_power_off(int port) __attribute__((weak));
int usbctrl_is_wireless(int port) __attribute__((weak));

static int port_wireless(int port)
{
	return usbctrl_is_wireless && usbctrl_power_off ? usbctrl_is_wireless(port) == 1 : 0;
}

#define TICKS_PER_US 49.875   /* the time base: 49,875,000 a second */

static struct sys_program program;
static struct sys_watch watch;
static uint64_t started;
static int started_yet;
static uint64_t screen_at;   /* when the menu's screen last changed (sys_now_us), for the blade's slide */

struct sys_shared sys_shared;

/* ---------- the actions */

/* the menu closes after an action (done, given up, or only logged), with the log line and the program told */
static void finish(void)
{
	enum sys_screen before = watch.menu.screen;
	int owner = watch.menu.owner;

	sys_watch_finish(&watch);
	if (before != SYS_NONE)
	{
		screen_at = sys_now_us();
		printf("system: %s closed after the action (player %d)\n", before == SYS_POWER ? "the power menu" : "the guide blade",
			owner + 1);
		if (program.on_pause)
			program.on_pause(0);
		sys_shared_publish(&sys_shared, &watch.menu, &program.texts, screen_at);
	}
}

/* the power controller, then 5 seconds for it to act; still running after them: said, and the menu closes */
static void power(int restart)
{
	uint64_t asked;

	printf("system: %s\n", restart ? "restarting the console" : "turning the console off");
	if (restart)
		xenon_smc_power_reboot();
	else
		xenon_smc_power_shutdown();
	asked = sys_now_us();
	while (sys_now_us() - asked < 5000000ull)
		;
	printf("system: the console is still running 5 s after it was told to %s\n", restart ? "restart" : "turn off");
}

static void act(enum sys_action action, int port)
{
	enum sys_done done = SYS_DONE_DEFAULT;

	printf("system: %s chosen by player %d\n", sys_action_name(action), port + 1);
	if (action == SYS_ACTION_CONTROLLER_OFF)
	{
		int result = usbctrl_power_off ? usbctrl_power_off(port) : -1;

		printf("system: player %d's controller %s\n", port + 1, result == 0 ? "told to turn off" :
			"cannot be turned off (wired, gone, or no way in this build)");
		finish();
		return;
	}
	if (program.on_action)
		done = program.on_action(action, port);
	if (done == SYS_DONE_LATER)
		return;
	if (done == SYS_DONE_DEFAULT)
	{
		if (action == SYS_ACTION_RESTART || action == SYS_ACTION_OFF)
			power(action == SYS_ACTION_RESTART);
		else
			printf("system: %s: the program has no way to do it\n", sys_action_name(action));
	}
	finish();
}

void sys_action_done(void)
{
	finish_asked = 1;
}

/* ---------- the calls */

uint64_t sys_now_us(void)
{
	return (uint64_t)((double)mftb() / TICKS_PER_US);
}

void sys_start(const struct sys_program *given)
{
	if (given->version != SYS_PROGRAM_VERSION)
	{
		printf("system: FAIL %s was built for the layer's program description %d, this layer is %d: not started\n",
			given->name ? given->name : "a program", given->version, SYS_PROGRAM_VERSION);
		return;
	}
	program = *given;
	sys_watch_start(&watch, program.has_launcher, program.press == SYS_PRESS_HOME);
	watch.wireless = port_wireless;
	started = sys_now_us();
	started_yet = 1;
	sys_shared_publish(&sys_shared, &watch.menu, &program.texts, screen_at);
	printf("system: started for %s (system layer %s; a press of the Xbox button %s)\n", program.name ? program.name : "a program",
		sys_commit, program.press == SYS_PRESS_HOME ? "goes home" : "opens the guide blade");
}

int sys_pad_read(struct controller_data_s *d, int port)
{
	struct controller_data_s real;
	enum sys_screen before;
	int fresh, back, owner_before, selected_before;
	uint64_t now;

	if (!started_yet || port < 0 || port >= SYS_PORTS)
		return get_controller_data(d, port);
	if (!sys_drawing)
	{
		static int said;

		/* (no menu can be shown: the Xbox button opens none, and is still never handed over) */
		if (!said)
		{
			said = 1;
			printf("system: the menus cannot be drawn: the Xbox button does nothing in this program\n");
		}
		fresh = get_controller_data(d, port);
		d->logo = 0;
		return fresh;
	}
	if (finish_asked)
	{
		finish_asked = 0;
		if (watch.busy)
			finish();
	}
	before = watch.menu.screen;
	owner_before = watch.menu.owner;
	selected_before = watch.menu.selected;
	fresh = get_controller_data(&real, port);
	now = sys_now_us() - started;
	back = sys_watch_read(&watch, port, fresh, &real, now, d);
	if (watch.menu.screen != before)
	{
		static const char *const names[] = { "closed", "the guide blade", "the power menu" };

		if (before == SYS_POWER && watch.menu.screen == SYS_BLADE)
			printf("system: the power menu closed by player %d: back to the guide blade\n", watch.menu.owner + 1);
		else if (watch.menu.screen != SYS_NONE)
			printf("system: %s opened by player %d\n", names[watch.menu.screen], watch.menu.owner + 1);
		else
			printf("system: %s closed by player %d\n", names[before], owner_before + 1);
		screen_at = started + now;
		if ((before == SYS_NONE) != (watch.menu.screen == SYS_NONE) && program.on_pause)
			program.on_pause(watch.menu.screen != SYS_NONE);
	}
	if (watch.menu.screen != before || watch.menu.selected != selected_before || watch.menu.owner != owner_before)
		sys_shared_publish(&sys_shared, &watch.menu, &program.texts, screen_at);
	if (watch.action != SYS_ACTION_NONE)
		act(watch.action, watch.action_port);
	if (watch.home)
	{
		printf("system: Xbox button pressed by player %d: home\n", watch.home);
		if (program.on_home)
			program.on_home(watch.home - 1);
	}
	return back;
}

int sys_paused(void)
{
	return watch.menu.screen != SYS_NONE;
}
