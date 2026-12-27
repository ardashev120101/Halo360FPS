/*
AI_SPEECH_QUEUE.H

Halo 360 FPS tick-mt (2026-12-21): what units say inside the tick's jobs, told after them.

What a unit says is heard by every friendly actor within 30 units, and each takes the speaker into its own list of props
(source/ai/ai_communication.c, ai_communication_notify); a line that ends looks for an actor to answer it; an event looks
among all the actors near for one to speak of it. All of that writes into actors other jobs own, from a unit's update in
the objects phase and from an actor's think in the thinks'. Two jobs that linked a prop into one actor's list at once
broke it, and the game crashed in b40's heavy fight: halo_dd20, 39 seconds in (unit_dialogue_update, ai_communication_notify, prop_new_unacknowledged; 74 links
into other actors' lists from object jobs in the ten seconds before), and halo_tg16 and halo_db3 before it.

Inside a job each of the four calls is kept with its packet and made on the game's thread after the phase, in the jobs'
order, after the other notices (ai_notice_queue.c). One that finds no place (64 a thread a phase) is left out and counted:
it must not be told from a job.
*/
#ifndef __AI_SPEECH_QUEUE_H
#define __AI_SPEECH_QUEUE_H

struct ai_information_packet;
struct ai_information_data;

/* nonzero: kept for after the phase (or left out for want of a place), and the caller returns; 0: not inside a job, told
now as always */
int ai_speech_started(long unit_index, short priority, short vocalization_type,
	struct ai_information_packet const *information);
int ai_speech_heard(long unit_index, short priority, short vocalization_type,
	struct ai_information_packet const *information);
int ai_speech_ended(long unit_index, short priority, short vocalization_type, boolean reply_to_player,
	long reply_actor_index, struct ai_information_packet const *information);
int ai_speech_event(short communication_type, long subject_unit_index, long cause_unit_index, short hostility,
	short damage_type, short information_type, struct ai_information_data const *information_data);

/* the phase begins (1) or ends (0: all of it told); the game's thread (tick_jobs.c). And its line in the log */
void ai_speech_queue_phase(int begin);
void ai_speech_queue_line(void);

#endif
