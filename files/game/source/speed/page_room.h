/*
PAGE_ROOM.H

Halo 360 FPS (2026-12-21): what each page of a cache holds, kept beside the cache's own list of blocks (memory/lruv_cache.c),
for a cache that is asked for room all the time: the decals' vertices.

The search for room walked the whole list for each new block: some 1,500 of them, each elsewhere in memory, each with a decal
whose flags say whether it may go: 150 to 250 us a decal, under the lock the step's threads share (0.5 ms of every step of
d20's fight; 9 of the 19 ms in which a level's new part gets its decals). Here a page has one word, the last use of the block
it belongs to, so a run of pages is judged from its last page back: a page that rules the run out rules out every run that
holds it, and most pages are never looked at. And blocks that may not go now, one after another, are passed in one stride once
they have been gone through (2026-12-22): a level's new part has some 500 markings placed in one step, each of which went past
all those placed just before it (8 of the 12 to 19 ms such a step took in The Pillar of Autumn).

The answer is the one the walk gave, block for block. Whoever changes a block says
so here; a cache whose blocks came from somewhere else (a saved game) is forgotten, and filled again from the list.
*/
#ifndef __PAGE_ROOM_H
#define __PAGE_ROOM_H

#define PAGE_ROOM_PAGES 2560                /* at most (the decals' vertices) */
#define PAGE_ROOM_GAP 0xFFFFu               /* the owner of a page no block has */
#define PAGE_ROOM_LOCKED 0xFFFFFFFFul       /* the use of a block that may not go: later than any tick */

struct page_room
{
	long page_count;                        /* 0: what the pages hold is not known */
	long block_count;
	unsigned long use[PAGE_ROOM_PAGES];     /* the last use of the page's block, 0 in a gap */
	unsigned short owner[PAGE_ROOM_PAGES + 1];   /* the page's block; after the last page, neither a block nor a gap */
	/* a row: blocks one after another that are locked or were used at `row_now`; by the page it begins with, the page it ends
	before. Known while row_epoch[page] is `epoch`, which goes on when a block may go again */
	unsigned long epoch, row_now;
	unsigned long row_epoch[PAGE_ROOM_PAGES];
	unsigned short row_end[PAGE_ROOM_PAGES];
};

/* a run of pages: it begins where a block or a gap does and ends where one does */
struct page_room_run
{
	long first_page, page_count;
	unsigned long last_use;                 /* the latest use of the blocks in it */
};

/* all one gap; from here on what the pages hold is known */
void page_room_begin(struct page_room *room, long page_count);
void page_room_forget(struct page_room *room);
/* a block stands in the pages; its last use (or PAGE_ROOM_LOCKED); its pages are free again */
void page_room_take(struct page_room *room, long first_page, long page_count, long block, unsigned long use);
void page_room_use(struct page_room *room, long first_page, long page_count, unsigned long use);
void page_room_give(struct page_room *room, long first_page, long page_count);

/* of all the runs of `page_count` pages or more, none of them longer than it need be, with no block that is locked or was
used at `now`: the one whose latest use is the oldest, then the shortest, then the first. 0 when there is none */
int page_room_find(struct page_room *room, long page_count, unsigned long now, struct page_room_run *run);
/* the blocks in a run, in rising order of their numbers: how many */
long page_room_blocks(struct page_room const *room, struct page_room_run const *run, unsigned short *blocks);
/* the block before a page, the block unused the longest (not locked, not used at `now`): -1 when there is none */
long page_room_block_before(struct page_room const *room, long page);
long page_room_oldest(struct page_room const *room, unsigned long now);

#endif
