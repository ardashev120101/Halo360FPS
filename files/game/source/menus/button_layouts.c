/*
BUTTON_LAYOUTS.C

Halo 360 FPS: the button layouts as tables (button_layouts.h says what for).
*/

#include "button_layouts.h"
#include "options_file.h"

#include <string.h>

/* ---------- constants */

enum { A, B, X, Y, RB, LB, LT, RT, LEFT = 10, START = 12, BACK, LS, RS };

struct made_layout
{
	char const *name;
	unsigned char buttons[NUMBER_OF_LAYOUT_ACTIONS];
};

/* by player_profile.h's presets */
static struct made_layout const made_layouts[NUMBER_OF_MADE_BUTTON_LAYOUTS] =
{
	/* jump, switch grenade, action, switch weapon, melee, flashlight, throw grenade, fire, start, back, crouch, zoom */
	{ "DEFAULT", { A, RB, X, Y, B, LB, LT, RT, START, BACK, LS, RS } },
	{ "SOUTHPAW", { A, RB, X, Y, B, LB, RT, LT, START, BACK, LS, RS } },
	{ "JUMPY", { LT, RB, X, Y, B, LB, A, RT, START, BACK, LS, RS } },
	{ "BOXER", { A, RB, X, Y, LT, LB, B, RT, START, BACK, LS, RS } },
	{ "GREEN THUMB", { A, RB, X, Y, RS, LB, LT, RT, START, BACK, LS, B } },
	{ "BUMPER JUMPER", { LB, A, B, Y, RB, X, LT, RT, START, BACK, LS, RS } },
	{ "FISHSTICKS", { A, LEFT, X, Y, RS, LB, RB, RT, START, BACK, B, LT } },
	{ "RECON", { A, LB, RB, Y, B, X, LT, RT, START, BACK, LS, RS } }
};
static unsigned char const menu_order[NUMBER_OF_MADE_BUTTON_LAYOUTS] = { 0, 1, 2, 3, 4, 5, 7, 6 };

static char const *const action_names[NUMBER_OF_LAYOUT_ACTIONS] =
{
	"Jump", "Switch Grenade", "Action/Reload", "Switch Weapon", "Melee Attack", "Flashlight On/Off",
	"Throw Grenade", "Fire Weapon", "Start Button", "Back Button", "Crouch", "Scope Zoom"
};

/* a layout of one's own has the ten actions that can be moved, in this order */
static unsigned char const own_actions[OWN_BUTTON_LAYOUT_ACTIONS] =
{
	_layout_action_jump, _layout_action_switch_grenade, _layout_action_action, _layout_action_switch_weapon, _layout_action_melee,
	_layout_action_flashlight, _layout_action_throw_grenade, _layout_action_fire, _layout_action_crouch, _layout_action_zoom
};

/* ---------- globals */

static struct options_file *own_file;

/* ---------- private code */

static struct made_layout const *made_layout(unsigned char layout)
{
	return &made_layouts[layout < NUMBER_OF_MADE_BUTTON_LAYOUTS ? layout : 0];
}

static short own_place(short action)
{
	short place;

	for (place = 0; place < OWN_BUTTON_LAYOUT_ACTIONS; place++)
		if (own_actions[place] == action)
			return place;
	return -1;
}

static short layout_action(unsigned char layout, short button)
{
	unsigned char buttons[NUMBER_OF_LAYOUT_ACTIONS];
	short action;

	button_layout_buttons(layout, buttons);
	for (action = 0; action < NUMBER_OF_LAYOUT_ACTIONS; action++)
		if (buttons[action] == button)
			return action;
	return -1;
}

/* the original's name for what has none yet, the first that no layout has:
"New001" */
static void untitled_name(unsigned short *name)
{
	short number, index, letter;

	memset(name, 0, OWN_BUTTON_LAYOUT_NAME_LENGTH * sizeof(*name));
	name[0] = 'N', name[1] = 'e', name[2] = 'w', name[3] = name[4] = '0';
	for (number = 1; number <= 9; number++)
	{
		int taken = 0;

		name[5] = (unsigned short)('0' + number);
		for (index = 0; own_file && index < MAXIMUM_OWN_BUTTON_LAYOUTS; index++)
		{
			struct own_button_layout const *own = &own_file->layouts[index];

			for (letter = 0; letter < OWN_BUTTON_LAYOUT_NAME_LENGTH && own->name[letter] == name[letter]; letter++) {}
			taken |= own->number && letter == OWN_BUTTON_LAYOUT_NAME_LENGTH;
		}
		if (!taken)
			return;
	}
}

/* ---------- public code */

void button_layouts_begin(struct options_file *file)
{
	own_file = file;
}

struct own_button_layout *button_layout_own(unsigned char layout)
{
	short index;

	if (own_file && layout >= FIRST_OWN_BUTTON_LAYOUT)
		for (index = 0; index < MAXIMUM_OWN_BUTTON_LAYOUTS; index++)
			if (own_file->layouts[index].number == layout)
				return &own_file->layouts[index];
	return NULL;
}

short button_layouts_list(unsigned char *layouts, short maximum)
{
	short count, index;

	for (count = 0; count < NUMBER_OF_MADE_BUTTON_LAYOUTS && count < maximum; count++)
		layouts[count] = menu_order[count];
	for (index = 0; own_file && index < MAXIMUM_OWN_BUTTON_LAYOUTS && count < maximum; index++)
		if (own_file->layouts[index].number)
			layouts[count++] = own_file->layouts[index].number;
	return count;
}

void button_layout_name(unsigned char layout, wchar_t *name, short length)
{
	struct own_button_layout const *own = button_layout_own(layout);
	char const *made = made_layout(layout)->name;
	short index;

	for (index = 0; index < length - 1; index++)
	{
		wchar_t letter = own ? (wchar_t)(index < OWN_BUTTON_LAYOUT_NAME_LENGTH ? own->name[index] : 0) : (wchar_t)(unsigned char)made[index];

		if (!letter)
			break;
		name[index] = letter;
	}
	name[index] = 0;
}

void button_layout_buttons(unsigned char layout, unsigned char *buttons)
{
	struct own_button_layout const *own = button_layout_own(layout);
	short place;

	memcpy(buttons, made_layout(layout)->buttons, NUMBER_OF_LAYOUT_ACTIONS);
	for (place = 0; own && place < OWN_BUTTON_LAYOUT_ACTIONS; place++)
		buttons[own_actions[place]] = own->buttons[place];
}

char const *button_layout_action_name(unsigned char layout, short button)
{
	short action = layout_action(layout, button);

	return action < 0 ? "" : action_names[action];
}

int button_layout_action_differs(unsigned char layout, short button)
{
	return layout_action(layout, button) != layout_action(0, button);
}

int button_layouts_room(void)
{
	short index;

	for (index = 0; own_file && index < MAXIMUM_OWN_BUTTON_LAYOUTS; index++)
		if (!own_file->layouts[index].number)
			return 1;
	return 0;
}

unsigned char button_layout_add(struct own_button_layout const *made)
{
	short index, tries;

	for (index = 0; own_file && index < MAXIMUM_OWN_BUTTON_LAYOUTS; index++)
	{
		if (own_file->layouts[index].number)
			continue;
		/* (after 128 layouts the numbers begin again, past those there are) */
		for (tries = 0; tries < 128; tries++)
		{
			unsigned char number = own_file->next_layout < FIRST_OWN_BUTTON_LAYOUT ? FIRST_OWN_BUTTON_LAYOUT : own_file->next_layout;

			own_file->next_layout = (unsigned char)(number == 255 ? FIRST_OWN_BUTTON_LAYOUT : number + 1);
			if (!button_layout_own(number))
			{
				own_file->layouts[index] = *made;
				own_file->layouts[index].number = number;
				return number;
			}
		}
	}
	return 0;
}

void button_layout_change(struct own_button_layout const *changed)
{
	struct own_button_layout *own = button_layout_own(changed->number);

	if (own)
		*own = *changed;
}

void button_layout_remove(unsigned char layout)
{
	struct own_button_layout *own = button_layout_own(layout);

	if (own)
		memset(own, 0, sizeof(*own));
}

void button_layout_copy(unsigned char layout, struct own_button_layout *made)
{
	unsigned char buttons[NUMBER_OF_LAYOUT_ACTIONS];
	unsigned long used = 0;
	short place, button;

	memset(made, 0, sizeof(*made));
	untitled_name(made->name);
	button_layout_buttons(layout, buttons);
	for (place = 0; place < OWN_BUTTON_LAYOUT_ACTIONS; place++)
	{
		made->buttons[place] = buttons[own_actions[place]];
		used |= 1UL << made->buttons[place];
	}
	/* (Fishsticks has an action on the pad's left, which one's own cannot:
	it gets the button that layout leaves out) */
	for (place = 0; place < OWN_BUTTON_LAYOUT_ACTIONS; place++)
		if (made->buttons[place] == _layout_button_dpad_left)
			for (button = 0; button < NUMBER_OF_LAYOUT_BUTTONS; button++)
				if ((button < 8 || button >= _layout_button_left_stick) && !(used & 1UL << button))
					made->buttons[place] = (unsigned char)button;
}

unsigned char button_layout_own_button(struct own_button_layout const *layout, short action)
{
	short place = own_place(action);

	return place < 0 ? 0 : layout->buttons[place];
}

int button_layout_trade(struct own_button_layout *layout, short action, short button)
{
	short place = own_place(action), other;

	if (place < 0)
		return 0;
	for (other = 0; other < OWN_BUTTON_LAYOUT_ACTIONS; other++)
	{
		if (layout->buttons[other] == button)
		{
			layout->buttons[other] = layout->buttons[place];
			layout->buttons[place] = (unsigned char)button;
			return 1;
		}
	}
	/* (START, Back, the pad: they stay what they are) */
	return 0;
}
