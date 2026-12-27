/*
AIMING_FRAMES.H

Halo 360 FPS (2026-12-24): the frames of an aiming pose as the original reads them.

aiming_screen_apply walks an uncompressed animation's frames reading rotations and translations and steps over no scale (the original's own fault,
kept: the game looks as it does with it). From the first node with a scale on, the walk is four bytes behind for each, so a later node's rotation
comes out of a scale's bytes. Within a number those lie the other way round on the original's processor, and the same walk finds other numbers here:
the upper arms of the Flood's carrier form were turned by up to 180 degrees from where the original has them. Its two aiming poses are the only
ones of that kind among the 12,711 animations of the 24 maps. (Found by reading PowerSpark's port to the PowerPC Mac, which mends it in its own way.)
*/
#ifndef __AIMING_FRAMES_H
#define __AIMING_FRAMES_H

struct animation;

/* the most a frame takes: a rotation, a translation and a scale for each of 64 nodes, in longs */
enum
{
	AIMING_FRAME_LONGS = 64 * (8 + 12 + 4) / 4
};

/* the frame to walk: `frame` itself, or, where the walk would read out of place, `room` with every number laid out so that the walk finds what the
original's finds */
byte *aiming_frame_as_original(struct animation const *animation, byte *frame, unsigned long room[AIMING_FRAME_LONGS]);

#endif
