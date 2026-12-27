/*
CACHE_NO_ROOM.C: see cache_no_room.h.
*/
#include "cseries.h"
#include "memory/data.h"
#include "memory/lruv_cache.h"
#include "cache_no_room.h"

void platform_log(const char *format, ...);

void cache_no_room_say(struct lruv_cache const *cache, const char *name, long size)
{
	long page_bytes = 1 << cache->page_size_bits, page = 0, run = 0, longest = 0;
	long blocks = 0, pages = 0, held_blocks = 0, held_pages = 0, kept_pages = 0;
	long block_index;

	for (block_index = cache->first_block_index; block_index != NONE;)
	{
		struct lruv_cache_block const *block = datum_get(cache->blocks, block_index);
		boolean kept = cache->locked_block_proc && cache->locked_block_proc(block_index);

		/* (a run of pages that could be given: gaps, and blocks neither used in this picture nor kept by their cache) */
		run += block->first_page_index - page;
		blocks++;
		pages += block->page_count;
		if (kept || block->last_used_tick == cache->tick)
		{
			held_blocks++;
			held_pages += block->page_count;
			if (kept)
				kept_pages += block->page_count;
			longest = MAX(longest, run);
			run = 0;
		}
		else
			run += block->page_count;
		page = block->first_page_index + block->page_count;
		block_index = block->next_block_index;
	}
	longest = MAX(longest, run + cache->page_count - page);
	/* (one line of the log holds about 250 characters) */
	platform_log("%s: NO ROOM for %ld pages, \"%s\": %ld of %ld pages taken by %ld of %ld blocks; in use now or being read "
		"%ld pages of %ld blocks (%ld being read); the longest run free of those %ld pages", cache->name,
		(size + page_bytes - 1) / page_bytes, name ? name : "", pages, cache->page_count, blocks,
		(long)cache->blocks->maximum_count, held_pages, held_blocks, kept_pages, longest);
}
