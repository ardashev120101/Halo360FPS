/*
STATE_PACK.H

Halo 360 FPS (2026-12-23): the last checkpoint, kept in memory as those lines of the
game's state that are not all zero.

The state is 20 MB at one fixed address, sized for games over a network with several times a level's own enemies. In a level's
saved games 1 to 2 MB of it are not zero, but the copy of it took all 20 for as long as the program ran. Here every line of 128
bytes is looked at; only those with something in them are copied, one behind the other, into a room of that size, with a bit for
every line that says whether it is there. Taking the checkpoint back writes those lines to their places and clears all others:
the same 20 MB, byte for byte.

Whoever owns the state knows of most of it that it holds nothing, without looking: the places of a list that were never given out, a pool
beyond its last block. Such holes are not looked at, which is what the time went to: some 4.5 of 5.5 ms for all 20 MB.

Done in blocks of the frame's scheduler on one hardware thread of each core, as state_copy.c is.

All of these: the game's thread, while nobody else writes the state.
*/
#ifndef __STATE_PACK_H
#define __STATE_PACK_H

/* the room to begin with (once, at the program's start, while there is plenty). 0: no memory for it; the first checkpoint asks
again then */
int state_pack_room(unsigned long bytes);

/* a part of the state that holds nothing: bytes from its beginning, up to but not including `to`. The lines that lie wholly in it are taken
for zeros */
struct state_hole { unsigned long from, to; };

/* Keeps `bytes` (whole lines, 32 MB at most) of `state`, which begins at a multiple of 128, in place of what was kept before. If
its lines do not fit, a larger room is taken first. 0: there was no memory for one: what was kept before is kept still, whole. */
int state_pack_keep(void const *state, unsigned long bytes, struct state_hole const *holes, int hole_count);

/* Writes what is kept over `state`, all of its bytes. 0: nothing is kept, or what is kept is no longer what was put there (its
sums are looked at first); `state` is untouched then. */
int state_pack_back(void *state);

/* for the log: the lines kept, of 128 bytes; the bytes of the room they lie in; the rooms taken so far; the lines looked at the last time */
struct state_pack_size { unsigned long lines, room, rooms, looked_at; };
void state_pack_size(struct state_pack_size *size);

/* for the log: how many of the lines from `first` on are kept, in whole pieces of 1,024 lines (128 KB) */
unsigned long state_pack_lines_of(unsigned long first, unsigned long count);

#endif
