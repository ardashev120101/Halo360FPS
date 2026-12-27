/*
AI_SPEECH_QUEUE.C: see ai_speech_queue.h.
*/
#include "cseries.h"
#include "ai/ai.h"
#include "ai/ai_communication.h"
#include "phase_queue.h"
#include "ai_speech_queue.h"

void platform_log(char const *format, ...);
int tick_job_semantics(void);
void *object_try_and_get_and_verify_type(long object_index, unsigned long valid_type_flags);

enum { SPEECH_STARTED, SPEECH_HEARD, SPEECH_ENDED, SPEECH_EVENT, SPEECH_KINDS };

struct ai_speech
{
	struct phase_queue_record header;
	short kind;
	short first, second;               /* the line's priority and kind; an event's kind and hostility */
	short damage_type, information_type;   /* an event's */
	boolean reply_to_player;
	boolean informed;                  /* information holds something */
	long unit_index;                   /* who speaks; an event's subject */
	long other_index;                  /* a line's end: the actor that is to answer; an event: the unit that caused it */
	struct ai_information_packet information;   /* (an event's: its information_data alone) */
};

static struct phase_queue speech_queue = { sizeof(struct ai_speech), 64 };
static int telling;
static unsigned long told[SPEECH_KINDS], gone, left_out;

/* inside a job: a place for the call (NULL: none left), and *inside set */
static struct ai_speech *speech_new(short kind, long unit_index, long other_index, int *inside)
{
	struct ai_speech *speech;

	*inside = !telling && tick_job_semantics();
	if (!*inside)
		return NULL;
	speech = phase_queue_add(&speech_queue);
	if (!speech)
	{
		__sync_fetch_and_add(&left_out, 1);
		return NULL;
	}
	speech->kind = kind;
	speech->first = speech->second = speech->damage_type = speech->information_type = NONE;
	speech->reply_to_player = FALSE;
	speech->informed = FALSE;
	speech->unit_index = unit_index;
	speech->other_index = other_index;
	return speech;
}

static int line_kept(short kind, long unit_index, short priority, short vocalization_type, boolean reply_to_player,
	long reply_actor_index, struct ai_information_packet const *information)
{
	int inside;
	struct ai_speech *speech = speech_new(kind, unit_index, reply_actor_index, &inside);

	if (speech)
	{
		speech->first = priority, speech->second = vocalization_type;
		speech->reply_to_player = reply_to_player;
		speech->informed = information != NULL;
		if (information)
			speech->information = *information;
	}
	return inside;
}

int ai_speech_started(long unit_index, short priority, short vocalization_type,
	struct ai_information_packet const *information)
{
	return line_kept(SPEECH_STARTED, unit_index, priority, vocalization_type, FALSE, NONE, information);
}

int ai_speech_heard(long unit_index, short priority, short vocalization_type,
	struct ai_information_packet const *information)
{
	return line_kept(SPEECH_HEARD, unit_index, priority, vocalization_type, FALSE, NONE, information);
}

int ai_speech_ended(long unit_index, short priority, short vocalization_type, boolean reply_to_player,
	long reply_actor_index, struct ai_information_packet const *information)
{
	return line_kept(SPEECH_ENDED, unit_index, priority, vocalization_type, reply_to_player, reply_actor_index,
		information);
}

int ai_speech_event(short communication_type, long subject_unit_index, long cause_unit_index, short hostility,
	short damage_type, short information_type, struct ai_information_data const *information_data)
{
	int inside;
	struct ai_speech *speech = speech_new(SPEECH_EVENT, subject_unit_index, cause_unit_index, &inside);

	if (speech)
	{
		speech->first = communication_type, speech->second = hostility;
		speech->damage_type = damage_type, speech->information_type = information_type;
		speech->informed = information_data != NULL;
		if (information_data)
			speech->information.information_data = *information_data;
	}
	return inside;
}

static boolean object_gone(long object_index)
{
	return object_index != NONE && !object_try_and_get_and_verify_type(object_index, 0xffffffff);
}

static void speech_tell(void *data)
{
	struct ai_speech *speech = data;
	struct ai_information_packet *information = speech->informed ? &speech->information : NULL;

	/* (who spoke, or what the event is about, was deleted at the phase's end: nothing to tell) */
	if (object_gone(speech->unit_index) || (speech->kind == SPEECH_EVENT && object_gone(speech->other_index)))
	{
		gone++;
		return;
	}
	told[speech->kind]++;
	switch (speech->kind)
	{
	case SPEECH_STARTED:
		ai_communication_started(speech->unit_index, speech->first, speech->second, information);
		break;
	case SPEECH_HEARD:
		ai_communication_notify(speech->unit_index, speech->first, speech->second, information);
		break;
	case SPEECH_ENDED:
		ai_communication_finished(speech->unit_index, speech->first, speech->second, speech->reply_to_player,
			speech->other_index, information);
		break;
	case SPEECH_EVENT:
		ai_communication_event(speech->first, speech->unit_index, speech->other_index, speech->second, speech->damage_type,
			speech->information_type, information ? &information->information_data : NULL);
		break;
	}
}

void ai_speech_queue_phase(int begin)
{
	if (begin)
	{
		phase_queue_begin(&speech_queue);
		return;
	}
	telling = 1;
	phase_queue_apply(&speech_queue, speech_tell);
	telling = 0;
}

void ai_speech_queue_line(void)
{
	int kind;

	if (!speech_queue.applied && !left_out)
		return;
	platform_log("tick jobs: speech after the phases: lines begun %lu, heard %lu, ended %lu, events %lu; speaker gone %lu, "
		"left out for want of a place %lu", told[SPEECH_STARTED], told[SPEECH_HEARD], told[SPEECH_ENDED], told[SPEECH_EVENT],
		gone, left_out);
	for (kind = 0; kind < SPEECH_KINDS; kind++)
		told[kind] = 0;
	speech_queue.applied = speech_queue.full = gone = left_out = 0;
}
