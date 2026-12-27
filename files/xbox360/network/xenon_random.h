/* XENON_RANDOM.H: numbers that nobody can guess, for the keys of internet play (xenon_random.c). Halo 360 FPS */
#ifndef __XENON_RANDOM_H
#define __XENON_RANDOM_H

/* something from outside has just happened, a packet, a press, a drive's answer: when, to the 20 nanoseconds of the processor's clock, goes into the
pool. From any thread; a few instructions */
void xenon_random_stir(void);

/* size bytes; from any thread */
void posix_random_bytes(void *buffer, unsigned int size);

#endif
