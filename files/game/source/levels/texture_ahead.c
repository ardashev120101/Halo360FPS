/*
TEXTURE_AHEAD.C: see texture_ahead.h.
*/

#include <stdlib.h>

#include "cseries.h"
#include "bitmaps/bitmap_group.h"
#include "bitmaps/bitmap_group_lookup.h"
#include "cache/cache_files.h"
#include "tag_files/tag_files.h"
#include "texture_ahead.h"

void platform_log(char const *format, ...);
unsigned long system_milliseconds(void);

/* (the loader has 512 places: what is left is the game's own) */
#define READS_AHEAD 256

/* in this order; those of one kind by their place in the file */
enum
{
	_ahead_first_pictures,   /* the level's opening draws it in its first seconds (texture_first.inc) */
	_ahead_level,
	_ahead_menus             /* the menus' and the loading screen's, which every level's map holds and play does not draw: last,
	                         so that they are what is left out when the cache is full */
};

struct ahead_texture
{
	struct bitmap_data *bitmap;
	int kind;
};

static struct
{
	struct ahead_texture *textures;
	long count, room;
	long next;                      /* the first not asked for yet */
	long loaded;                    /* those before it known to be in the cache */
	long left_out;                  /* no room, or not the cache's */
	long first_count;               /* the first pictures', until all of them are there */
	unsigned long began;
	double megabytes, first_megabytes;
} ahead;

/* the textures of each level's first pictures, by name: first_textures_of[] */
#include "texture_first.inc"

/* a texture's name in those lists: its group's and its place in the group (FNV-1a, 32 bits) */
static unsigned long texture_name(char const *group, short index)
{
	unsigned long name = 0x811C9DC5ul;

	while (*group)
		name = ((name ^ (unsigned char)*group++) * 0x01000193ul) & 0xFFFFFFFFul;

	return ((name ^ (unsigned char)index) * 0x01000193ul) & 0xFFFFFFFFul;
}

static int texture_kind(struct first_textures const *first, long tag_index, short index)
{
	char const *group = tag_get_name(tag_index);
	unsigned long name;
	long low = 0, high = first ? first->count : 0;

	if (!group)
		return _ahead_level;
	if (!csstrncmp(group, "ui\\shell\\", 9))
		return _ahead_menus;
	name = texture_name(group, index);
	/* (a list is in the names' order) */
	while (low < high)
	{
		long const middle = (low + high) / 2;

		if (first->names[middle] == name)
			return _ahead_first_pictures;
		if (first->names[middle] < name)
			low = middle + 1;
		else
			high = middle;
	}

	return _ahead_level;
}

static struct first_textures const *first_textures_of_level(char const *map_name)
{
	short index;

	for (index = 0; index < NUMBEROF(first_textures_of); index++)
	{
		if (!csstrcmp(first_textures_of[index].map_name, map_name))
			return &first_textures_of[index];
	}

	return NULL;
}

static int by_kind_and_offset(void const *a, void const *b)
{
	struct ahead_texture const *first = a, *second = b;

	if (first->kind != second->kind)
		return first->kind - second->kind;
	return first->bitmap->pixels_offset < second->bitmap->pixels_offset ? -1 : first->bitmap->pixels_offset > second->bitmap->pixels_offset;
}

/* the level's bitmaps the cache holds, each once */
static void list_bitmaps(char const *map_name)
{
	struct first_textures const *first = first_textures_of_level(map_name);
	struct tag_iterator iterator;
	long tag_index, bytes = 0, first_bytes = 0;

	ahead.count = ahead.first_count = 0;
	tag_iterator_new(&iterator, BITMAP_GROUP_TAG);
	while ((tag_index = tag_iterator_next(&iterator)) != NONE)
	{
		struct bitmap_group *group = bitmap_group_get(tag_index);
		short index;

		for (index = 0; group && index < group->bitmaps.count; index++)
		{
			struct bitmap_data *bitmap = bitmap_group_try_and_get_bitmap(tag_index, index);

			if (!bitmap || texture_cache_bitmap_bytes(bitmap) <= 0)
				continue;
			if (ahead.count == ahead.room)
			{
				long room = ahead.room ? ahead.room * 2 : 1024;
				struct ahead_texture *more = malloc(room * sizeof(*more));

				if (!more)
					break;
				if (ahead.count)
					csmemcpy(more, ahead.textures, ahead.count * sizeof(*more));
				if (ahead.textures)
					free(ahead.textures);
				ahead.textures = more;
				ahead.room = room;
			}
			ahead.textures[ahead.count].bitmap = bitmap;
			ahead.textures[ahead.count].kind = texture_kind(first, tag_index, index);
			if (ahead.textures[ahead.count].kind == _ahead_first_pictures)
			{
				ahead.first_count++;
				first_bytes += texture_cache_bitmap_bytes(bitmap);
			}
			ahead.count++;
			bytes += texture_cache_bitmap_bytes(bitmap);
		}
	}
	qsort(ahead.textures, ahead.count, sizeof(*ahead.textures), by_kind_and_offset);
	ahead.megabytes = bytes / 1048576.0;
	ahead.first_megabytes = first_bytes / 1048576.0;
}

static void ask_for_more(void)
{
	long pending = cache_file_reads_pending();

	while (ahead.next < ahead.count && pending < READS_AHEAD)
	{
		struct bitmap_data *bitmap = ahead.textures[ahead.next].bitmap;
		int result;

		/* (the game has asked for it itself, and it is there) */
		if (texture_cache_is_loaded(bitmap))
		{
			ahead.next++;
			continue;
		}
		cache_file_reads_ahead(ahead.textures[ahead.next].kind == _ahead_first_pictures ? _cache_read_ahead_first : _cache_read_ahead);
		result = texture_cache_load_ahead(bitmap);
		/* (no room free: the cache is full of what the level uses, and what follows is read when it is drawn) */
		if (!result)
		{
			ahead.left_out += ahead.count - ahead.next;
			ahead.count = ahead.next;
			break;
		}
		if (result < 0)
		{
			long index;

			if (ahead.textures[ahead.next].kind == _ahead_first_pictures)
				ahead.first_count--;
			for (index = ahead.next + 1; index < ahead.count; index++)
				ahead.textures[index - 1] = ahead.textures[index];
			ahead.count--;
			ahead.left_out++;
			continue;
		}
		pending++;
		ahead.next++;
	}
	cache_file_reads_ahead(_cache_read_asked_for);
}

void texture_ahead_map_loaded(char const *map_name)
{
	char const *setting = getenv("HALO_XENON_TEXTURE_AHEAD");
#ifdef HALO_XENON
	int on = !(setting && setting[0] == '0');
#else
	/* (the desktop builds' drives need no help: only to try this there) */
	int on = setting && setting[0] == '1';
#endif

	texture_ahead_map_gone();
	if (!on || !cache_file_reads_are_async())
		return;
	list_bitmaps(map_name);
	ahead.began = system_milliseconds();
	platform_log("textures ahead: this level has %ld, %.1f MB in the cache's pages; %ld of them, %.1f MB, for its first pictures",
		ahead.count, ahead.megabytes, ahead.first_count, ahead.first_megabytes);
	ask_for_more();
}

void texture_ahead_frame(void)
{
	if (!ahead.count || ahead.loaded == ahead.count)
		return;
	if (ahead.next < ahead.count)
		ask_for_more();
	while (ahead.loaded < ahead.next && texture_cache_is_loaded(ahead.textures[ahead.loaded].bitmap))
		ahead.loaded++;
	if (ahead.first_count && ahead.loaded >= ahead.first_count)
	{
		platform_log("textures ahead: those of the first pictures in memory %.1f s after the level's tags",
			(system_milliseconds() - ahead.began) / 1000.0);
		ahead.first_count = 0;
	}
	if (ahead.loaded == ahead.count)
		platform_log("textures ahead: all %ld in memory %.1f s after the level's tags; %ld left out (no room, or not the cache's)",
			ahead.count, (system_milliseconds() - ahead.began) / 1000.0, ahead.left_out);
}

void texture_ahead_map_gone(void)
{
	ahead.count = ahead.next = ahead.loaded = ahead.left_out = ahead.first_count = 0;
}

