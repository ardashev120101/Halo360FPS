/*
TEXTURE_CACHE_DRAWN_RULE.H

Halo 360 FPS draw-reads bit 0x1000 (source/cache/xbox_texture_cache.c, texture_cache_drawn_lookup): what the drawing does
when the texture cache does not hold a texture it asks for. Kept apart so the rule has a test of its own.

The drawing's lookup only reads the cache. On a miss it may: note the miss in its slot's lists, which the game's thread
loads after the frame's drawing (texture_cache_drawn_merge), waiting for it when the drawing would have waited (NOTE);
draw the default texture this frame (DEFAULT); have the game's thread load it now while the drawing waits (FIRST_USE,
texture_cache_drawn_first_use; when that call cannot be made it notes and draws the default). Every miss the drawing
would have waited for (`block`) draws something this frame, and every miss it would have loaded (`load`) is loaded,
now or by the merge.

While the frame's blocks are out with no lock on their path (draw-blocks bit 0x8, draw_geometry_slots_active: from the
culling's join to the particles' join, which holds the structure's passes) blocks read the cache with no lock, so
nothing may load into it then (no FIRST_USE): a miss the drawing would have waited for is noted and drawn with the
default texture this frame, and the merge loads it before the next frame. Job fb1 (2026-12-19) showed the world drawn
without its textures for good where this case was left out: the lookup returned no texture and noted nothing, so the
structure's textures were never loaded.
*/
#ifndef TEXTURE_CACHE_DRAWN_RULE_H
#define TEXTURE_CACHE_DRAWN_RULE_H

enum
{
	TEXTURE_DRAWN_MISS_NOTE = 1,         /* noted for the merge, which loads it after the frame's drawing */
	TEXTURE_DRAWN_MISS_DEFAULT = 2,      /* the default texture drawn this frame */
	TEXTURE_DRAWN_MISS_FIRST_USE = 4     /* loaded now by the game's thread while the drawing waits */
};

/* a miss: block, the drawing would have waited for the texture; load, it would have loaded it; slots, the blocks are out
with no lock on their path. Returns TEXTURE_DRAWN_MISS_ bits; 0: nothing (the caller's own fallback, as with the bit
off) */
static inline int texture_cache_drawn_miss_rule(int block, int load, int slots)
{
	if (block && load)
		return slots ? TEXTURE_DRAWN_MISS_NOTE | TEXTURE_DRAWN_MISS_DEFAULT : TEXTURE_DRAWN_MISS_FIRST_USE;
	if (load)
		return TEXTURE_DRAWN_MISS_NOTE;
	if (block)
		return TEXTURE_DRAWN_MISS_DEFAULT;
	return 0;
}

#endif
