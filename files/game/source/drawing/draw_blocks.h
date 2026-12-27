/*
DRAW_BLOCKS.H

Halo 360 FPS draw-blocks (2026-12-18): the
drawing's compute parts as blocks of the frame's one graph (job_sched.h's job_sched_frame_*), stage 1: no draw call
is made off the game's thread. One setting, HALO_XENON_DRAW_BLOCKS, a bit per item, off by default:

  0x1    the frame's graph: open from the frame's start (before the tick) to the end of its drawing, so the tick's
         graphs (HALO_XENON_TICK_SCHED, HALO_XENON_TICK_AI=3) and the drawing's blocks are one graph; alone it moves no
         work (its own cost)
  0x2    the structure's surface culling as a block (draw_blocks_culling.c), handed out after the portal walk and
         taken where draw-mt's job was joined; in place of HALO_XENON_DRAW_MT's helper thread
  0x4    the particles pass (weather, particle groups, systems, contrails) as blocks
         (draw_mt_particle_chunks.c's chunks on the frame's graph), in place of the old job system (HALO_XENON_JOBS)
  0x8    no lock on the particles' path (draw_geometry_slots.c): each thread's own ranges of the dynamic vertices and
         triangles while the blocks are out, and the texture lookups (read-only with HALO_XENON_DRAW_READS 0x1000)
         without the old jobs' lock; every particle block marked as drawing (its lookups go to its slot's lists)
  0x10   the camera early (camera_early.c): at the end of the frame's last tick, its shake known, a block makes a
         second copy of the drawn camera (the director and observer run on copies; the tick and the sound keep reading
         theirs) and does the portal walk and the surface culling from it into copies; the drawing takes them where
         its own walk stood only if its camera, frustum and leaf are the same bytes, else it walks as before
  0x100  checks: the culling's join does the walk again on the game's thread and compares; a difference is a FAULT
  0x200  planted miss (Mac tests): the culling block handed out at the window's start, before the portal walk wrote
         the clusters it reads (needs 0x100 to be seen)
  0x400  planted miss (Mac tests): the particles' blocks handed out at the window's start, before the window's camera is
         set: the cameras they copied differ where the pass stands (a FAULT line)
  0x800  planted miss (Mac tests): each geometry range handed out is the one before it (the counters move as
         usual), so two ranges overlap (the join's check, 0x100, must print FAULT lines)
  0x1000 planted miss (Mac tests): the camera early's block handed out before the objects phase (before the player's
         own update, which it reads) and its walk taken whatever the drawing's camera is; with 0x100 (on with it) the
         drawing walks again and compares: FAULT lines when the player moved
0x2, 0x4 and 0x10 turn 0x1 on; 0x8 turns 0x4 on. Needs the scheduler's loops (job_sched_start; made here when the tick has not).
*/
#ifndef __DRAW_BLOCKS_H
#define __DRAW_BLOCKS_H

struct structure_bsp;

enum
{
	DRAW_BLOCKS_FRAME = 0x1,
	DRAW_BLOCKS_CULLING = 0x2,
	DRAW_BLOCKS_PARTICLES = 0x4,
	DRAW_BLOCKS_GEOMETRY = 0x8,
	DRAW_BLOCKS_CAMERA = 0x10,
	DRAW_BLOCKS_CHECK = 0x100,
	DRAW_BLOCKS_PLANT_CULLING = 0x200,
	DRAW_BLOCKS_PLANT_PARTICLES = 0x400,
	DRAW_BLOCKS_PLANT_GEOMETRY = 0x800,
	DRAW_BLOCKS_PLANT_CAMERA = 0x1000
};

/* nonzero if the bit is on (the setting read once; 0 for every bit when the scheduler could not start) */
int draw_blocks_on(unsigned bit);

/* the main loop (game's thread): the frame's graph opened before the tick, the drawing's part begun (its blocks take
their slot's side: tick_draw_blocks_phase) and the graph closed after the drawing (every block done) */
void draw_blocks_frame_begin(void);
void draw_blocks_drawing_begin(void);
void draw_blocks_frame_end(void);

/* render_window's start (the planted misses' place) */
void draw_blocks_window_begin(void);

/* the culling block (draw_blocks_culling.c), asked by draw_mt_culling.c first: 1 handled (handed out, or joined) */
int draw_blocks_culling_traverse(struct structure_bsp *structure, int *result);
int draw_blocks_culling_join(void);
void draw_blocks_culling_plant(void);
/* The culling after the camera early's walk (camera_early.c), whose block is handed out with it and hands out nothing itself.
The game's thread, before: at most `most` blocks to come after that block, made into `made`; their number, 0 when that block
is to cull by itself. That block, its walk done: each its share of what the walk saw (0: it culls by itself, and they find
nothing to do). The game's thread, all of them done: what they saw into `view`, which render_walk_view must still be */
struct sched_block;
struct render_globals;
int draw_blocks_culling_follow(struct sched_block *made, int most);
int draw_blocks_culling_follow_begin(struct structure_bsp *structure);
void draw_blocks_culling_follow_take(struct render_globals *view);

/* the main loop, after game_time_update: the frame's tick work is over (the blocks' starts are timed from here) */
void draw_blocks_tick_end(void);
/* a block of kind (DRAW_BLOCKS_KIND_*) begins on the calling thread (its first in the frame is timed; its slot counted) */
enum { DRAW_BLOCKS_KIND_CULLING, DRAW_BLOCKS_KIND_PARTICLES, DRAW_BLOCKS_KIND_CAMERA, DRAW_BLOCKS_KIND_CULLING_EARLY,
	DRAW_BLOCKS_KINDS };
void draw_blocks_block_began(int kind);

/* a line of counts every ten seconds (the frame's end) */
void draw_blocks_lines(void);

#endif
