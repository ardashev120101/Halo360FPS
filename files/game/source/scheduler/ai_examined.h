/*
AI_EXAMINED.H

Halo 360 FPS tick-mt (2026-12-24): the marks of the places where somebody has been looked for, made in the thinks.

An encounter remembers which of its firing positions its actors have looked at while they search for somebody, who did and when (source/ai/encounters.c, "pursuit"), so that the others go elsewhere. The
actors think side by side: a mark made at once was seen by those who happened to ask later, under a lock, and by nobody who had asked before. Either way went for an answer, but which it was hung on the
threads, and a soldier then went to another place: a play kept on a console (Halo, step 3,367, seven soldiers after one player) could not be played again on the Mac.

So a think's marks are noted and made once all have thought, in the order the thinks are listed in; until then everybody is told of the marks there were before, and of his own. That two choose one place
to look at in one step is settled by their claims, as before (ai_claims.h, _ai_claim_look). And a mark from before the player was last seen, which whoever asks makes void, is made void then, too.
*/

#ifndef __AI_EXAMINED_H
#define __AI_EXAMINED_H

/* 1: noted, and done once all have thought. 0: no thinks run side by side now: the caller does it himself */
int ai_examined_mark(long encounter_index, long actor_index, short position, long since);
int ai_examined_void(long encounter_index, short position, long since);

/* whether thinks run side by side, so that nobody writes marks before they are over */
int ai_examined_at_rest(void);
/* whether the think that asks has marked the place itself in this step */
int ai_examined_by_me(long encounter_index, short position);

/* encounters.c: the two deeds themselves */
void encounter_mark_examined_noted(long encounter_index, long actor_index, short position, long since);
void encounter_examined_void_noted(long encounter_index, short position, long since);

/* the thinks begin (1) or are over (0); the game's thread */
void ai_examined_phase(int begins);
/* for the "tick jobs" lines */
void ai_examined_line(void);

#endif
