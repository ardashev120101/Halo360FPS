/* Halo 360 FPS: the table of the console's copies of the game's textures (xenon_d3d.inl), the part
with no GPU in it, so that it can be tested on the Mac.

A texture is known by where its pixels are (and, for a palettized one, by its palette): one
address holds one texture at a time. Until 2026-12-02 the table was searched from a place worked
out as (address >> 4) ^ format * 31 ^ size * 131, sixteen places on. The game's texture cache
hands out memory in pages of 16 KB, so for one format and size that gave four starting places:
after about sixty-four different addresses of a common kind no place was left, the lookup gave
nothing, and the draw went out with no texture, which with the game's alpha test is an invisible
part (thought to be the people without heads or bodies after the first level's opening; not yet
shown on the console). And no entry was ever given up, so the copy of every texture ever drawn
stayed in memory.

Now: the starting place mixes all the address's bits; an entry whose address the game has put
another texture at is used again; when no place is left the one unused longest is given up; and
the caller gives up entries not drawn for a while (xenon_texture_table_stale). */
#ifndef XENON_TEXTURE_TABLE_H
#define XENON_TEXTURE_TABLE_H

struct xenon_texture
{
	DWORD data, format_word, size_word;
	unsigned long palette_hash, sample;
	/* the game's texture cache's change number when this texture's pixels were last looked at
	(xenon_texture_cache_generation); 0 for a texture outside that cache, which is looked at every time */
	unsigned long cache_generation;
	int handle;      /* 0: could not be made */
	unsigned short width, height;
	BOOL linear;
	unsigned char used;   /* 0 never used, 1 in use, 2 given up (a search goes on past it) */
	/* xenon_texture_write_serial when this texture's copy was last made or found right */
	unsigned long write_serial;
	unsigned long last_frame;    /* the frame it was last asked for in */
	unsigned long tried_frame;   /* the frame its copy was last tried to be made in */
	/* (2026-12-04) a high-res HUD texture drawn in its place (xenon_d3d.inl): bit 0 one is, bit 1 its
	green is the meter's coverage, bit 2 its red holds exact segment thresholds (hud_hires.h) */
	unsigned char hires;
	/* (2026-12-14, the HUD's pictures kept finished: xenon_hudpics.h) borrowed: the handle is one of those, never
	freed here; coming: the game's own picture is drawn while that one is made (or cannot be), and it is asked for
	again when xenon_hudpics_changes is no longer coming_at */
	unsigned char borrowed, coming;
	unsigned long coming_at;
};

#define XENON_TEXTURES 4096
#define XENON_TEXTURE_PROBES 32

struct xenon_texture_counts
{
	unsigned long no_room;     /* lookups that found no place: the draw has no texture */
	unsigned long reused;      /* entries whose address held another texture */
	unsigned long evicted;     /* entries given up to make room */
	unsigned long stale;       /* entries given up for not being drawn */
	unsigned long in_frame;    /* different textures asked for since the caller last set this to 0 */
	unsigned long other_palette;   /* (the caller's) textures whose colours were made with another palette than the draw's */
};

/* the entry's copy given up: the GPU handle for the caller to free, or 0 (none, or a borrowed one) */
static int xenon_texture_give_up(struct xenon_texture *entry)
{
	int handle = entry->borrowed ? 0 : entry->handle;

	entry->handle = 0;
	entry->borrowed = 0;
	entry->coming = 0;
	return handle;
}

static unsigned long xenon_texture_place(DWORD data, unsigned long palette_hash)
{
	unsigned long hash = ((unsigned long)data ^ palette_hash * 40503UL) & 0xFFFFFFFFUL;

	hash = (hash ^ (hash >> 16)) * 2246822519UL & 0xFFFFFFFFUL;
	hash = (hash ^ (hash >> 13)) * 3266489917UL & 0xFFFFFFFFUL;
	return hash ^ (hash >> 16);
}

/* The entry for a texture: one in use (->used is 1), or a place for it (->used is 0: the caller
fills it), or NULL when there is no place. *freed: the GPU handle of a copy the caller must give
up first (an address reused, or an entry given up for room), or 0. */
static struct xenon_texture *xenon_texture_table_find(struct xenon_texture *table, DWORD data, DWORD format_word, DWORD size_word,
	unsigned long palette_hash, unsigned long frame, struct xenon_texture_counts *counts, int *freed)
{
	unsigned long place = xenon_texture_place(data, palette_hash), probe;
	struct xenon_texture *entry = NULL, *spare = NULL, *oldest = NULL;

	*freed = 0;
	for (probe = 0; probe < XENON_TEXTURE_PROBES; probe++)
	{
		struct xenon_texture *candidate = &table[(place + probe) % XENON_TEXTURES];

		if (!candidate->used)
		{
			if (!spare)
				spare = candidate;
			break;
		}
		if (candidate->used == 2)
		{
			if (!spare)
				spare = candidate;
			continue;
		}
		if (candidate->data == data && candidate->palette_hash == palette_hash)
		{
			if (candidate->format_word == format_word && candidate->size_word == size_word)
			{
				if (candidate->last_frame != frame)
					counts->in_frame++;
				candidate->last_frame = frame;
				return candidate;
			}
			/* (the game has put another texture where this one was) */
			*freed = xenon_texture_give_up(candidate);
			candidate->used = 0;
			counts->reused++;
			entry = candidate;
			break;
		}
		if (!oldest || candidate->last_frame < oldest->last_frame)
			oldest = candidate;
	}
	if (!entry)
		entry = spare;
	/* (no place: the one not asked for the longest, unless this frame or the last still draws it) */
	if (!entry && oldest && oldest->last_frame + 2 <= frame)
	{
		*freed = xenon_texture_give_up(oldest);
		counts->evicted++;
		entry = oldest;
	}
	if (!entry)
	{
		counts->no_room++;
		return NULL;
	}
	entry->used = 0;
	entry->last_frame = frame;
	counts->in_frame++;
	return entry;
}

/* The next entry, from *cursor on, that has a copy and was not asked for in the last `frames`
frames: it is given up here (a later search goes on past it) and its GPU handle returned for the
caller to give up; 0 when there is none. */
static int xenon_texture_table_stale(struct xenon_texture *table, unsigned long *cursor, unsigned long frame, unsigned long frames,
	struct xenon_texture_counts *counts)
{
	for (; *cursor < XENON_TEXTURES; ++*cursor)
	{
		struct xenon_texture *entry = &table[*cursor];

		if (entry->used == 1 && frame > entry->last_frame && frame - entry->last_frame > frames)
		{
			int handle = xenon_texture_give_up(entry);

			entry->used = 2;
			counts->stale++;
			++*cursor;
			if (handle)
				return handle;
		}
	}
	return 0;
}

#endif
