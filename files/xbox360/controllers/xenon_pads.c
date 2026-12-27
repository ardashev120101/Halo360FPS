/*
XENON_PADS.C (xsdk)

The controllers inside the Xbox's own system. Everything that a program reads of them is the library's, as on libxenon (Halo 360 FPS xenon-controllers: a press between two looks is kept, whose controller is whose, the motors'
stop, one that has gone); its files are the same. What it asks libxenon's USB driver there is answered here by the Xbox's own: usb_do_poll takes what each of the four says now, which is the very report our driver would
have got, and hands it on as that driver does.
*/
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <input/input.h>

#include "xbox360/door.h"

void pad_state_gone(int port);      /* libraries/xenon-controllers/usb/pad_state.c */
int pad_line_says;                  /* (its own lines are of the USB line, which is not ours here) */
void pad_line_look(void) { }
void pad_line_say(void) { }

/* the report's bits, as the USB driver reads them */
enum { UP = 1, DOWN = 2, LEFT = 4, RIGHT = 8, START = 0x10, BACK = 0x20, LEFT_STICK = 0x40, RIGHT_STICK = 0x80, LB = 0x100, RB = 0x200, A = 0x1000, B = 0x2000, X = 0x4000, Y = 0x8000 };

void usb_do_poll(void)
{
	static uint32_t numbers[4];
	static unsigned char there[4];
	struct door_pad pads[4];
	int place;

	door_pads(pads);
	for (place = 0; place < 4; place++)
	{
		const struct door_pad *const pad = &pads[place];
		struct controller_data_s state;

		if (!pad->there)
		{
			if (there[place])
			{
				/* (nothing stays held by one that has gone) */
				memset(&state, 0, sizeof(state));
				set_controller_data(place, &state);
				pad_state_gone(place);
				printf("xenon: controller %d has gone\n", place);
			}
			there[place] = 0;
			continue;
		}
		if (there[place] && pad->number == numbers[place])
			continue;
		if (!there[place])
			printf("xenon: controller %d is there\n", place);
		there[place] = 1;
		numbers[place] = pad->number;
		memset(&state, 0, sizeof(state));
		state.s1_x = pad->lx;
		state.s1_y = pad->ly;
		state.s2_x = pad->rx;
		state.s2_y = pad->ry;
		state.lt = pad->lt;
		state.rt = pad->rt;
#define BUTTON(name, bit) state.name = (pad->buttons & (bit)) != 0;
		BUTTON(s1_z, LEFT_STICK) BUTTON(s2_z, RIGHT_STICK) BUTTON(lb, LB) BUTTON(rb, RB) BUTTON(start, START) BUTTON(back, BACK) BUTTON(a, A) BUTTON(b, B) BUTTON(x, X) BUTTON(y, Y) BUTTON(up, UP) BUTTON(down, DOWN)
		BUTTON(left, LEFT) BUTTON(right, RIGHT)
#undef BUTTON
		set_controller_data(place, &state);
	}
}

int usbctrl_set_rumble(int port, uint8_t left, uint8_t right)
{
	door_rumble((uint32_t)port, left, right);
	return 0;
}
