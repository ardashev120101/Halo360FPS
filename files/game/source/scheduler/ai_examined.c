/*
AI_EXAMINED.C: see ai_examined.h.
*/

#include "cseries.h"
#include "phase_queue.h"
#include "ai_examined.h"

void platform_log(char const *format, ...);
int tick_job_semantics(void);
int tick_job_place(void);
int halo_side(void);

struct examined
{
	struct phase_queue_record header;   /* (its spare half: the place) */
	long encounter_index;
	long actor_index;                   /* NONE: a mark made void */
	long since;
};

/* (whoever looks for a place marks every one he sees within six units: thirty at once in a large room) */
static struct phase_queue examined_queue = { sizeof(struct examined), 512 };
static unsigned long marks, voids, left_out, left_out_told;

static int noted(long encounter_index, long actor_index, short position, long since)
{
	const unsigned long full = __atomic_load_n(&examined_queue.full, __ATOMIC_RELAXED);
	struct examined *note;

	if (!tick_job_semantics())
		return 0;
	note = phase_queue_add(&examined_queue);
	if (!note)
	{
		/* (no place in the phase, or no memory for the queue: not a job after all) */
		if (__atomic_load_n(&examined_queue.full, __ATOMIC_RELAXED) == full)
			return 0;
		__sync_fetch_and_add(&left_out, 1);
		return 1;
	}
	note->header.pad = position;
	note->encounter_index = encounter_index;
	note->actor_index = actor_index;
	note->since = since;
	return 1;
}

int ai_examined_mark(long encounter_index, long actor_index, short position, long since)
{
	return noted(encounter_index, actor_index, position, since);
}

int ai_examined_void(long encounter_index, short position, long since)
{
	return noted(encounter_index, NONE, position, since);
}

int ai_examined_at_rest(void)
{
	return tick_job_semantics() && examined_queue.records && tick_job_place() >= 0;
}

int ai_examined_by_me(long encounter_index, short position)
{
	const int side = halo_side(), place = tick_job_place();
	long index;

	if (!examined_queue.records || side < 0 || side >= HALO_SIDES || place < 0)
		return 0;
	/* (one's own are the last in this thread's part of the queue) */
	for (index = examined_queue.count[side] - 1; index >= 0; index--)
	{
		struct examined const *note = (struct examined const *)examined_queue.records + (size_t)side * examined_queue.per_side + index;

		if (note->header.place != place)
			break;
		if (note->header.pad == position && note->encounter_index == encounter_index && note->actor_index != NONE)
			return 1;
	}
	return 0;
}

static void examined_do(void *record)
{
	struct examined const *note = record;

	if (note->actor_index == NONE)
	{
		voids++;
		encounter_examined_void_noted(note->encounter_index, note->header.pad, note->since);
	}
	else
	{
		marks++;
		encounter_mark_examined_noted(note->encounter_index, note->actor_index, note->header.pad, note->since);
	}
}

void ai_examined_phase(int begins)
{
	if (begins)
		phase_queue_begin(&examined_queue);
	else
		phase_queue_apply(&examined_queue, examined_do);
}

void ai_examined_line(void)
{
	if (left_out != left_out_told)
	{
		left_out_told = left_out;
		platform_log("tick jobs: FAULT: %lu marks of places looked at were left out for want of room in their queue", left_out);
	}
	if (marks || voids)
		platform_log("tick jobs: places looked at for somebody, marked once all had thought: %lu, made void %lu", marks, voids);
	marks = voids = examined_queue.applied = 0;
}
