/*
LEVEL_PART_TIMES.H

Halo 360 FPS (2026-12-21): where a change to another part of a level (its structure bsp) spends its time, a line in the log for
each: these are the longest single pictures there are (0.4 to 0.8 s in the heavy fights on halo_dd24). The game's thread only.
*/
#ifndef __LEVEL_PART_TIMES_H
#define __LEVEL_PART_TIMES_H

void level_part_times_begin(void);
void level_part_times_mark(char const *step);   /* the step just done; the time since the mark before is its own */
void level_part_times_end(short structure_bsp_index);

#endif
