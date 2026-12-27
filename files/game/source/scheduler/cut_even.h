/*
CUT_EVEN.H

Halo 360 FPS (2026-12-22): a list of things of different cost, cut in its order into parts that cost about the same, for as many
threads. No game state.
*/
#ifndef __CUT_EVEN_H
#define __CUT_EVEN_H

/* where a part ends: after so many whole things, and after `within` of the pieces that the next one is made of */
struct cut_end { short things, within; };

/* costs[0 .. count - 1] into at most `parts` parts; ends[k]: where part k ends. A part is given at least `least`
if there is that much left (a thread's start costs more than a small part). Each part takes its share of what is left, so one
dear thing does not leave the parts after it without work; and it stops short of a dear thing when that comes closer to the
share. (2026-12-25) A thing dearer than what is left of the share is cut itself, if both sides are left with `least_piece` of its
cost: it is made of sizes[index] pieces that cost about the same (sizes NULL: none is ever cut). Returns how many parts were made,
0 for an empty list */
static inline int cut_even(const long *costs, const short *sizes, int count, int parts, long least, long least_piece,
	struct cut_end *ends)
{
	long left = 0, gone = 0;   /* (gone: of the present thing's cost, what the parts before have) */
	int index, made = 0, within = 0;

	for (index = 0; index < count; index++)
		left += costs[index];
	for (index = 0; index < count && made < parts; made++)
	{
		const int last = made == parts - 1;
		long share = left / (parts - made), part = 0;

		if (share < least)
			share = least;
		while (index < count && (last || part < share))
		{
			const long rest = costs[index] - gone, room = share - part;

			if (!last && rest > room)
			{
				if (sizes && costs[index] > 0)
				{
					const long pieces = (long)((long long)room * sizes[index] / costs[index]);
					const long their_cost = (long)((long long)pieces * costs[index] / sizes[index]);

					if (pieces > 0 && their_cost >= least_piece && rest - their_cost >= least_piece)
					{
						within += (int)pieces;
						gone += their_cost;
						part += their_cost;
						break;
					}
				}
				/* (whole when that comes closer to the share, and a part is never left empty) */
				if (part && rest - room > room)
					break;
			}
			part += rest;
			index++;
			within = 0;
			gone = 0;
		}
		left -= part;
		ends[made].things = (short)index;
		ends[made].within = (short)within;
	}
	return made;
}

#endif
