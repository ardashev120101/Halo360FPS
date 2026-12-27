/*
LEVEL_PART_AHEAD.H

Halo 360 FPS (2026-12-21): the next part of a level (its structure bsp) prepared before the player gets there.

A level is in parts, one in memory at a time. Going from one to the next stood the game still for 0.46 to 0.76 s in c40
(halo_dd27, level_part_times.c): 165 to 264 ms to read it from the drive, 110 to 180 to turn it to this processor's byte
order, 100 to 180 to check it against its schema, 63 to 108 for the tables made of it (what is seen, the ways between
surfaces, the collision tree), and 15 to 34 to let the old one go and join everything to the new.

All but the last can be done beforehand. The parts that can come next are known: the switch volumes of the part the player is
in name them, the nearest first (a level that changes parts by its scripts has none: then the one after and the one before),
and the running scripts do, whose films change them at a cut (level_part_script.h, 2026-12-22). The first three are read
behind everything else the loader has to do, into memory of their own, and a thread of its own converts
and checks each there and makes its tables; it lets the others of its hardware thread have their turns as it goes. At the
switch the part is copied to its place, 3 ms, and the tables put to use. One that is not ready is read and prepared as before.

The part lies elsewhere while it is prepared, so its own addresses are made to point into where it is, and back at the end
(xbox_tag_walk.c, moved_by). HALO_XENON_LEVEL_PART_CHECK=1 prepares a part both ways at each switch and compares every byte of
it and of its tables. HALO_XENON_LEVEL_PART_AHEAD=0: off.
*/
#ifndef __LEVEL_PART_AHEAD_H
#define __LEVEL_PART_AHEAD_H

struct structure_bsp;

/* the game's thread: a frame's drawing is done (what comes next chosen, its read asked for, what was read given to the
thread); the level's tags go (waits for the thread, all memory given back) */
void level_part_ahead_frame(void);
void level_part_ahead_map_gone(void);

/* the part now in its place: where the same bytes as `at` (in its place) lie in the memory it was prepared in, which stays as it
is until some pictures after the next part has come: the graphics chip reads the part's vertices there, and they need no copy of
their own (1 to 4.3 ms of a switch, 2026-12-22). NULL: the part was not prepared */
void const *level_part_ahead_twin(void const *at, unsigned long bytes);

/* at a switch, on the game's thread: 1: the part is in its place, converted and checked; 0: it is to be read. Then its tables
put to use, 0: they are to be made */
int level_part_ahead_take(long tag_index, long file_offset, long file_size, void *place);
int level_part_ahead_tables(struct structure_bsp *structure);

#endif
