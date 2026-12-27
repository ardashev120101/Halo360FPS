/* sys_watch: see sys_watch.h. */
#include <string.h>
#include "sys_watch.h"

void sys_watch_start(struct sys_watch *watch, int has_launcher, int press_home)
{
	memset(watch, 0, sizeof(*watch));
	watch->menu.has_launcher = has_launcher;
	watch->press_home = press_home;
	sys_menu_close(&watch->menu);
}

int sys_pad_all_up(const struct controller_data_s *pad)
{
	return !(pad->a || pad->b || pad->x || pad->y || pad->start || pad->back || pad->logo || pad->lb || pad->rb ||
		pad->up || pad->down || pad->left || pad->right || pad->s1_z || pad->s2_z || pad->lt >= SYS_TRIGGER_UP ||
		pad->rt >= SYS_TRIGGER_UP);
}

/* up (-1), down (1) or neither, from the D-pad or the left stick pushed more up or down than across */
static int way_of(const struct controller_data_s *pad)
{
	int x = pad->s1_x < 0 ? -pad->s1_x : pad->s1_x, y = pad->s1_y;

	if (pad->up || (y > SYS_STICK_FAR && y >= x))
		return -1;
	if (pad->down || (y < -SYS_STICK_FAR && -y >= x))
		return 1;
	return 0;
}

/* The Xbox button on this port, as on the Xbox 360: going down it does nothing yet. Let go before SYS_HOLD_US it was a
   press: the blade opens (or it is "go home"), or what is open closes. Still down then, it is a hold: the power menu, and
   letting go does nothing more. */
static void guide(struct sys_watch *watch, int port, uint64_t now)
{
	struct sys_port *at = &watch->ports[port];
	struct sys_menu *menu = &watch->menu;
	int was_down = at->guide;

	at->guide = at->real.logo != 0;
	if (at->guide && !was_down)
	{
		at->guide_at = now;
		at->guide_spent = 0;
	}
	/* (another controller's menu, or an action being carried out: nothing now, nor when that is over: closed() below) */
	if (at->guide_spent || watch->busy || (menu->screen != SYS_NONE && menu->owner != port))
		return;
	if (at->guide && now - at->guide_at >= SYS_HOLD_US)
	{
		at->guide_spent = 1;
		if (menu->screen != SYS_POWER)
			sys_menu_open_power(menu, port, watch->wireless ? watch->wireless(port) == 1 : 0);
	}
	else if (was_down && !at->guide)
	{
		if (menu->screen != SYS_NONE)
			sys_menu_close(menu);
		else if (watch->press_home)
			watch->home = port + 1;
		else
			sys_menu_open_blade(menu, port);
	}
}

/* the owner's up, down, A and B; every port's held buttons are noted, so a button already down when a menu opens
   is not a press */
static void drive(struct sys_watch *watch, int port, uint64_t now)
{
	struct sys_port *at = &watch->ports[port];
	struct sys_menu *menu = &watch->menu;
	int way = way_of(&at->real), owner = menu->screen != SYS_NONE && menu->owner == port && !watch->busy;

	/* (a direction already held when the menu opens repeats only after the first wait, like a new press) */
	if (!owner)
		at->repeat_at = now + SYS_REPEAT_FIRST_US;
	if (owner && way && way != at->way)
	{
		sys_menu_move(menu, way);
		at->repeat_at = now + SYS_REPEAT_FIRST_US;
	}
	else if (owner && way && now >= at->repeat_at)
	{
		sys_menu_move(menu, way);
		at->repeat_at = now + SYS_REPEAT_NEXT_US;
	}
	if (owner && at->real.a && !at->a)
	{
		enum sys_action action = sys_menu_select(menu);

		if (action != SYS_ACTION_NONE)
		{
			watch->action = action;
			watch->action_port = port;
			watch->busy = 1;
		}
	}
	else if (owner && at->real.b && !at->b)
		sys_menu_back(menu);
	at->way = way;
	at->a = at->real.a;
	at->b = at->real.b;
}

/* the menu has closed: a port with something held stays released until all of it is let go; the others get their
   real state again (only ports a controller has reported on). An Xbox button still down, on any port, was pressed before
   that: letting it go, or holding it on, opens nothing. */
static void closed(struct sys_watch *watch)
{
	int index;

	for (index = 0; index < SYS_PORTS; index++)
	{
		struct sys_port *at = &watch->ports[index];

		at->guide_spent = 1;
		at->swallow = at->seen && !sys_pad_all_up(&at->real);
		at->real_owed = at->seen && !at->swallow;
	}
}

void sys_watch_finish(struct sys_watch *watch)
{
	watch->busy = 0;
	if (watch->menu.screen != SYS_NONE)
	{
		sys_menu_close(&watch->menu);
		closed(watch);
	}
}

int sys_watch_read(struct sys_watch *watch, int port, int fresh, const struct controller_data_s *real, uint64_t now_us,
	struct controller_data_s *out)
{
	struct sys_port *at;
	enum sys_screen before = watch->menu.screen;
	int index;

	if (port < 0 || port >= SYS_PORTS)
		return 0;
	at = &watch->ports[port];
	watch->action = SYS_ACTION_NONE;
	watch->home = 0;
	if (fresh)
	{
		at->real = *real;
		at->seen = 1;
	}
	guide(watch, port, now_us);
	drive(watch, port, now_us);

	/* opened: every port is handed a released state; closed: every port with something held stays released until
	   all of it is let go */
	if (before == SYS_NONE && watch->menu.screen != SYS_NONE)
		for (index = 0; index < SYS_PORTS; index++)
			watch->ports[index].rest_given = 0;
	if (before != SYS_NONE && watch->menu.screen == SYS_NONE)
		closed(watch);
	if (at->swallow && sys_pad_all_up(&at->real))
	{
		at->swallow = 0;
		at->real_owed = 1;
	}

	if (watch->menu.screen != SYS_NONE || at->swallow)
	{
		/* (a port no controller has reported on keeps what the program has: nothing) */
		if (at->rest_given || !at->seen)
			return 0;
		at->rest_given = 1;
		memset(out, 0, sizeof(*out));
		return 1;
	}
	at->rest_given = 0;
	if (!fresh && !at->real_owed)
		return 0;
	if (!at->seen)
		return 0;
	at->real_owed = 0;
	*out = at->real;
	out->logo = 0;
	return 1;
}
