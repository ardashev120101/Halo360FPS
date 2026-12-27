/*
AI_AFTER_THINKS.H

Halo 360 FPS tick-mt (2026-12-22): what an actor's think does to what is not its own, done once all have thought
(ai_after_thinks.c). Each function: 1, it is noted and will be done; 0, no thinks run side by side now: the caller does it.
*/

#ifndef __AI_AFTER_THINKS_H
#define __AI_AFTER_THINKS_H

/* its squad's timer is over, for all of the squad, who ask for it in their own thinks; and with some squads all of them see the players, by magic. Of
several who end it in one step the first does */
int ai_later_end_squad_timer(long encounter_index, short squad_index);

/* it changes encounter (it got into a vehicle that a script gave to one, or out of it again) */
int ai_later_change_encounter(long actor_index, long encounter_index, short squad_index);

/* it leaves a conversation, which is then over for all who are in it */
int ai_later_finish_conversation(long conversation_index);

/* a command list of its wakes a script of the level */
int ai_later_wake_script(long thread_index);

/* it has taken a firing position of its encounter: nobody else holds that any more. Of several who took one position in one
step the first in order keeps it */
int ai_later_take_firing_position(long actor_index, short firing_position_index);

/* its unit climbs into a vehicle. Of two who want one seat in one step the first in order gets it */
int ai_later_enter_seat(long unit_index, long vehicle_index, short seat_index);

/* it has decided to throw a grenade, and its encounter waits a while before the next one. Of several of one encounter in one
step the first in order throws (actions.c, actor_action_grenade_turn) */
int ai_later_throw_grenade(long actor_index);

/* its unit, a driver, begins to get out: the vehicle opens for it */
int ai_later_open_vehicle(long vehicle_index);

/* its unit, an infection form, lets go of whom it hangs on: he and the others who hang on him are not its own */
int ai_later_let_go(long unit_index);

/* not a think's, but an object's own job: a door has its group opened or closed (devices.c). Of two that want one group otherwise in one step the last in order has its way, as in the original */
int ai_later_doors(short group_index, float value);

/* the thinks begin (1) or are over (0); the game's thread */
void ai_after_thinks_phase(int begin);

/* for the "tick jobs" lines */
void ai_after_thinks_line(void);

#endif
