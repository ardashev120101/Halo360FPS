/*
PADS_MOTORS.C

The controllers' motors. The program says how strong they are to run, each frame and for a little longer than one. The USB
bus is the drives' too, so nothing is sent there and then: the strength is kept, and whoever looks at the controllers under
the lock sends it (pads_bus.c) when it has changed.
*/
#include "pads_inside.h"

void set_controller_rumble(int port, uint8_t left, uint8_t right);   /* usb/pad_state.c, by libxenon's name (input/input.h) */

#define BETWEEN_SENDS (15 * PADS_TICKS_PER_MS)   /* the bus has few places for requests. (A stop waits for nothing: there may be no look after this one) */
#define SLACK (1000 * PADS_TICKS_PER_MS)
#define LONGEST 40000u                           /* ms, for one wish */

/* what is wished for each pad (the left motor in the high byte), since when and for how long */
static volatile uint32_t wished[PADS], wished_at[PADS], length[PADS];

void pads_vibrate(int pad, unsigned int left, unsigned int right, unsigned int milliseconds)
{
	if (pad < 0 || pad >= PADS)
		return;
	length[pad] = (milliseconds > LONGEST ? LONGEST : milliseconds) * PADS_TICKS_PER_MS;
	wished_at[pad] = pads_ticks();
	__atomic_thread_fence(__ATOMIC_RELEASE);
	wished[pad] = (left > 0xffff ? 0xff : left >> 8) << 8 | (right > 0xffff ? 0xff : right >> 8);
}

/* A wish that is over stays over, however often the clock comes round (pads_clock.h). Until 2026-12-24 the motors began by
   themselves when a program had asked for nothing for 43 seconds, as while a level loads. (SLACK: the wish may be of another
   thread, made a moment after this one looked at the clock) */
static int is_over(int pad, uint32_t now)
{
	static uint32_t ended[PADS];
	static uint8_t has_ended[PADS];
	uint32_t at = wished_at[pad];

	if (!has_ended[pad] || ended[pad] != at)
	{
		has_ended[pad] = now - at + SLACK > length[pad] + SLACK;
		ended[pad] = at;
	}
	return has_ended[pad];
}

void pads_motors_send(void)
{
	static uint32_t sent[PADS], sent_at[PADS];
	uint32_t now = pads_ticks(), strength[PADS] = { 0 };
	int pad, place;

	for (pad = 0; pad < PADS; pad++)
	{
		int over = is_over(pad, now);

		place = pads_place(pad);
		if (!over && place >= 0 && place < PADS && !(pads_program.still && *pads_program.still))
			strength[place] = wished[pad];
	}
	for (place = 0; place < PADS; place++)
	{
		if (strength[place] == sent[place] || (strength[place] && now - sent_at[place] < BETWEEN_SENDS))
			continue;
		set_controller_rumble(place, (uint8_t)(strength[place] >> 8), (uint8_t)strength[place]);
		sent[place] = strength[place];
		sent_at[place] = now;
	}
}
