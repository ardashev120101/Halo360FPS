/* sys_menu: see sys_menu.h. */
#include "sys_menu.h"

int sys_menu_items(const struct sys_menu *menu, enum sys_screen screen, enum sys_item *items)
{
	int count = 0;

	if (screen == SYS_BLADE)
	{
		items[count++] = SYS_ITEM_RESTART;
		items[count++] = SYS_ITEM_OFF;
		items[count++] = SYS_ITEM_RESUME;
		if (menu->has_launcher)
			items[count++] = SYS_ITEM_LAUNCHER;
	}
	else if (screen == SYS_POWER)
	{
		items[count++] = SYS_ITEM_OFF;
		items[count++] = SYS_ITEM_RESTART;
		if (menu->controller_off)
			items[count++] = SYS_ITEM_CONTROLLER;
		items[count++] = SYS_ITEM_CANCEL;
	}
	return count;
}

/* the index of an item on the shown screen, or 0 */
static int index_of(const struct sys_menu *menu, enum sys_item item)
{
	enum sys_item items[SYS_MENU_MOST];
	int count = sys_menu_items(menu, menu->screen, items), index;

	for (index = 0; index < count; index++)
		if (items[index] == item)
			return index;
	return 0;
}

/* (the blade starts on Resume and the power menu on Cancel: a stray A changes nothing) */
void sys_menu_open_blade(struct sys_menu *menu, int owner)
{
	menu->screen = SYS_BLADE;
	menu->owner = owner;
	menu->selected = index_of(menu, SYS_ITEM_RESUME);
}

void sys_menu_open_power(struct sys_menu *menu, int owner, int wireless)
{
	menu->blade_selected = menu->screen == SYS_BLADE ? menu->selected : -1;
	menu->controller_off = wireless;
	menu->screen = SYS_POWER;
	menu->owner = owner;
	menu->selected = index_of(menu, SYS_ITEM_CANCEL);
}

void sys_menu_close(struct sys_menu *menu)
{
	menu->screen = SYS_NONE;
	menu->owner = -1;
}

void sys_menu_move(struct sys_menu *menu, int way)
{
	enum sys_item items[SYS_MENU_MOST];
	int count = sys_menu_items(menu, menu->screen, items), to = menu->selected + way;

	if (to >= 0 && to < count)
		menu->selected = to;
}

void sys_menu_back(struct sys_menu *menu)
{
	if (menu->screen == SYS_POWER && menu->blade_selected >= 0)
	{
		menu->screen = SYS_BLADE;
		menu->selected = menu->blade_selected;
	}
	else
		sys_menu_close(menu);
}

enum sys_item sys_menu_selected_item(const struct sys_menu *menu)
{
	enum sys_item items[SYS_MENU_MOST];
	int count = sys_menu_items(menu, menu->screen, items);

	return count ? items[menu->selected < count ? menu->selected : 0] : SYS_ITEM_RESUME;
}

enum sys_action sys_menu_select(struct sys_menu *menu)
{
	enum sys_action action = SYS_ACTION_NONE;

	if (menu->screen == SYS_NONE)
		return SYS_ACTION_NONE;
	switch (sys_menu_selected_item(menu))
	{
	case SYS_ITEM_RESTART: action = SYS_ACTION_RESTART; break;
	case SYS_ITEM_OFF: action = SYS_ACTION_OFF; break;
	case SYS_ITEM_LAUNCHER: action = SYS_ACTION_LAUNCHER; break;
	case SYS_ITEM_CONTROLLER: action = SYS_ACTION_CONTROLLER_OFF; break;
	case SYS_ITEM_RESUME: sys_menu_close(menu); return SYS_ACTION_NONE;
	case SYS_ITEM_CANCEL: sys_menu_back(menu); return SYS_ACTION_NONE;
	}
	return action;
}

const char *sys_action_name(enum sys_action action)
{
	switch (action)
	{
	case SYS_ACTION_RESTART: return "restart console";
	case SYS_ACTION_OFF: return "turn off console";
	case SYS_ACTION_LAUNCHER: return "back to launcher";
	case SYS_ACTION_CONTROLLER_OFF: return "turn off controller";
	default: return "none";
	}
}
