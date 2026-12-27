/*
PAD_STATE.C

The controllers' states between the USB driver (usbctrl.c) and the program, in the place of libxenon's own
(drivers/input/input.c: the last report only).

A button pressed and let go between two looks would be lost, since each report replaces the one before it. Here
whoever looks is told of every press that a report brought, at the next look, and it lasts at least
SHORTEST_PRESS for him: a shorter one is let go a little later, a longer one is passed on as it is. Two presses
of a button between two looks are one, and so is a second one that begins within SHORTEST_PRESS of the first. Sticks are always the newest.

set_controller_data and get_controller_data are called under the lock round the USB code only (usb_do_poll, and
libraries/xenon-controllers/src/pads_bus.c).
*/
#include <stdint.h>
#include <string.h>
#include <input/input.h>
#include "pads_clock.h"

#define SHORTEST_PRESS (40 * PADS_TICKS_PER_MS)   /* more than a frame at 30 a second */
#define TRIGGER_DOWN 30

#define BUTTONS(X) X(s1_z) X(s2_z) X(lb) X(rb) X(start) X(back) X(a) X(b) X(x) X(y) X(up) X(down) X(left) X(right) X(logo)

enum
{
#define NAME(button) button_##button,
	BUTTONS(NAME)
#undef NAME
	trigger_left, trigger_right, KEYS
};

struct key
{
	uint32_t since;   /* when it went down */
	uint8_t down, value;
	uint8_t told;     /* somebody who looked has been told that it is down */
};

static struct pad
{
	struct controller_data_s newest, handed;
	struct key keys[KEYS];
	int fresh, gone;
} pads[4];

/* a report: when each key went down, and the hardest a trigger was pulled */
static void key_report(struct key *key, int value, int threshold, uint32_t now)
{
	if (value < threshold)
		return;
	if (!key->down)
	{
		key->down = 1;
		key->since = now;
		key->value = key->told = 0;
	}
	if (value > key->value)
		key->value = (uint8_t)value;
}

/* what the game sees of it */
static int key_seen(struct key *key, int value, int threshold, uint32_t now)
{
	if (!key->down)
		return value;
	if (value < threshold && key->told && now - key->since >= SHORTEST_PRESS)
	{
		key->down = 0;
		return value;
	}
	key->told = 1;
	return value >= threshold ? value : key->value;
}

void set_controller_data(int port, const struct controller_data_s *d)
{
	struct pad *pad = &pads[port & 3];
	uint32_t now = pads_ticks();

	if (port < 0 || port >= 4)
		return;
#define REPORT(button) key_report(&pad->keys[button_##button], d->button != 0, 1, now);
	BUTTONS(REPORT)
#undef REPORT
	key_report(&pad->keys[trigger_left], d->lt, TRIGGER_DOWN, now);
	key_report(&pad->keys[trigger_right], d->rt, TRIGGER_DOWN, now);
	pad->newest = *d;
	pad->fresh = 1;
	pad->gone = 0;
}

/* the controller in this place has been switched off, unplugged or carried away (right after its last state was set to rest): the
game stops for it, as on the Xbox. Its next report, or another's in its place, says that one is there again */
void pad_state_gone(int port)
{
	if (port >= 0 && port < 4)
		pads[port].gone = 1;
}

int pad_state_is_gone(int port)
{
	return port >= 0 && port < 4 && pads[port].gone;
}

/* an older report than the newest: only its presses count */
void pad_state_older(int port, const struct controller_data_s *d)
{
	struct controller_data_s newest;

	if (port < 0 || port >= 4)
		return;
	newest = pads[port].newest;
	set_controller_data(port, d);
	pads[port].newest = newest;
}

int get_controller_data(struct controller_data_s *d, int port)
{
	struct pad *pad = &pads[port & 3];
	uint32_t now = pads_ticks();
	int fresh;

	if (port < 0 || port >= 4)
		return 0;
	*d = pad->newest;
#define SEEN(button) d->button = key_seen(&pad->keys[button_##button], d->button != 0, 1, now);
	BUTTONS(SEEN)
#undef SEEN
	d->lt = (unsigned char)key_seen(&pad->keys[trigger_left], d->lt, TRIGGER_DOWN, now);
	d->rt = (unsigned char)key_seen(&pad->keys[trigger_right], d->rt, TRIGGER_DOWN, now);
	fresh = pad->fresh || memcmp(d, &pad->handed, sizeof(*d)) != 0;
	pad->fresh = 0;
	pad->handed = *d;
	return fresh;
}

/* whether anything is held, as far as the last report says: a stick well off its middle, a trigger, a button */
#define STICK_HELD 8000
static int off_middle(int axis)
{
	return axis > STICK_HELD || axis < -STICK_HELD;
}

int pad_state_held(int port)
{
	const struct controller_data_s *d = &pads[port & 3].newest;

	if (port < 0 || port >= 4)
		return 0;
#define HELD(button) if (d->button) return 1;
	BUTTONS(HELD)
#undef HELD
	return d->lt >= TRIGGER_DOWN || d->rt >= TRIGGER_DOWN || off_middle(d->s1_x) || off_middle(d->s1_y) ||
		off_middle(d->s2_x) || off_middle(d->s2_y);
}

extern int usbctrl_set_rumble(int port, uint8_t l, uint8_t r);

void set_controller_rumble(int port, uint8_t l, uint8_t r)
{
	usbctrl_set_rumble(port, l, r);
}
