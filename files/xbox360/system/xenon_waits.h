/*
XENON_WAITS.H

Halo 360 FPS: how a waiting thread waits, and what each wait costs and gets
(2026-12-17). Used by xenon_threads.c.

The two threads of a core take turns issuing instructions. A waiting thread
at low priority ("or 1,1,1") with dispatch blocks ("or 31,31,31") leaves its
core's other thread nearly the whole core; at normal priority it takes up to
half. Today's waits (spin()) drop to low priority for a nap of 1,024 blocks
and come back to normal priority after each to look at their condition and
give a co-thread its turn.

HALO_XENON_WAIT (off unless set):
  spin      (or unset) today's waits: spin(), HALO_XENON_SPIN blocks a nap
  adaptive  the wait stays at low priority and looks at its word between
            naps; normal priority only once there is work. The nap grows
            from one block, doubling while nothing comes, up to the length
            that makes the looks' cost and the pick-up delay equal:
            sqrt(2 x the site's mean idle wait x a look's cost)
  predict   as adaptive, with the site's next arrival predicted from its
            last ones (mean interval and spread): the nap is sized for the
            time left until then, short near it; a miss falls back to
            adaptive. The prediction's error is logged per site.
HALO_XENON_WAIT_LOOK_PS: a look's cost to the core's other thread, in picoseconds (the default is the measured value).
HALO_XENON_WAIT_STATS=1: a line per wait site every 10 s (waits, pick-up
  delay median / 95th / 99th, looks, waited time, prediction error).
A site is a thread and a kind of wait: "t3 cache copy, condition".
*/
#ifndef XENON_WAITS_H
#define XENON_WAITS_H

#include <stdint.h>

/* The threads there can be at once, the game's own first one with them (xenon_threads.c). In a campaign level twelve stay:
the game's, the drawing layer's host, the loader, the map copier, the keyboard's, the mixer, the scheduler's five loops, the
level's next part. Beside them: the drawing on a thread of its own (HALO_XENON_SPLIT_DRAW), the HUD's pictures decoded, and
the short ones the game makes: the check of the saves, the writers of the player's profile and of the gametypes, an address
looked up, a map's sum for another console. 19 in all, and one to spare. (12 until 2026-12-21: from the level part's thread
on, halo_dd29, a campaign level had no place left for the profile's writer.)
A lock keeps its owner's number in five bits (xenon_threads.c, MUTEX_OWNER): 30 at most */
#define LOGICAL_THREADS 20

enum xenon_wait_kind
{
	XW_CONDITION,   /* pthread_cond_wait / timedwait: pick-up from the signal */
	XW_MUTEX,       /* pthread_mutex_lock: pick-up from the unlock */
	XW_SLEEP,       /* nanosleep, clock_nanosleep: lateness past the time asked */
	XW_JOIN,        /* pthread_join, pthread_once */
	XW_IDLE_WORK,   /* T1's host between frames: pick-up from the batch's hand-over */
	XW_BATCH_BACK,  /* the game's thread waiting for T1's batch: pick-up from its end */
	XW_SCHED,       /* the frame scheduler's loops with nothing to take (job_sched.c): pick-up from the push */
	XW_KINDS
};

enum { XENON_WAIT_SPIN, XENON_WAIT_ADAPTIVE, XENON_WAIT_PREDICT };
/* (as it is played: every wait but the scheduler's is spin()'s, and nothing is counted) */
#define xenon_wait_mode XENON_WAIT_SPIN
#define xenon_wait_stats 0
#define xenon_wait_posted(word) ((void)0)

/* The low-priority wait (adaptive and predict): returns once *word is not `seen` (1), the time base reaches
`deadline` (0 for none; returns 0), or never. Gives co-threads of this hardware thread their turns when their
own words change, does the hardware thread's idle work (T1) and wait hook (thread 0) as spin() does, and leaves
at normal priority. */
int xenon_wait_word(enum xenon_wait_kind kind, const volatile uint32_t *word, uint32_t seen, uint64_t deadline);

/* what a signal, an unlock or a hand-over posts: the time, for the waiter's pick-up delay (stats only) */
uint64_t xenon_wait_posted_at(const volatile void *word);

/* one wait of today's kind (spin), for the stats: when it began and ended, when its work was posted (0 not
known), how many naps */
void xenon_wait_note(enum xenon_wait_kind kind, uint64_t began, uint64_t ended, uint64_t posted, uint32_t looks);
/* a pick-up alone (the work was taken by a thread that did not wait for it, or the wait is elsewhere) */
void xenon_wait_note_pickup(enum xenon_wait_kind kind, uint64_t posted, uint64_t taken);

#endif
