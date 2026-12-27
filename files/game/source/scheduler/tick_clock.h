/*
TICK_CLOCK.H

Halo 360 FPS: the clock by which the step's work is timed, for the log's lines and for how large its blocks are cut (tick_jobs.c).

On the console it is the low half of the processor's time base (49.875 ticks a microsecond), which starts anew every 86 seconds. So the time
between two looks at it is asked for here and never worked out by subtracting them in 64 bits: until 2026-12-23 a job that ran over that moment
counted as 3.7e14 ms (at least 20 recorded runs show it in the log), and an enemy's think as 65 ms when the next step's blocks were cut.
*/
#ifndef TICK_CLOCK_H
#define TICK_CLOCK_H

unsigned long long tick_clock(void);   /* (tick_jobs.c) */

static inline unsigned long long tick_clock_between(unsigned long long from, unsigned long long to)
{
#ifdef HALO_XENON
	return (unsigned int)((unsigned int)to - (unsigned int)from);
#else
	return to - from;
#endif
}

static inline unsigned long long tick_clock_since(unsigned long long from)
{
	return tick_clock_between(from, tick_clock());
}

#endif
