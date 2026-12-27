/*
PLAY_INPUTS.H

Halo 360 FPS (2026-12-23): what the players at this machine did, step by step, kept so that a play can be played
again as it was.
*/

#ifndef __PLAY_INPUTS_H
#define __PLAY_INPUTS_H
#pragma once

struct player_action;

/* what else happened between two steps, that no step's rules decide */
enum
{
	_play_inputs_saved = 1,     /* a checkpoint was taken */
	_play_inputs_skipped = 2,   /* a film was skipped */
	_play_inputs_reverted = 4,  /* the game went back to its checkpoint */
};

/* (players.c) a step's actions as the step takes them, before the bots add theirs: written down, or, when a play is played
again, put in the place of what is there */
void play_inputs_step(struct player_action *actions);

/* (main.c, between two steps) */
void play_inputs_note(int what);

/* (game_sound.c, between two steps) a speaker's mouth is about to be opened so far by his sound: written down. FALSE: a play is
played again, and its mouths are put in at the steps: this one is to be left */
boolean play_inputs_mouth(long unit_index, real open);

/* (ai_claims.c, inside a think; any thread) what an actor was told that hangs on who of several came first: what only one can have, who else sets out. On a console
that is whichever thread was quicker, so an answer other than the one he would have had alone is written down, by the think's actor and the question's number in it. A play that is played
again gives those answers, and to every other question the one he would have had alone; one whose record has none (before 2026-12-24) goes by its own */
long play_inputs_answer(long actor_index, long number, long answer, long alone);

/* (main.c) whether a checkpoint is taken now, given whether the rules would: they are asked once a picture, and which step that is
after depends on how long the pictures took. A play that is played again takes it where it was taken then */
boolean play_inputs_saves(boolean would);

#endif /* __PLAY_INPUTS_H */
