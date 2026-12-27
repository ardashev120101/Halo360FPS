/*
PHASE_QUEUE.C

Halo 360 FPS tick-mt (2026-12-17): a queue of fixed-size records
that the objects phase's jobs fill, one part per side (thread), applied after the phase on the game's thread in the
jobs' order: the root's place in the phase's list, then the record's count in its job. A root's records are all on
the side that ran its job, in its order, so a counting sort by place gives that order at any thread count.

A queue is a static struct phase_queue with its record size and records a side set; its memory is made at the first
phase_queue_begin (the game's thread, before the jobs).
*/

#include <stdlib.h>
#include <string.h>

#include "cseries.h"
#include "phase_queue.h"

int tick_job_place(void);
int halo_side(void);

#define PHASE_QUEUE_PLACES 4096

void phase_queue_begin(struct phase_queue *queue)
{
	int side;

	if (queue->records)
		return;
	queue->records = calloc((size_t)HALO_SIDES * queue->per_side, queue->record_size);
	queue->order = calloc((size_t)HALO_SIDES * queue->per_side, sizeof(*queue->order));
	queue->place_counts = calloc(PHASE_QUEUE_PLACES + 1, sizeof(*queue->place_counts));
	if (!queue->records || !queue->order || !queue->place_counts)
	{
		/* (calloc's memory: the brackets keep out the game's own free, which takes only its own malloc's) */
		(free)(queue->records);
		(free)(queue->order);
		(free)(queue->place_counts);
		queue->records = NULL;
		return;
	}
	for (side = 0; side < HALO_SIDES; side++)
		queue->count[side] = 0;
}

void *phase_queue_add(struct phase_queue *queue)
{
	int side = halo_side(), place = tick_job_place();
	struct phase_queue_record *record;

	if (!queue->records || side < 0 || side >= HALO_SIDES || side == 1 || place < 0 || place >= PHASE_QUEUE_PLACES)
		return NULL;
	if (queue->count[side] >= queue->per_side)
	{
		__sync_fetch_and_add(&queue->full, 1);
		return NULL;
	}
	record = (struct phase_queue_record *)((char *)queue->records +
		((size_t)side * queue->per_side + queue->count[side]++) * queue->record_size);
	record->place = (short)place;
	return record;
}

void phase_queue_apply(struct phase_queue *queue, void (*apply)(void *record))
{
	long side, index, total = 0;
	int place;

	if (!queue->records)
		return;
	/* (the counting sort over the places in use only: the counts are all 0 between phases, the places' range is found
	in the first pass and only that part is summed and cleared again. Sorting all 4,096 places took 60 to 250 us a
	queue a phase on the console with nothing or little queued) */
	{
		int low = PHASE_QUEUE_PLACES, high = -1;

		for (side = 0; side < HALO_SIDES; side++)
			for (index = 0; index < queue->count[side]; index++)
			{
				struct phase_queue_record *record = (struct phase_queue_record *)((char *)queue->records +
					((size_t)side * queue->per_side + index) * queue->record_size);

				queue->place_counts[record->place + 1]++;
				if (record->place < low)
					low = record->place;
				if (record->place > high)
					high = record->place;
			}
		if (high < 0)
			return;
		/* (place_counts[p]: where place p's records begin; places below `low` have none) */
		for (place = low; place <= high; place++)
			queue->place_counts[place + 1] += queue->place_counts[place];
		for (side = 0; side < HALO_SIDES; side++)
		{
			for (index = 0; index < queue->count[side]; index++)
			{
				struct phase_queue_record *record = (struct phase_queue_record *)((char *)queue->records +
					((size_t)side * queue->per_side + index) * queue->record_size);

				queue->order[queue->place_counts[record->place]++] = record;
			}
			total += queue->count[side];
			queue->count[side] = 0;
		}
		memset(&queue->place_counts[low], 0, (size_t)(high - low + 2) * sizeof(*queue->place_counts));
	}
	queue->applied += total;
	for (index = 0; index < total; index++)
		apply(queue->order[index]);
}
