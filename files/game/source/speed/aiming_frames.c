/*
AIMING_FRAMES.C

Halo 360 FPS (2026-12-24): see aiming_frames.h.
*/

/* ---------- headers */

#include "cseries.h"
#include "models/model_animation_definitions.h"

#include "aiming_frames.h"

/* ---------- code */

#ifdef __BIG_ENDIAN__

/* `count` numbers of `width` bytes, the bytes of each the other way round; returns where the next field begins */
static long numbers_turned(
	byte const *from,
	byte *to,
	long offset,
	long count,
	long width)
{
	long number;
	long index;

	for (number = 0; number < count; number++, offset += width)
		for (index = 0; index < width; index++)
			to[offset + index] = from[offset + width - 1 - index];

	return offset;
}

/* all numbers of a frame: with the scales it is laid out as it really is, without them as aiming_screen_apply walks it. Returns its size */
static long frame_turned(
	struct animation const *animation,
	byte const *from,
	byte *to,
	boolean scales)
{
	long offset = 0;
	short node_index;

	for (node_index = 0; node_index < animation->node_count; node_index++)
	{
		if (BIT_VECTOR_TEST_FLAG(animation->nodes_with_rotation_flags, node_index))
			offset = numbers_turned(from, to, offset, 4, sizeof(short));
		if (BIT_VECTOR_TEST_FLAG(animation->nodes_with_translation_flags, node_index))
			offset = numbers_turned(from, to, offset, 3, sizeof(real));
		if (scales && BIT_VECTOR_TEST_FLAG(animation->nodes_with_scale_flags, node_index))
			offset = numbers_turned(from, to, offset, 1, sizeof(real));
	}

	return offset;
}

byte *aiming_frame_as_original(
	struct animation const *animation,
	byte *frame,
	unsigned long room[AIMING_FRAME_LONGS])
{
	/* the frame's bytes as they lie in the map: what the original's processor reads from */
	byte original[AIMING_FRAME_LONGS * sizeof(unsigned long)];

	if ((!animation->nodes_with_scale_flags[0] && !animation->nodes_with_scale_flags[1])
		|| animation->node_count > MAXIMUM_NODES_PER_ANIMATION
		|| frame_turned(animation, frame, original, TRUE) != animation->frame_size)
	{
		return frame;
	}
	frame_turned(animation, original, (byte *)room, FALSE);

	return (byte *)room;
}

#else

/* (the original's own byte order: the walk finds what it always found) */
byte *aiming_frame_as_original(
	struct animation const *animation,
	byte *frame,
	unsigned long room[AIMING_FRAME_LONGS])
{
	return frame;
}

#endif
