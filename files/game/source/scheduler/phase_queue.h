/*
PHASE_QUEUE.H

Halo 360 FPS tick-mt: records the objects phase's jobs queue, applied after the phase in the jobs' order
(phase_queue.c).
*/

#ifndef __PHASE_QUEUE_H
#define __PHASE_QUEUE_H

/* every record starts with this */
struct phase_queue_record
{
	short place;
	short pad;
};

struct phase_queue
{
	long record_size;   /* sizeof the record, which starts with a struct phase_queue_record */
	long per_side;      /* records a side holds; past it phase_queue_add gives NULL (counted in full) */
	void *records;
	struct phase_queue_record **order;
	unsigned short *place_counts;
	long count[HALO_SIDES];
	unsigned long full, applied;
};

/* the game's thread, before the phase's jobs: the queue's memory, the first time */
void phase_queue_begin(struct phase_queue *queue);

/* a job's next record (its place filled in), or NULL outside a job or when its side is full */
void *phase_queue_add(struct phase_queue *queue);

/* the game's thread, after the jobs: every record in the jobs' order, then the queue empty */
void phase_queue_apply(struct phase_queue *queue, void (*apply)(void *record));

#endif
