/*
HINT_BUTTON.C

Halo 360 FPS: the button a hint shows (hint_button.h).
*/

#include "hint_button.h"

#include <stddef.h>

/* ---------- constants */

enum
{
	/* (input.h: the left bumper is the Xbox's white button) */
	LEFT_BUMPER = 5,
	NUMBER_OF_BUTTONS = 16
};

/* ---------- public code */

short hint_button(unsigned char const *buttons, short number_of_controls, short control)
{
	if (buttons == NULL || control < 0 || control >= number_of_controls || buttons[control] >= NUMBER_OF_BUTTONS)
		return LEFT_BUMPER;
	return buttons[control];
}
