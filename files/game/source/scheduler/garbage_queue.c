/*
GARBAGE_QUEUE.C

Halo 360 FPS tick-mt (2026-12-17): an object marked garbage, or no longer
garbage, inside the objects phase's jobs is put on or taken off the garbage list after the phase, in the jobs' order.

object_set_garbage links the object into one list for the whole game (object_globals' first garbage object) with no
lock: two jobs doing it at once can break the list (a lost object, or a loop that the next walk of the list, on the
game's thread, never leaves; halo_tickmt3's console froze in a threaded a30 run with the network unanswered, which is
what a game's thread looping without a wait looks like). With job semantics the call goes to a queue (phase_queue.c)
and is made on the game's thread after the phase; the list's order is then the same at any thread count.
*/

#include "cseries.h"
#include "phase_queue.h"

int tick_job_semantics(void);
void object_set_garbage(long object_index, boolean garbage);
void *object_try_and_get_and_verify_type(long object_index, unsigned long valid_type_flags);

struct garbage_record
{
	struct phase_queue_record header;
	long object_index;
	boolean garbage;
};

static struct phase_queue garbage_queue = { sizeof(struct garbage_record), 512 };
static int garbage_applying;

/* object_set_garbage inside a job: 1 when queued */
int garbage_queue_set(long object_index, boolean garbage)
{
	struct garbage_record *record;

	if (garbage_applying || !tick_job_semantics() || !(record = phase_queue_add(&garbage_queue)))
		return 0;
	record->object_index = object_index;
	record->garbage = garbage;
	return 1;
}

static void garbage_apply(void *data)
{
	struct garbage_record *record = data;

	if (object_try_and_get_and_verify_type(record->object_index, 0xffffffff))
		object_set_garbage(record->object_index, record->garbage);
}

/* for the "tick jobs" lines: done after the phase, and at once with no lock, as the queue was full (two jobs doing that together can break
the list) */
void garbage_queue_counts(unsigned long *applied, unsigned long *full)
{
	*applied = garbage_queue.applied;
	*full = garbage_queue.full;
	garbage_queue.applied = garbage_queue.full = 0;
}

/* the phase begins (1) or ends (0: the list changed); the game's thread */
void garbage_queue_phase(int begin)
{
	if (begin)
		phase_queue_begin(&garbage_queue);
	else
	{
		garbage_applying = 1;
		phase_queue_apply(&garbage_queue, garbage_apply);
		garbage_applying = 0;
	}
}
