/*
AI_CLAIMS.H

Halo 360 FPS tick-mt (2026-12-23): what only one actor can have, chosen in the thinks.

The thinks run side by side, and each is told of the others as they were when the thinks began (actor_copies.h). To most questions
that is an answer the original could have given as well. Not to a choice of what only one can have: a place to shoot from or to hide at,
a seat in a vehicle. In the original whoever thinks second sees that the first has just taken it, and takes another. Told of a moment ago,
all who choose in one step choose the same, and all but one are left standing without: grunts who take fright together, up to half a second
(found by a reviewer of halo_dd97b, which was not installed for it).

So such a thing is claimed here, in one atomic step, when it is chosen. Whoever asks first has it for this step; whoever comes after him
is told so, and chooses among what is left as if the other had held it all along. Who of two comes first hangs on the threads, as it hung
on the order of a list: either is right, and both know which of them it was.

And where only so many may do a thing at once, those who begin it in one step each counted the others as they were before: each claims one
of the places that were free then. And a place where somebody is looked for may be several's, but each finds it the poorer for those who chose it
before him: whoever comes second is told so by his claim, and takes that off before he compares again.

Claim nothing that the original lets all have: the first form of the chase's places kept whole groups of the flood at their posts, for which the
original has no limit, and that of the places to look at sent searchers home (found by a reviewer of halo_dd98a, which was not installed for it).

A claim holds until the thinks are over. What follows from it (he who had the place before loses it, the climb into the seat) is done then, as
before (ai_after_thinks.h). Outside the thinks everything can be had: there one comes after the other.
*/

#ifndef __AI_CLAIMS_H
#define __AI_CLAIMS_H

enum
{
	_ai_claim_firing_position,      /* of an encounter: he will go there */
	_ai_claim_seat,                 /* of a vehicle: he sets out for it */
	_ai_claim_entry,                /* ... he climbs in now */
	_ai_claim_giving_up,            /* ... he gives it up, for another is nearer. One of those who are on their way, so that not all do */
	_ai_claim_search,               /* of an encounter: one of those who may look for somebody at once (source/ai/encounters.h) */
	_ai_claim_pursuit,              /* ... who may go after somebody at once */
	_ai_claim_look,                 /* of an encounter: a firing position where he will look for somebody. Refused: another chose it before him in this step */
	NUMBER_OF_AI_CLAIMS
};

/* 1: it is his. 0: another has claimed it in this step. owner_index: the encounter, the vehicle; number: the position, the seat */
int ai_claim(short claim, long owner_index, short number, long actor_index);

/* he cannot make use of it after all: the next one who asks has it */
void ai_claim_give_back(short claim, long owner_index, short number, long actor_index);

/* 1: one of the places number from and up to below is his. 0: others have claimed them all in this step */
int ai_claim_one_of(short claim, long owner_index, short from, short below, long actor_index);

/* the same asked beforehand: is one of them left? (It may be gone a moment later) */
int ai_claim_left(short claim, long owner_index, short from, short below, long actor_index);

/* the firing position that another actor has claimed in this step; NONE: none, or he is the one who asks */
short ai_claimed_firing_position(long actor_index);
/* he sets out in this step, to look for somebody or after him; and whether another has */
void ai_set_out(long actor_index);
int ai_has_set_out(long actor_index);

/* around asking who has set out and setting out oneself (1 before, 0 after it): one at a time, under the step's shared lock. Of an elite and two grunts who
set out in one step either he is told of them, and stays as their leader, or they come after him, and find one place less */
void ai_claims_setting_out(int begins);

/* the thinks begin; they are over (the game's thread, no job running) */
void ai_claims_begin(void);
void ai_claims_end(void);

/* for the "tick jobs" lines */
void ai_claims_line(void);

#endif
