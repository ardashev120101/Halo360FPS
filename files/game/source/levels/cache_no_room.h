/*
CACHE_NO_ROOM.H

Halo 360 FPS (2026-12-21): a texture or a sound found no room in its cache. The original then writes every block of the cache
into d:\stabbed.txt for its makers, in the middle of the picture: 53 ms on the console's drive (Keyes, tick 20213). The
console's log gets one line in its place, with the numbers that say why.
*/

#ifndef __CACHE_NO_ROOM_H
#define __CACHE_NO_ROOM_H
#pragma once

struct lruv_cache;

/* what the cache holds, at the moment `size` bytes for `name` found no room */
void cache_no_room_say(struct lruv_cache const *cache, const char *name, long size);

#endif /* __CACHE_NO_ROOM_H */
