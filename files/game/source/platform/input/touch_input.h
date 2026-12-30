/*
TOUCH_INPUT.H

The touchscreen (touch_input.c). Everything here runs on the game's main
thread. The finger events and touch_input_menu_read run under
sdl_platform.c's input lock; touch_input_gamepad, called from
XInputGetState, does not, and reads the same touch_menu state without it.
That is safe only because platform_pump_events and XInputGetState both run
on the game's main thread: a call from any other thread needs the lock.
*/

#ifndef TOUCH_INPUT_H
#define TOUCH_INPUT_H

#include "platform/system/platform.h"
#include "platform/system/sdl_platform.h"

#include <SDL3/SDL_events.h>

/* feeds one finger event to the menus' pointer; x and y are 0..1 of the window */
void touch_input_event(unsigned int type, const SDL_TouchFingerEvent *finger);

/* the window lost the focus: every touch ends without effect */
void touch_input_cancel(void);

/* sets whether the menus' pointer is used (a menu is up); any touch in
progress is dropped so it does not act in the other mode */
void touch_input_menu_set_active(int active);

/* reads what the fingers did in the menus since the last read; pointer is
marked as touch */
void touch_input_menu_read(struct platform_ui_pointer *pointer);

/* outside the menus, presses A for a few polls after a tap when a
cinematic can be skipped, or voted to skip in network co-op: on its skip
button where one shows (game/source/menus/touch_cinematic.c) (the on-screen
controls: touch_input_controls) */
void touch_input_gamepad(XINPUT_GAMEPAD *pad);
/* the taps outside the menus since the last call while the text chat's
on-screen keyboard is up (game/source/online/network_chat.c), and where the
latest was, 0 to 1 across and down the window */
int touch_input_chat_taps(float *x, float *y);

#endif
