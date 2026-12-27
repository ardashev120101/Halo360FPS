/* sys_menu: what the system layer shows and what is selected: the guide blade (the Xbox button pressed and let go) and
   the power menu (held). Plain C with no console calls. */
#ifndef SYS_MENU_H
#define SYS_MENU_H

enum sys_screen { SYS_NONE, SYS_BLADE, SYS_POWER };

enum sys_item
{
	SYS_ITEM_RESTART,      /* "Restart console" */
	SYS_ITEM_OFF,          /* "Turn off console" */
	SYS_ITEM_RESUME,       /* the program's own words: "Resume game" */
	SYS_ITEM_LAUNCHER,     /* "Back to launcher" (not in the launcher itself) */
	SYS_ITEM_CONTROLLER,   /* "Turn off controller" (power menu) */
	SYS_ITEM_CANCEL        /* "Cancel" (power menu) */
};

enum sys_action { SYS_ACTION_NONE, SYS_ACTION_RESTART, SYS_ACTION_OFF, SYS_ACTION_LAUNCHER, SYS_ACTION_CONTROLLER_OFF };

#define SYS_MENU_MOST 4

struct sys_menu
{
	enum sys_screen screen;
	int owner;                  /* the port whose controller opened it and drives it */
	int selected;               /* index into the shown screen's items */
	int blade_selected;         /* the blade's, kept while the power menu is over it; -1: no blade is under it */
	int has_launcher;           /* show "Back to launcher" */
	int controller_off;         /* show "Turn off controller": the owner's controller is wireless (sys_menu_open_power) */
};

/* the items of a screen, in order from the top; returns how many */
int sys_menu_items(const struct sys_menu *menu, enum sys_screen screen, enum sys_item *items);

void sys_menu_open_blade(struct sys_menu *menu, int owner);
/* wireless: the owner's controller can be turned off (a wired one cannot: "Turn off controller" is not shown) */
void sys_menu_open_power(struct sys_menu *menu, int owner, int wireless);
void sys_menu_close(struct sys_menu *menu);
/* -1 up, 1 down; stops at the ends */
void sys_menu_move(struct sys_menu *menu, int way);
/* B: the power menu goes back to the blade it was opened over, or closes when there was none; the blade closes */
void sys_menu_back(struct sys_menu *menu);
/* A: what the selected item asks for. Resume and Cancel act at once; an action closes the menu (the program
   carries it out, or, in a test build, only logs it) */
enum sys_action sys_menu_select(struct sys_menu *menu);
enum sys_item sys_menu_selected_item(const struct sys_menu *menu);

const char *sys_action_name(enum sys_action action);

#endif
