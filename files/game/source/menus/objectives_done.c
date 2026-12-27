/*
OBJECTIVES_DONE.C

Halo 360 FPS: the objectives given so far, in six bytes (objectives_done.h).
*/

#include "objectives_done.h"

/* ---------- private code */

/* a place's six bits: they lie across two bytes at most, the first place in
the first byte's lower bits, on every byte order alike */
static short place_get(unsigned char const *bytes, short place)
{
	short bit = (short)(place * 6), byte_index = (short)(bit >> 3), shift = (short)(bit & 7);
	unsigned short value = bytes[byte_index];

	if (byte_index + 1 < OBJECTIVES_DONE_BYTES)
		value |= (unsigned short)(bytes[byte_index + 1] << 8);
	return (short)(value >> shift & 63);
}

static void place_set(unsigned char *bytes, short place, short value)
{
	short index;

	for (index = 0; index < 6; index++)
	{
		short bit = (short)(place * 6 + index);

		bytes[bit >> 3] = (unsigned char)((bytes[bit >> 3] & ~(1 << (bit & 7))) | (value >> index & 1) << (bit & 7));
	}
}

/* ---------- public code */

short objectives_noted(unsigned char const *bytes, short *numbers)
{
	short place, count = 0;

	for (place = 0; place < MAXIMUM_OBJECTIVES_NOTED; place++)
	{
		short value = place_get(bytes, place);

		if (value)
			numbers[count++] = (short)(value - 1);
	}
	return count;
}

void objective_note(unsigned char *bytes, short number)
{
	short numbers[MAXIMUM_OBJECTIVES_NOTED + 1], count, index, kept = 0;

	if (number < 0 || number > OBJECTIVE_NUMBER_MOST)
		return;
	count = objectives_noted(bytes, numbers);
	for (index = 0; index < count; index++)
		if (numbers[index] != number)
			numbers[kept++] = numbers[index];
	numbers[kept++] = number;
	for (index = 0; index < MAXIMUM_OBJECTIVES_NOTED; index++)
	{
		short from = (short)(index + (kept > MAXIMUM_OBJECTIVES_NOTED));

		place_set(bytes, index, (short)(from < kept ? numbers[from] + 1 : 0));
	}
}
