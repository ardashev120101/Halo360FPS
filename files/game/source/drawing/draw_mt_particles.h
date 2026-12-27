/*
DRAW_MT_PARTICLES.H

Halo 360 FPS (2026-12-16; since 2026-12-19 for draw-blocks' particle chunks only, HALO_XENON_DRAW_BLOCKS bit 0x4):
what the particles pass's shared pieces ask while the pass's chunks run as blocks of the frame's graph
(draw_mt_particle_chunks.c). The file keeps its old name (draw-mt's single job on its helper thread went 2026-12-19).
*/
#ifndef __DRAW_MT_PARTICLES_H
#define __DRAW_MT_PARTICLES_H

/* the pass's own code asks: is this a chunk of the pass, on a block (the shared pieces below then take its paths: the
transparent queue's staging, the directors' answers handed over, the view-model projection counted apart, particle
deletes kept for the join, the lock) */
int draw_mt_particles_on_helper(void);
/* render_particles: a particle whose owner is gone is deleted at the join, on the game's thread */
int draw_mt_particles_defer_delete(long particle_index);
/* the pieces every thread uses while others may be drawing (a texture that is not the cache's; without bit 0x8 the texture cache,
the dynamic vertices and triangles): one lock, taken only while the chunks or parts of the picture are out, by any thread; nestable.
Each enter has its leave, on the same thread, whatever has ended or begun between the two */
void draw_mt_shared_enter(void);
void draw_mt_shared_leave(void);
/* the lock's waits by scheduler slot since the last call, as a line */
void draw_mt_shared_lock_line(void);
/* the drawing layer: a Direct3D call made by a chunk (none is expected: the pass queues its draws) */
void draw_mt_particles_note_d3d_call(void);

#endif
