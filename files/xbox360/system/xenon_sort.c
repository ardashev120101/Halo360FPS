/*
XENON_SORT.C

Halo 360 FPS (2026-12-22): the C library's qsort for the console, in the place of newlib's. Two entries the comparison does not tell apart keep the order
they came in, as they do with the PC's library (glibc merges), by which the game's pictures were looked at and approved. newlib's quicksort leaves them
in an order that changes with every other entry of the list. The game counts on it in many places without saying so: all smoke of one kind in one room
is "equal" to render_particles.c and drawn one over another in that order, so it was shuffled whenever a particle was born or died; and two panes of
glass at the same distance changed places for single pictures.

Runs of eight by insertion, then merged, the left run copied aside. A list that is in order costs one comparison an entry.
*/

#include <stdlib.h>
#include <string.h>

typedef int (*compare_proc)(const void *, const void *);

#define RUN 8
#define STACK_ROOM 2048

/* (inlined for the sizes that are sorted most, so that an entry is moved by a load and a store or two) */
static inline __attribute__((always_inline)) void sort_with_room(unsigned char *list, size_t count, const size_t size, compare_proc compare,
	unsigned char *held, unsigned char *room)
{
	size_t start, width;

	for (start = 0; start < count; start += RUN)
	{
		size_t const end = start + RUN < count ? start + RUN : count;
		size_t index, at;

		for (index = start + 1; index < end; index++)
		{
			if (compare(list + (index - 1) * size, list + index * size) <= 0)
				continue;
			memcpy(held, list + index * size, size);
			at = index;
			do
			{
				memcpy(list + at * size, list + (at - 1) * size, size);
				at--;
			}
			while (at > start && compare(list + (at - 1) * size, held) > 0);
			memcpy(list + at * size, held, size);
		}
	}
	for (width = RUN; width < count; width *= 2)
	{
		for (start = 0; start + width < count; start += 2 * width)
		{
			size_t const end = start + 2 * width < count ? start + 2 * width : count;
			size_t left = 0, right = start + width, to = start;

			if (compare(list + (right - 1) * size, list + right * size) <= 0)
				continue;
			memcpy(room, list + start * size, width * size);
			while (left < width && right < end)
			{
				if (compare(room + left * size, list + right * size) <= 0)
					memcpy(list + to++ * size, room + left++ * size, size);
				else
				{
					memcpy(list + to * size, list + right * size, size);
					to++, right++;
				}
			}
			memcpy(list + to * size, room + left * size, (width - left) * size);
		}
	}
}

/* (no memory to be had: slowly, neighbour by neighbour) */
static void sort_in_place(unsigned char *list, size_t count, size_t size, compare_proc compare)
{
	size_t index, at, byte;

	for (index = 1; index < count; index++)
		for (at = index; at > 0 && compare(list + (at - 1) * size, list + at * size) > 0; at--)
			for (byte = 0; byte < size; byte++)
			{
				unsigned char const other = list[(at - 1) * size + byte];

				list[(at - 1) * size + byte] = list[at * size + byte];
				list[at * size + byte] = other;
			}
}

void qsort(void *base, size_t count, size_t size, compare_proc compare)
{
	unsigned char stack_room[STACK_ROOM] __attribute__((aligned(16)));
	unsigned char *room = stack_room;
	size_t width = 0, need;

	if (count < 2 || !size)
		return;
	/* the longest run that is copied aside, and one entry more */
	if (count > RUN)
		for (width = RUN; width * 2 < count; width *= 2)
			;
	need = (width + 1) * size;
	if (need > sizeof(stack_room) && !(room = malloc(need)))
	{
		sort_in_place(base, count, size, compare);
		return;
	}
	switch (size)
	{
	case 2: sort_with_room(base, count, 2, compare, room, room + 2); break;
	case 4: sort_with_room(base, count, 4, compare, room, room + 4); break;
	case 8: sort_with_room(base, count, 8, compare, room, room + 8); break;
	default: sort_with_room(base, count, size, compare, room, room + size); break;
	}
	if (room != stack_room)
		free(room);
}
