/*
MARKER_CACHE.H

Halo 360 FPS (scan fixes, 2026-12-15): model_find_marker through a small
cache (marker_cache.c).
*/

#ifndef __MARKER_CACHE_H
#define __MARKER_CACHE_H

/* model_find_marker's answer, from the cache or the search */
short marker_cache_find(long model_index, char const *name);
/* a map begun: nothing kept */
void marker_cache_forget(void);
/* models.c: the game's own search */
short model_find_marker_by_search(long model_index, char const *name);

#endif
