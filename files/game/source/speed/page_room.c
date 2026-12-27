/*
PAGE_ROOM.C: see page_room.h.
*/
#include "page_room.h"

/* a block may go again: no row is known any more */
static void rows_forget(struct page_room *room)
{
	if (!++room->epoch)
		room->epoch = 1;
}

void page_room_begin(struct page_room *room, long page_count)
{
	long page;

	rows_forget(room);
	room->page_count = page_count;
	room->block_count = 0;
	for (page = 0; page < page_count; page++)
		room->use[page] = 0, room->owner[page] = PAGE_ROOM_GAP;
	room->owner[page_count] = PAGE_ROOM_GAP - 1;
}

void page_room_forget(struct page_room *room)
{
	room->page_count = 0;
	room->block_count = 0;
}

void page_room_take(struct page_room *room, long first_page, long page_count, long block, unsigned long use)
{
	long page;

	for (page = first_page; page < first_page + page_count; page++)
		room->use[page] = use, room->owner[page] = (unsigned short)block;
	room->block_count++;
}

void page_room_use(struct page_room *room, long first_page, long page_count, unsigned long use)
{
	long page;

	if (use != PAGE_ROOM_LOCKED && use != room->row_now)
		rows_forget(room);
	for (page = first_page; page < first_page + page_count; page++)
		room->use[page] = use;
}

void page_room_give(struct page_room *room, long first_page, long page_count)
{
	rows_forget(room);
	page_room_take(room, first_page, page_count, PAGE_ROOM_GAP, 0);
	room->block_count -= 2;
}

/* the first page after `page` that begins a block or a gap (two blocks side by side have different numbers, two gaps are one) */
static long next_begin(struct page_room const *room, long page)
{
	unsigned short const *owner = room->owner;
	const unsigned short here = owner[page];

	while (owner[++page] == here)
		;
	return page;
}

int page_room_find(struct page_room *room, long page_count, unsigned long now, struct page_room_run *run)
{
	unsigned long const *use = room->use;
	/* (no use rules a page out before a run is found) */
	unsigned long too_late = PAGE_ROOM_LOCKED;
	long first = 0, row = -1;           /* (the first page of the row gone through now; -1: none) */
	int found = 0;

	if (page_count <= 0)
		return 0;
	if (now != room->row_now)
	{
		room->row_now = now;
		rows_forget(room);
	}
	while (first + page_count <= room->page_count)
	{
		unsigned long latest = 0;
		long page = first + page_count - 1;

		if (room->row_epoch[first] == room->epoch)
		{
			if (row < 0)
				row = first;
			first = room->row_end[first];
			room->row_end[row] = (unsigned short)first;
			continue;
		}
		for (; page >= first; page--)
		{
			const unsigned long one = use[page];

			if (one >= too_late || one == now)
				break;
			if (one > latest)
				latest = one;
		}
		if (page >= first)
		{
			/* (every run that holds this page is out) */
			const long next = next_begin(room, page);

			/* (and if it is of the block that begins here, and that one may not go now: a row) */
			if (room->owner[first] == room->owner[page] && (use[page] == now || use[page] == PAGE_ROOM_LOCKED))
			{
				if (row < 0)
					row = first;
				room->row_end[row] = (unsigned short)next;
				room->row_epoch[row] = room->epoch;
			}
			else
				row = -1;
			first = next;
			continue;
		}
		row = -1;
		{
			const long pages = next_begin(room, first + page_count - 1) - first;

			if (!found || latest < run->last_use || pages < run->page_count)
			{
				run->first_page = first;
				run->page_count = pages;
				run->last_use = latest;
				found = 1;
				/* from here on: an earlier use, or as early a one in a shorter run, which there is not when this one has
				the pages asked for and none more */
				if (pages == page_count)
				{
					if (!latest)
						break;
					too_late = latest;
				}
				else
					too_late = latest + 1;
			}
		}
		first = next_begin(room, first);
	}
	return found;
}

long page_room_blocks(struct page_room const *room, struct page_room_run const *run, unsigned short *blocks)
{
	long page, count = 0;

	for (page = run->first_page; page < run->first_page + run->page_count; page = next_begin(room, page))
	{
		const unsigned short block = room->owner[page];
		long at = count;

		if (block == PAGE_ROOM_GAP)
			continue;
		for (; at > 0 && blocks[at - 1] > block; at--)
			blocks[at] = blocks[at - 1];
		blocks[at] = block;
		count++;
	}
	return count;
}

long page_room_block_before(struct page_room const *room, long page)
{
	while (--page >= 0)
		if (room->owner[page] != PAGE_ROOM_GAP)
			return room->owner[page];
	return -1;
}

long page_room_oldest(struct page_room const *room, unsigned long now)
{
	unsigned long oldest = PAGE_ROOM_LOCKED;
	long page, block = -1;

	for (page = 0; page < room->page_count; page = next_begin(room, page))
		if (room->owner[page] != PAGE_ROOM_GAP && room->use[page] < oldest && room->use[page] != now)
			oldest = room->use[page], block = room->owner[page];
	return block;
}
