/*
BUTTON_LAYOUTS.H

Halo 360 FPS: which button does what in each button layout, for the settings
pages' picture of the controller (options_draw.c), and the layouts' names and
order in the menu. The original's five and the port's three are
player_ui.c's (set_local_player_controls_from_player_profile), which the game plays by.
Knows nothing of the
game. The layouts of one's own (2026-12-23) are in the settings
pages' file (options_file.h), which is given here once it is read.
*/
#ifndef HALO_BUTTON_LAYOUTS_H
#define HALO_BUTTON_LAYOUTS_H

#include <stddef.h>

struct options_file;
struct own_button_layout;

/* (the game's gamepad buttons, input.h: the Xbox's black and white are the
Xbox 360's right and left bumper) */
enum
{
	_layout_button_a,
	_layout_button_b,
	_layout_button_x,
	_layout_button_y,
	_layout_button_right_bumper,
	_layout_button_left_bumper,
	_layout_button_left_trigger,
	_layout_button_right_trigger,
	_layout_button_dpad_left = 10,
	_layout_button_start = 12,
	_layout_button_back,
	_layout_button_left_stick,
	_layout_button_right_stick,
	NUMBER_OF_LAYOUT_BUTTONS
};

/* (the game's controls, input_abstraction.c) */
enum
{
	_layout_action_jump,
	_layout_action_switch_grenade,
	_layout_action_action,
	_layout_action_switch_weapon,
	_layout_action_melee,
	_layout_action_flashlight,
	_layout_action_throw_grenade,
	_layout_action_fire,
	_layout_action_start,
	_layout_action_back,
	_layout_action_crouch,
	_layout_action_zoom,
	NUMBER_OF_LAYOUT_ACTIONS
};

enum
{
	/* player_profile.h's button presets */
	NUMBER_OF_MADE_BUTTON_LAYOUTS = 8
};

/* the file the layouts of one's own are in */
void button_layouts_begin(struct options_file *file);
/* the layouts to choose from, in the menu's order, one's own last; how many */
short button_layouts_list(unsigned char *layouts, short maximum);
/* a layout's name in the menu; of a number there is no layout for, the
standard one's, as the game plays that */
void button_layout_name(unsigned char layout, wchar_t *name, short length);
/* the button of each action */
void button_layout_buttons(unsigned char layout, unsigned char *buttons);
/* what a button does in a layout ("" for nothing), and whether that is
something else than in the standard one */
char const *button_layout_action_name(unsigned char layout, short button);
int button_layout_action_differs(unsigned char layout, short button);

/* one's own: the layout of a number, or NULL; whether there is room for
another; one more, under a new number (0: no room), one changed, one gone */
struct own_button_layout *button_layout_own(unsigned char layout);
int button_layouts_room(void);
unsigned char button_layout_add(struct own_button_layout const *made);
void button_layout_change(struct own_button_layout const *changed);
void button_layout_remove(unsigned char layout);
/* a new layout to change, its buttons another's, its name the original's for
something new ("New001") */
void button_layout_copy(unsigned char layout, struct own_button_layout *made);
/* an action (_layout_action_...) in a layout being made: its button; another
button for it, whose action takes the one it had */
unsigned char button_layout_own_button(struct own_button_layout const *layout, short action);
int button_layout_trade(struct own_button_layout *layout, short action, short button);

#endif
