/*
DRAW_MT_PARTICLE_CHUNKS.H

Halo 360 FPS (2026-12-16; blocks of the frame's graph since 2026-12-19): render_window's
particles pass cut into blocks, handed over in two and joined where the pass stands.
*/
#ifndef __DRAW_MT_PARTICLE_CHUNKS_H
#define __DRAW_MT_PARTICLE_CHUNKS_H

/* render_window, at its beginning, once the camera stands: hands over what needs nothing else, the weather, the particle systems
and the trails (1), or 0 (the whole pass runs in its place) */
int draw_mt_chunks_start(void);
/* (render_window, once the particles are where they belong) the pass's particles handed out too, which
draw_mt_chunks_start does not: nothing when that handed nothing out */
void draw_mt_chunks_start_particles(void);
/* render_window, where the pass stands and at the window's end: 1 the jobs' work is in, 0 the caller runs the pass */
int draw_mt_chunks_join(void);
/* as the frame's graph has closed (draw_blocks_frame_end): blocks that came too late for their join are over */
void draw_mt_chunks_frame_end(void);

/* render_window, before (0) and after (1) the pass run in its place (the Mac's check runs' reference hash) */
void draw_mt_chunks_in_place(int done);
/* asked by the pass's shared pieces (draw_mt_particles.c's paths): the chunk the calling thread runs, or NULL */
struct particle_chunk;
struct particle_chunk *draw_mt_chunks_current(void);
/* whether a chunk's jobs are out (the shared pieces' lock is then taken by everyone) */
int draw_mt_chunks_active(void);
/* the transparent queue's staging slot of the running chunk (rasterizer_transparent_geometry.c) */
int draw_mt_chunks_stage_slot(struct particle_chunk *chunk);
/* a particle deleted at the join (render_particles) */
int draw_mt_chunks_defer_delete(struct particle_chunk *chunk, long particle_index);
/* the local random seed a chunk draws from: the weather and systems chunk's own copy; any other chunk drawing one is
a fault (counted), given a scratch seed */
unsigned long *draw_mt_chunks_random_seed(struct particle_chunk *chunk, unsigned long *helper_seed);
/* the sprite counters a chunk keeps in place of build_sprite_globals' (render_sprite.c): the coverage; the sprites over half
the screen (draw_big_sprites.h) */
float *draw_mt_chunks_sprite_coverage(struct particle_chunk *chunk);
struct big_sprites *draw_mt_chunks_big_sprites(struct particle_chunk *chunk);
/* the group the chunk handed on last, when it has handed on more than `before`; its count so far */
struct transparent_geometry_group *draw_mt_chunks_last_group(struct particle_chunk *chunk, long before);
long draw_mt_chunks_group_count(struct particle_chunk *chunk);
/* the piece of a set that the running chunk builds, while it does (sprite_set_pieces.h); NULL: whole sets */
struct sprite_set_piece;
void draw_mt_chunks_piece(struct sprite_set_piece *piece);
struct sprite_set_piece *draw_mt_chunks_current_piece(struct particle_chunk *chunk);
/* a Direct3D call made by a chunk (none is expected) */
void draw_mt_chunks_note_d3d_call(struct particle_chunk *chunk);

#endif
