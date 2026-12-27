/*
DRAW_BLOCKS.C

Halo 360 FPS draw-blocks (2026-12-18): draw_blocks.h. The setting, the frame's graph opened and closed around the
frame, and the counts. Each block's own code is in its owner's file (draw_blocks_culling.c, the particles'
draw_mt_particle_chunks.c).
*/
#include <stdio.h>
#include <stdlib.h>
#include <time.h>

void platform_log(char const *format, ...);

#include "draw_blocks.h"
#include "draw_parts.h"
#include "draw_mt_particle_chunks.h"
#include "scheduler/job_sched.h"
#include "camera_early.h"

void particles_update_finish(void);     /* source/effects/particles.c */
void particles_effects_make(void);
void tick_draw_blocks_phase(int begin);   /* tick_jobs.c */

/* draw_mt_particle_chunks.c */
int draw_mt_chunks_start(void);
void draw_mt_chunks_start_particles(void);

static struct
{
	int read;
	unsigned bits;
	int drawing;
	unsigned long line_at;
	double tick_end_us;
	/* this frame's first start of each kind (us, 32 bits: a 4-byte compare-and-swap on the console; 0 none yet) */
	unsigned int first_us[DRAW_BLOCKS_KINDS];
	/* since the last line: frames with a start, the sum of (start - tick's end), blocks by the game's thread / loops */
	unsigned long frames[DRAW_BLOCKS_KINDS], by_caller[DRAW_BLOCKS_KINDS], by_loops[DRAW_BLOCKS_KINDS];
	double after_sum[DRAW_BLOCKS_KINDS];
} db;

static const char *const kind_names[DRAW_BLOCKS_KINDS] = { "culling", "particles", "camera early", "culling early" };

void draw_blocks_tick_end(void)
{
	if (db.bits)
		db.tick_end_us = job_sched_now_us();
}

void draw_blocks_block_began(int kind)
{
	unsigned int now = (unsigned int)(unsigned long long)job_sched_now_us() | 1u, none = 0;
	int slot = job_sched_current_slot();

	if (kind < 0 || kind >= DRAW_BLOCKS_KINDS)
		return;
	/* (the first block of the kind this frame keeps its time: a compare-and-swap from 0) */
	__atomic_compare_exchange(&db.first_us[kind], &none, &now, 0, __ATOMIC_RELAXED, __ATOMIC_RELAXED);
	__atomic_add_fetch(slot > 0 ? &db.by_loops[kind] : &db.by_caller[kind], 1, __ATOMIC_RELAXED);
}

/* (the frame's end, every block done) */
static void starts_note(void)
{
	int kind;

	for (kind = 0; kind < DRAW_BLOCKS_KINDS; kind++)
	{
		double after = (double)(int)(db.first_us[kind] - (unsigned int)(unsigned long long)db.tick_end_us);

		/* (the console's clock is the time base's lower 32 bits, 86 s round: a difference across its wrap is left out) */
		if (db.first_us[kind] && db.tick_end_us != 0.0 && after > -1e5 && after < 1e5)
		{
			db.frames[kind]++;
			db.after_sum[kind] += after;
		}
		db.first_us[kind] = 0;
	}
}

int draw_blocks_on(unsigned bit)
{
	if (!db.read)
	{
		const char *text = getenv("HALO_XENON_DRAW_BLOCKS");

		db.read = 1;
		db.bits = text ? (unsigned)strtoul(text, NULL, 0) : 0;
		if (db.bits & DRAW_BLOCKS_PLANT_GEOMETRY)
			db.bits |= DRAW_BLOCKS_GEOMETRY | DRAW_BLOCKS_CHECK;
		if (db.bits & DRAW_BLOCKS_GEOMETRY)
			db.bits |= DRAW_BLOCKS_PARTICLES;
		if (db.bits & DRAW_BLOCKS_PLANT_CAMERA)
			db.bits |= DRAW_BLOCKS_CAMERA | DRAW_BLOCKS_CHECK;
		if (db.bits & (DRAW_BLOCKS_CULLING | DRAW_BLOCKS_PARTICLES | DRAW_BLOCKS_CAMERA))
			db.bits |= DRAW_BLOCKS_FRAME;
		if (db.bits & DRAW_BLOCKS_PLANT_CULLING)
			db.bits |= DRAW_BLOCKS_CULLING | DRAW_BLOCKS_CHECK | DRAW_BLOCKS_FRAME;
		if (db.bits & DRAW_BLOCKS_PLANT_PARTICLES)
			db.bits |= DRAW_BLOCKS_PARTICLES | DRAW_BLOCKS_FRAME;
		if (db.bits)
		{
			/* (the tick's own start of the loops, if it has one, made them already: the same loops) */
			if (job_sched_start(SCHED_SLOTS) < 2)
			{
				platform_log("draw blocks: HALO_XENON_DRAW_BLOCKS=0x%x: no scheduler loops: off", db.bits);
				db.bits = 0;
			}
			else
				platform_log("draw blocks: HALO_XENON_DRAW_BLOCKS=0x%x: the frame's graph%s%s%s%s%s%s (%d loops)", db.bits,
					db.bits & DRAW_BLOCKS_CULLING ? ", culling" : "", db.bits & DRAW_BLOCKS_PARTICLES ? ", particles" : "",
					db.bits & DRAW_BLOCKS_CAMERA ? ", camera early" : "",
					db.bits & DRAW_BLOCKS_GEOMETRY ? ", no lock on their path" : "",
					db.bits & DRAW_BLOCKS_CHECK ? ", checked" : "",
					db.bits & (DRAW_BLOCKS_PLANT_CULLING | DRAW_BLOCKS_PLANT_PARTICLES | DRAW_BLOCKS_PLANT_GEOMETRY |
						DRAW_BLOCKS_PLANT_CAMERA) ? ", PLANTED MISS" : "",
					job_sched_made());
		}
	}
	return (db.bits & bit) != 0;
}

void draw_blocks_frame_begin(void)
{
	if (draw_blocks_on(DRAW_BLOCKS_FRAME) && !job_sched_frame_is_open())
		job_sched_frame_open();
}

void draw_blocks_drawing_begin(void)
{
	if (!job_sched_frame_is_open())
		return;
	/* (from here drawing blocks may run on the loops: their per-side state is their slot's, halo_side_rule.h) */
	tick_draw_blocks_phase(1);
	db.drawing = 1;
}

void draw_blocks_frame_end(void)
{
	if (!job_sched_frame_is_open())
		return;
	/* (a frame that drew no window: the particles moved beside it, done before the graph closes) */
	particles_update_finish();
	job_sched_frame_close();
	draw_mt_chunks_frame_end();
	particles_effects_make();
	camera_early_frame_end();
	starts_note();
	if (db.drawing)
		tick_draw_blocks_phase(0), db.drawing = 0;
	draw_blocks_lines();
}

void draw_blocks_window_begin(void)
{
	if (!db.bits)
		return;
	if (db.bits & DRAW_BLOCKS_PLANT_CULLING)
		draw_blocks_culling_plant();
	if (db.bits & DRAW_BLOCKS_PLANT_PARTICLES)
	{
		draw_mt_chunks_start();
		draw_mt_chunks_start_particles();
	}
}

void draw_blocks_lines(void)
{
	unsigned long now = (unsigned long)time(NULL);

	draw_parts_line();
	if (!db.line_at)
		db.line_at = now;
	if (now - db.line_at < 10)
		return;
	db.line_at = now;
	job_sched_frame_line();
	{
		char text[480];
		int kind, at = 0;

		for (kind = 0; kind < DRAW_BLOCKS_KINDS; kind++)
		{
			at += snprintf(text + at, sizeof(text) - (size_t)at, " %s: first began %.0f us after the tick's end (%lu frames), "
				"blocks by the game's thread %lu, by the loops %lu;", kind_names[kind],
				db.frames[kind] ? db.after_sum[kind] / db.frames[kind] : 0.0, db.frames[kind], db.by_caller[kind],
				db.by_loops[kind]);
			db.frames[kind] = db.by_caller[kind] = db.by_loops[kind] = 0;
			db.after_sum[kind] = 0.0;
			if (at >= (int)sizeof(text))
				break;
		}
		platform_log("draw blocks:%s", text);
	}
	camera_early_line();
}
