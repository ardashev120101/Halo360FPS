/*
ACTOR_COPIES.H

Halo 360 FPS tick-mt (2026-12-23): another actor's record, for a think that asks about him.

The actors' thinks run side by side, each a job, and a think works on its actor's record from its first line to its last: his orders
are wiped and set anew, a target is let go and another taken, how alarmed he is is worked out in steps. Others look at him meanwhile:
does my friend fight, whom does he aim at, which firing position is his. They got whatever stood there at that moment: what was, what
will be, or something that was true neither before nor after.

So before a think changes its actor, his record is copied, and whoever asks for another's is given that copy: he, as he was when the
thinks began, whichever of the two threads came first. The copy is made by the first who needs it, in his own job: the owner before
he begins, or somebody who asks before that. An actor who has no think in this phase is changed by nobody and needs none.

What he remembers of others, his props (source/ai/props.h), is his as well, and his think deletes one, makes another, moves his
target from one to the next. The three that others ask about go into the copy by what they say, not by their numbers: a number
from the copy, looked up in the live list, was found or not by which of the two threads came first.

(An actor's place is asked of his body: actor_get_position_of_another, source/ai/actors.c.)
*/

#ifndef __ACTOR_COPIES_H
#define __ACTOR_COPIES_H

#include "math/real_math.h"

struct actor_datum;

/* the actor's record for the calling think: its own actor's is the live one, another's as it was when the thinks began. Outside the
thinks the live one. NULL: there is no such actor */
struct actor_datum const *actor_of_another(long actor_index);

/* of whom he thinks, by unit; NONE: of nobody */
struct actor_minds
{
	long target_unit_index;                  /* whom he aims at */
	long flee_unit_index;                    /* whom he is running from */
	long retreat_unit_index;                 /* against whom nothing helps (emotions.unopposable_retreat_prop_index) */
	real retreat_distance;                   /* how far he is from that one */
	real_point3d target_position;            /* where he believes the first of them to be */
};

/* the same for these. room: the caller's own, for an answer made at once */
struct actor_minds const *actor_minds_of_another(long actor_index, struct actor_minds *room);

/* a think is about to begin, on its own thread */
void actor_copy_before_think(long actor_index);

/* the thinks of these actors begin; they are over (the game's thread, no job running) */
void actor_copies_begin(long const *actors, int count);
void actor_copies_end(void);

#endif
