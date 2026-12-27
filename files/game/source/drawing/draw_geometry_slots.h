/*
DRAW_GEOMETRY_SLOTS.H

Halo 360 FPS draw-blocks (2026-12-18, HALO_XENON_DRAW_BLOCKS bit 0x8: no shared lock on
the common path): while the drawing's blocks are out (the particles' chunks, bit 0x4), each thread takes the frame's
dynamic vertices, triangles and their records from ranges of its own, refilled with one compare-and-swap on the pool's
counter, sized from what that thread used in the last window it drew in (no fixed size); the old jobs' lock
(draw_mt_shared_enter) is no longer taken for them, nor for the texture lookups that draw-reads' bit 0x1000 already
makes read-only (each slot's own lists). With bit 0x100 the join checks that no two ranges handed out overlap (a FAULT
line); bit 0x800 plants the miss (each range handed out is the one before it).
*/
#ifndef __DRAW_GEOMETRY_SLOTS_H
#define __DRAW_GEOMETRY_SLOTS_H

/* nonzero while the drawing's blocks are out and bit 0x8 is on: the callers below are used instead of the lock */
int draw_geometry_slots_active(void);

/* as _rasterizer_dynamic_vertices_new and _triangles_new: a record's index, NONE when the pool has no room */
long draw_geometry_slots_vertices_new(short type, long count);
long draw_geometry_slots_triangles_new(long count);

/* rasterizer_dynamic_geometry_begin (the game's thread, each window): the threads' ranges of the last window given up */
void draw_geometry_slots_window_begin(void);

/* the particles' join (the game's thread, every block done): the checks (bit 0x100) and the pools' use noted */
void draw_geometry_slots_join(void);

/* the texture cache changed by the game's thread while the blocks read it without the lock: a FAULT (counted). asker:
where it was asked for (a return address, read with the build's .symbols) */
void draw_geometry_slots_cache_write(const void *asker);

/* the counts' line (every ten seconds, with the particles' lines) */
void draw_geometry_slots_line(void);

#endif
