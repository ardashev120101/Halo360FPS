/*
XENON_LIST_GATE.H

Halo 360 FPS (2026-12-21): a picture's list of finished drawing, filled by one thread
while another already does its front. xenon_d3d_direct.inl uses it.

  the recorder   (the game's thread) writes the picture's entries into the list, in the picture's order. An entry can be a
                 part: its commands are recorded by another thread beside, and are there once the part is `done`
  the hand-off   (a thread that nearly always waits) does the entries in order: commands to the GPU, the present last

Until 2026-12-21 the hand-off got a list when the picture was recorded to its end, and the GPU, whose work on a heavy
picture takes about as long as the recording, stood still until then: both together took more than the two refreshes a
picture has. Now the hand-off may do the front of a list that is still being filled, up to the first thing that is not
finished, and the GPU draws the beginning of a picture while its end is recorded.

There are two lists, used in turn. A list is
  CLOSED   the recorder's alone: empty, or everything of it is done
  OPEN     the recorder's to fill, the hand-off's to do as far as it is finished
  TAKEN    some thread is doing entries of it (the recorder goes on filling it meanwhile)
and whole once the recorder has handed it over: every entry is there and every part done.

What holds, whatever the order of events:
  1 every entry is done once, in the list's order, by one thread at a time
  2 no entry is done before the recorder has written it out (`filled`), no part before it is recorded (its `done`)
  3 nothing of a list is done before all of the list before it is (a picture's present comes before the next one's front)
  4 the recorder writes a list from its beginning only when it is CLOSED
Nobody waits here: a list that cannot be taken is looked at again on the hand-off's next turn. The only waits are the
recorder's, for a whole list to be done (xenon_list_wait, 10 s at most), and for a front to end before it does a list itself
or drops it (list_close: a front is some tens of microseconds; it waits for the GPU only when that one's ring is full).

Memory: what the recorder writes before `filled`, and a part's thread before the part's `done`, is seen by whoever reads
that value; a list that is CLOSED again hands back what was written while it was TAKEN. (On this processor a store release
is a lwsync, a compare-and-swap here a full sync on both sides.)
*/
#ifndef XENON_LIST_GATE_H
#define XENON_LIST_GATE_H

enum { LIST_CLOSED, LIST_OPEN, LIST_TAKEN };
#define LIST_WHOLE 1u

struct list_gate
{
	unsigned int state;
	unsigned int filled;           /* the recorder's: bytes of entries written out, which do not change any more; with
	                                  LIST_WHOLE (entries are multiples of 16 bytes) that is all of it, and it is finished */
	/* whoever has taken the list; else only read */
	unsigned int done;             /* bytes of entries done */
	const unsigned int *waits_for; /* the front ended at a part that was not recorded yet: its word that says so. NULL: it
	                                  ended where the recorder was */
};

/* ---------- an entry: what it is, and how far the next one is */

struct list_entry
{
	unsigned int bytes;            /* this entry and what follows it, to the next */
	int kind;
	unsigned int room[2];
};

/* ---------- the recorder */

/* a CLOSED list, to be filled anew; open: the hand-off may do its front from here on */
static inline void list_begin(struct list_gate *gate, int open)
{
	/* (atomic, relaxed: a look of the hand-off's may be reading them this moment) */
	__atomic_store_n(&gate->filled, 0u, __ATOMIC_RELAXED);
	__atomic_store_n(&gate->done, 0u, __ATOMIC_RELAXED);
	__atomic_store_n(&gate->waits_for, (const unsigned int *)0, __ATOMIC_RELAXED);
	if (open)
		__atomic_store_n(&gate->state, LIST_OPEN, __ATOMIC_RELEASE);
}

/* the entries in the first `used` bytes are written out */
static inline void list_show(struct list_gate *gate, unsigned int used)
{
	if (gate->filled != used)
		__atomic_store_n(&gate->filled, used, __ATOMIC_RELEASE);
}

/* all of it is there, and every part in it is done: the hand-off may do it to its end. (Whether it was opened before is asked
first: the moment it is whole somebody can do it to its end and close it, and opened then it would be done twice. Found by
the test: once in some 15,000 pictures.) One that was opened can be TAKEN now: whoever has it gives it back, and the next look
finds it whole */
static inline void list_hand_over(struct list_gate *gate, unsigned int used)
{
	const int closed = __atomic_load_n(&gate->state, __ATOMIC_RELAXED) == LIST_CLOSED;

	__atomic_store_n(&gate->filled, used | LIST_WHOLE, __ATOMIC_RELEASE);
	if (closed)
		__atomic_store_n(&gate->state, LIST_OPEN, __ATOMIC_RELEASE);
}

/* the list is the recorder's alone again, as far as it is done. 0: somebody is at it, ask again */
static inline int list_close(struct list_gate *gate)
{
	unsigned int open = LIST_OPEN;

	if (__atomic_load_n(&gate->state, __ATOMIC_ACQUIRE) == LIST_CLOSED)
		return 1;
	return __atomic_compare_exchange_n(&gate->state, &open, LIST_CLOSED, 0, __ATOMIC_SEQ_CST, __ATOMIC_RELAXED);
}

/* closed just now, and open again as it was */
static inline void list_open_again(struct list_gate *gate)
{
	__atomic_store_n(&gate->state, LIST_OPEN, __ATOMIC_RELEASE);
}

/* ---------- whoever does entries */

/* how far the entries from `from` to `to` can be done: to the first part that is still being recorded. unfinished: the word
of an entry that is one, which will not be 0 any more once it is recorded; NULL for every other entry (it reads that word
with acquire). *waits_for: that word, NULL when nothing stands in the way */
static inline unsigned int list_finished_to(const unsigned char *entries, unsigned int from, unsigned int to,
	const unsigned int *(*unfinished)(const struct list_entry *entry), const unsigned int **waits_for)
{
	*waits_for = 0;
	while (from < to && !(*waits_for = unfinished((const struct list_entry *)(entries + from))))
		from += ((const struct list_entry *)(entries + from))->bytes;
	return from;
}

/* whether the front of a list that is still being filled has something to do. before: the other list, which must be done
first. Only a look, which costs a few reads: list_take says for certain. (No entry is read here: the recorder may have
closed the list and begun it anew since the first read, and what an old place holds then is anything) */
static inline int list_front_ready(const struct list_gate *gate, const struct list_gate *before)
{
	const unsigned int *waits_for;
	unsigned int filled;

	if (__atomic_load_n(&gate->state, __ATOMIC_ACQUIRE) != LIST_OPEN || __atomic_load_n(&before->state, __ATOMIC_ACQUIRE) != LIST_CLOSED)
		return 0;
	filled = __atomic_load_n(&gate->filled, __ATOMIC_RELAXED);
	if (filled & LIST_WHOLE)
		return 0;
	waits_for = __atomic_load_n(&gate->waits_for, __ATOMIC_RELAXED);
	if (waits_for)
		return __atomic_load_n(waits_for, __ATOMIC_RELAXED) != 0;
	return __atomic_load_n(&gate->done, __ATOMIC_RELAXED) < filled;
}

/* whether a list has been handed over and nobody has begun on what is left of it */
static inline int list_whole_ready(const struct list_gate *gate)
{
	return __atomic_load_n(&gate->state, __ATOMIC_ACQUIRE) == LIST_OPEN &&
		__atomic_load_n(&gate->filled, __ATOMIC_RELAXED) & LIST_WHOLE;
}

/* the list, for the caller to do: LIST_NONE it did not get it; LIST_ALL it is whole, to be done to *to, then
list_finished; LIST_FRONT its entries to *to are written out, done as far as they are finished (list_finished_to), then
list_give_back. A front only when the list before is CLOSED */
enum { LIST_NONE, LIST_FRONT, LIST_ALL };
static inline int list_take(struct list_gate *gate, const struct list_gate *before, unsigned int *to)
{
	unsigned int open = LIST_OPEN, filled;

	if (!__atomic_compare_exchange_n(&gate->state, &open, LIST_TAKEN, 0, __ATOMIC_SEQ_CST, __ATOMIC_RELAXED))
		return LIST_NONE;
	filled = __atomic_load_n(&gate->filled, __ATOMIC_ACQUIRE);
	*to = filled & ~LIST_WHOLE;
	if (filled & LIST_WHOLE)
		return LIST_ALL;
	if (__atomic_load_n(&before->state, __ATOMIC_ACQUIRE) == LIST_CLOSED)
		return LIST_FRONT;
	__atomic_store_n(&gate->state, LIST_OPEN, __ATOMIC_RELEASE);
	return LIST_NONE;
}

/* a front is done to `done`, where it ended because of `waits_for` (list_finished_to): the list is to be had again */
static inline void list_give_back(struct list_gate *gate, unsigned int done, const unsigned int *waits_for)
{
	__atomic_store_n(&gate->done, done, __ATOMIC_RELAXED);
	__atomic_store_n(&gate->waits_for, waits_for, __ATOMIC_RELAXED);
	__atomic_store_n(&gate->state, LIST_OPEN, __ATOMIC_RELEASE);
}

/* all of it is done: the recorder's */
static inline void list_finished(struct list_gate *gate)
{
	__atomic_thread_fence(__ATOMIC_SEQ_CST);
	__atomic_store_n(&gate->state, LIST_CLOSED, __ATOMIC_RELEASE);
}

#endif
