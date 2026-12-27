/*
HINT_BUTTON.H

Halo 360 FPS: the button a hint shows for what it tells the player to do ("Use
[button] when zoomed in to activate night vision"): the one the player's own
profile has on it, now. Where that has none, the left bumper
(2026-12-24: "whatever button is currently assigned from current profile. null
safe function. if value is null, default to showing LB"). Knows nothing of the
game.
*/
#ifndef HALO_HINT_BUTTON_H
#define HALO_HINT_BUTTON_H

/* buttons: the profile's, one for each of the game's controls
(input_abstraction.h, game_control_to_xbox_buttons), or NULL. The result is a
button's number as the gamepad has them (input.h), which is its picture's place
among the HUD's button icons too */
short hint_button(unsigned char const *buttons, short number_of_controls, short control);

#endif
