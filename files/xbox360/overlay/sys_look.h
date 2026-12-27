/* sys_look: the guide blade and the power menu as triangles (2026-12-15), drawn after mockups: the same places,
   sizes and colours, in the mockups' 960x540 units. What is left out: the brushed-metal noise and the
   blurred shadows (drawn as soft edges), and the mockup's font (Overpass is used, sys_font.h).

   The selected row is drawn more clearly than in the mockup (2026-12-15): a lighter button, a green
   outline and the green glow above and below it. */
#ifndef SYS_LOOK_H
#define SYS_LOOK_H

#include "sys_draw.h"
#include "sys_menu.h"

/* what the program says about itself (any may be NULL or empty) */
struct sys_texts
{
	const char *title;      /* "Halo CE 0.5.621" */
	const char *subtitle;   /* "Blood Gulch, Normal" */
	const char *wordmark;   /* "HALO" */
	const char *resume;     /* "Resume game" (default "Resume") */
	const char *clock;      /* "11:30  PM", or none when the time is not known */
};

/* the picture under the menu dimmed, then the menu's screen; nothing for SYS_NONE. Returns how many of the list's
   vertices are the dimming's (they come first: the blade slides over it, sys_slide.h) */
int sys_look_draw(struct sys_list *list, const struct sys_menu *menu, const struct sys_texts *texts);

#endif
