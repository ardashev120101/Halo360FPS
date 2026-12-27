/*
STATE_COPY.H

Halo 360 FPS (2026-12-21): a large copy that the picture waits for: the game's state at a checkpoint.

The checkpoint's 20 MB were copied by one thread with memcpy, 44 ms each time (0.45 GB/s: a cache miss a line), and 13 of the
62 pictures over 50 ms in five heavy fights were just that (halo_dd24). A copy that asks for
its lines 16 ahead and claims the lines it writes makes 2.4 GB/s on one hardware thread and about 4.7 on two cores, which is
all the memory gives; a second thread on the same core takes more than it brings. So: blocks of the frame's scheduler on one hardware thread of each core.
*/
#ifndef __STATE_COPY_H
#define __STATE_COPY_H

/* where in a room of `bytes` + STATE_COPY_SLACK to put a copy of `from`: on a line of its own, and half of 64 KB away from it
modulo 64 KB (a store within a line of a line being asked for, modulo 64 KB, slows the copy two to four times) */
#define STATE_COPY_SLACK (128 * 1024)
void *state_copy_place(void *room, void const *from);

/* the game's thread, nobody else writing either side */
void state_copy(void *to, void const *from, unsigned long bytes);

#endif
