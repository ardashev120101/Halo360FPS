/*
TEXTURE_AHEAD.H

Halo 360 FPS (2026-12-21): a level's textures loaded before they are first drawn.

A texture used to be read from the drive when something with it was first drawn, and the picture waited for it: in b40's heavy
fight (halo_dd24) every picture over 50 ms but one held 0.4 to 4 MB of such reads, 20 to
200 ms, and the cache of 22 MB, the Xbox's, was at times too full to take one at all ("YOU GOT STABBED": the default texture
drawn in its place). All of a level's textures are 40 to 64 MB (d40 the most: 1,009 of them, 63.5 MB in the cache's 16 KB
pages), and the game's memory on the console had 56 MB never used, so the cache holds them all (halo_port_capacity.h) and
nothing need ever be read twice.

When a level's tags are in, its textures are asked for in the order they lie in the file, behind everything else the
loader has to do (cache_files_windows.c: a read asked for ahead waits until no other does), and the game goes on. What the
game itself asks for meanwhile is loaded at once as always, and is then not asked for again. Textures are only put into free
room: loading ahead never pushes one out.

Reading them all takes some four seconds, and a level's opening film has its cuts within them: 343 Guilty Spark's second shot, 0.7 s
after the level's start, waited 0.1 s for its textures one after another, in every run (2026-12-25). So those an opening draws in its
first seconds go before the others: texture_first.inc, lists made from plays of the ten openings.
*/
#ifndef __TEXTURE_AHEAD_H
#define __TEXTURE_AHEAD_H

/* the game's thread: a level's tags are loaded (its first textures asked for), a frame's drawing is done (more, as reads are
finished), and the level's tags go */
void texture_ahead_map_loaded(char const *map_name);
void texture_ahead_frame(void);
void texture_ahead_map_gone(void);

/* the texture cache's side (source/cache/xbox_texture_cache.c). texture_cache_load_ahead: 1 the bitmap is in the cache or on
its way, 0 there was no room free for it, -1 it is not one the cache holds */
int texture_cache_load_ahead(struct bitmap_data *bitmap);
int texture_cache_is_loaded(struct bitmap_data const *bitmap);
long texture_cache_bitmap_bytes(struct bitmap_data *bitmap);

/* the loader's side (source/cache/cache_files_windows.c): how the reads asked for from here on are asked for (what nobody waits for
yet goes behind everything else); how many reads, of any kind, are not done; whether the level is one read from the cache's file */
enum
{
	_cache_read_asked_for,
	_cache_read_ahead_first,
	_cache_read_ahead
};
void cache_file_reads_ahead(int how);
long cache_file_reads_pending(void);
/* what the loader does with the next read's bytes before it says that they are there */
void cache_file_next_read_finish(void (*finish)(void *argument), void *argument);
boolean cache_file_reads_are_async(void);

#endif
