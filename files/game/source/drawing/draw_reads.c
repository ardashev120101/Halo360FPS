/*
DRAW_READS.C: see draw_reads.h.
*/

#include <stdlib.h>
#include "draw_reads.h"
#include "draw_mt_particles.h"
#ifdef HALO_XENON
extern int xenon_split_draw_call_game(void (*call)(void *), void *argument); /* xbox360/graphics/xenon_split_draw.c */
#endif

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
#ifdef HALO_XENON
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
#else
extern int halo_draw_job_depth;                 /* render_interpolation.c */
extern void halo_draw_side_job(int begin);
static __thread int draw_reads_game_thread_jobs;

void draw_reads_game_thread_job(int begin)
{
	draw_reads_game_thread_jobs += begin ? 1 : -1;
}

int draw_reads_call_on_game_thread(void (*call)(void *), void *argument)
{
	int depth = draw_reads_drawing_depth;
	int jobs = 0;

	if (draw_mt_particles_on_helper() || draw_reads_game_thread_jobs <= 0)
		return 0;
	/* (a drawing job the game's own thread runs, main.c's main_draw_job: its marks lifted for the call) */
	draw_reads_drawing_depth = 0;
	while (halo_draw_job_depth > 0)
	{
		halo_draw_side_job(0);
		jobs++;
	}
	call(argument);
	while (jobs-- > 0)
		halo_draw_side_job(1);
	draw_reads_drawing_depth = depth;
	return 1;
}
#endif
