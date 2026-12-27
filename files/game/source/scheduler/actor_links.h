/*
ACTOR_LINKS.H

Halo 360 FPS (2026-12-22): the AI's lists that are no object's and no actor's own (actor_links.c).
*/

#ifndef __ACTOR_LINKS_H
#define __ACTOR_LINKS_H

/* one of them is about to change (source/ai/encounters.c, actors.c): a job that does it is a fault, and is named */
void actor_lists_changing(void);

/* the step's objects phase is over (the game's thread): what the jobs did is said, and with HALO_XENON_LINKS=1 the lists are
looked through */
void actor_links_check(void);

#endif
