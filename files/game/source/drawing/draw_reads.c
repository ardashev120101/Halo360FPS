/*
DRAW_READS.C: see draw_reads.h.
*/

#include <stdlib.h>
#include "draw_reads.h"
#include "draw_mt_particles.h"
extern int xenon_split_draw_call_game(void (*call)(void *), void *argument); /* xbox360/graphics/xenon_split_draw.c */

int draw_reads_on(unsigned bit)
{
	static int read;
	static unsigned long bits;

	if (!read)
	{
		const char *text = getenv("HALO_XENON_DRAW_READS");

		bits = text ? strtoul(text, NULL, 0) : 0;
		read = 1;
	}
	return (bits & bit) != 0;
}

/* (see draw_reads.h) a count of the drawing jobs each thread is inside */
static __thread int draw_reads_drawing_depth;

void draw_reads_drawing(int begin)
{
	draw_reads_drawing_depth += begin ? 1 : -1;
}

int draw_reads_in_drawing(void)
{
	return draw_reads_drawing_depth > 0;
}

/* (see draw_reads.h) */
static inline unsigned int draw_reads_hardware_thread(void)
{
	unsigned int id;

	__asm__ volatile("mfspr %0, 1023" : "=r"(id));
	return id < 6 ? id : 0;
}

void draw_reads_game_thread_job(int begin)
{
	(void)begin;
}

int draw_reads_call_on_game_thread(void (*call)(void *), void *argument)
{
	int depth;

	if (draw_mt_particles_on_helper())
		return 0;
	if (draw_reads_hardware_thread() != 0)
		return xenon_split_draw_call_game(call, argument);
	depth = draw_reads_drawing_depth;
	draw_reads_drawing_depth = 0;
	call(argument);
	draw_reads_drawing_depth = depth;
	return 1;
}
