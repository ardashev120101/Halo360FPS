/*
WAIT_NEAR.H

Halo 360 FPS (2026-12-21): a wait, inside a block of work (job_sched.h), for something another hardware thread is about to be
done with: a lock held for a moment, an object's pose being blended.

sched_yield gives this hardware thread's turn to the thread that shares it: the loader, the mixer, the drawing layer's, the
one that prepares a level's part. That one keeps it until its own next wait, up to 47 ms when it is the loader with a queue of
reads ("turns given away inside blocks", xenon_threads.c), for something that takes microseconds, and whoever waits for the
block waits with it. So it is waited for in place. After 20 ms a turn is given all the same, each time: what is waited for
may itself be waiting for that other thread (a read that only the loader makes). The shared lock of the step is held for 3 to
10 ms at times (halo_dd32), so the limit is above that.
*/
#ifndef __WAIT_NEAR_H
#define __WAIT_NEAR_H

#include <sched.h>

/* once round the wait's loop; `since`: the wait's own, 0 before the first */
static __inline__ void wait_near(unsigned long *since)
{
#ifdef HALO_XENON
	extern void xenon_thread_nap(void);
	unsigned int now;

	__asm__ volatile("mftbl %0" : "=r"(now));
	/* (never 0, and never later than now: until halo_dd42 it was now | 1, one tick ahead of an even clock, so every other
	wait read as 86 seconds long at its first round and gave its turn away at once: 53.9 ms in c40's fight)
	*/
	if (!*since)
		*since = now ? now : ~0u;
	if (now - (unsigned int)*since < 20 * 49875u)
	{
		xenon_thread_nap();
		return;
	}
#else
	(void)since;
#endif
	sched_yield();
}

#endif
