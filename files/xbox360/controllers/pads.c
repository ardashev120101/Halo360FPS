/* pads.c: the four controllers as the Xbox's own driver has them. It never waits; how old a state is, the game's own lines say (xenon: delay). */
#include "xbox360/behind.h"

/* (imports.txt. The raw state is the controller's whoever has it: while a page of the system's is open the usual one says that nothing is held) */
extern uint32_t XamInputGetKeystroke(uint32_t user_index, uint32_t flags, void *stroke);
extern uint32_t XamInputRawState(uint32_t user_index, uint32_t flags, INPUT_STATE *state);

/* the buttons that are held on any controller, past the system's page */
uint32_t pads_raw_buttons(void)
{
	uint32_t place, held = 0;

	for (place = 0; place < 4; place++)
	{
		INPUT_STATE state;

		if (XamInputRawState(place, 0, &state) == ERROR_SUCCESS)
			held |= state.gamepad.buttons;
	}
	return held;
}

void behind_pads(struct door_pad pads[4])
{
	uint32_t place;

	for (place = 0; place < 4; place++)
	{
		INPUT_STATE state;
		struct door_pad *const pad = &pads[place];

		pad->there = (guide_is_dead() ? XamInputRawState : XamInputGetState)(place, 0, &state) == ERROR_SUCCESS;
		if (!pad->there)
			continue;
		pad->number = state.packet_number;
		pad->buttons = state.gamepad.buttons;
		pad->lt = state.gamepad.left_trigger;
		pad->rt = state.gamepad.right_trigger;
		pad->lx = state.gamepad.thumb_lx;
		pad->ly = state.gamepad.thumb_ly;
		pad->rx = state.gamepad.thumb_rx;
		pad->ry = state.gamepad.thumb_ry;
	}
}

void behind_rumble(uint32_t place, uint32_t left, uint32_t right)
{
	const INPUT_VIBRATION motors = { .left_motor_speed = (uint16_t)(left * 257), .right_motor_speed = (uint16_t)(right * 257) };

	XamInputSetState(place, 0, &motors);
}

uint32_t behind_key(void)
{
	enum { ANYBODY = 0xFF, ANY_DEVICE = 0xFF, DOWN = 1, REPEATED = 4 };
	struct { uint16_t key, letter, how; uint8_t place, code; } stroke;   /* (xenia:src/xenia/hid/input.h) */
	int tries;

	_Static_assert(sizeof stroke == 8, "the system fills in 8 bytes");
	for (tries = 0; tries < 32 && XamInputGetKeystroke(ANYBODY, ANY_DEVICE, &stroke) == ERROR_SUCCESS; tries++)
		if ((stroke.how & (DOWN | REPEATED)) == DOWN)
			return stroke.key;
	return 0;
}
