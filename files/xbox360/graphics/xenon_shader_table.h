/* Halo 360 FPS: the table of the pixel shaders the game's draws have asked for (xenon_d3d.inl,
xenon_pixel_shader_get), the part with no GPU in it, so that it can be tested on the Mac (with the real file).

A pixel shader is known by its key (the game's combiner states and what else its text depends on) and
the shortened variant a draw asks for. Until 2026-12-12 the table was 1,024 places, searched 32 on from
the hash's, and no entry was ever given up: with about 700 shaders in it the first draws found all 32
taken, got no shader, and were drawn with the plain stand-in (grey or pastel surfaces, grey film bars):
seen in a50 from tick 9914, in b30 at tick 14269 and, after a10 in the same session, in a30 from its
start.

Now a lookup always gives an entry. The entries hang from buckets, so one is found wherever the others
went. The first 1,024 are the table's own memory, as before; after them it grows by blocks from the
heap, up to XENON_PIXEL_SHADERS_MOST; and from then on, or when the heap has no block to give, the entry
not asked for the longest is used again (its shader is only looked up afresh when it is next wanted).
One thread at a time, as everything the hooks keep (xenon_d3d.inl, "What crosses between the two
threads"). */
#ifndef XENON_SHADER_TABLE_H
#define XENON_SHADER_TABLE_H

struct xenon_pixel_shader
{
	struct xenon_pixel_shader *next;   /* in its bucket */
	unsigned long hash;
	unsigned int variant;     /* the shortened variant's mask, or 0 */
	int handle;
	BOOL used;                /* FALSE: new, or given to another shader: the caller fills it */
	BOOL saved;               /* a missing one's text handed to xenon_shader_save_offer */
	unsigned long asked_at;   /* xenon_frame_number when a missing one was last asked for */
	unsigned long last_frame; /* ... when any draw last asked for it */
	struct nv2a_pixel_shader_key key;
};

#define XENON_PIXEL_SHADERS_FIRST 1024
#define XENON_PIXEL_SHADERS_BLOCK 256   /* (73 KB) */
#ifndef XENON_PIXEL_SHADERS_MOST
#define XENON_PIXEL_SHADERS_MOST 8192   /* (2 MB of blocks at the most, each taken when it is needed. The whole campaign in one session asks for
	3,900, a second round in the same session for 4,100 and some: console one, 2026-12-24, four hours; at 4,096 until then 177 were given up, each a
	walk over all the others and its text made anew, about a millisecond) */
#endif
#define XENON_PIXEL_SHADER_BLOCKS ((XENON_PIXEL_SHADERS_MOST - XENON_PIXEL_SHADERS_FIRST) / XENON_PIXEL_SHADERS_BLOCK)
#define XENON_PIXEL_SHADER_BUCKETS 2048   /* (a power of two) */

struct xenon_pixel_shader_table
{
	struct xenon_pixel_shader *buckets[XENON_PIXEL_SHADER_BUCKETS];
	struct xenon_pixel_shader first[XENON_PIXEL_SHADERS_FIRST];
	struct xenon_pixel_shader *blocks[XENON_PIXEL_SHADER_BLOCKS];
	unsigned long count;      /* entries in use */
	unsigned long room;       /* entries there is memory for, less XENON_PIXEL_SHADERS_FIRST */
	unsigned long given_up;   /* entries used again for another shader */
};

/* hash_words alone will not do for a bucket's number: its low bits come from the words' low bits only,
and this processor keeps a key's first small field of four (a stage's sampler, its alpha kill, the fog)
in the highest */
/* (always inlined: with a second caller the compiler once made it a call) */
static inline __attribute__((always_inline)) unsigned long xenon_pixel_shader_hash(const struct nv2a_pixel_shader_key *key, unsigned int variant)
{
	/* (HALO_XENON_DRAWOPT's 4: the key's words hashed four lanes at a time without multiplies, xenon_drawopt.h; read
	once, so every hash in the table is made the same way) */
	unsigned long words = xenon_drawopt_on(XENON_DO_KEYHASH) ? xenon_do_words_hash(key, sizeof(*key)) : hash_words(key, sizeof(*key));
	unsigned long hash = (words ^ variant * 2654435761UL) & 0xFFFFFFFFUL;

	hash = (hash ^ (hash >> 16)) * 2246822519UL & 0xFFFFFFFFUL;
	return hash ^ (hash >> 13);
}

static struct xenon_pixel_shader *xenon_pixel_shader_at(struct xenon_pixel_shader_table *table, unsigned long index)
{
	if (index < XENON_PIXEL_SHADERS_FIRST)
		return &table->first[index];
	index -= XENON_PIXEL_SHADERS_FIRST;
	return &table->blocks[index / XENON_PIXEL_SHADERS_BLOCK][index % XENON_PIXEL_SHADERS_BLOCK];
}

/* another block from the heap; FALSE: the table is as large as it may be, or the heap has none */
static BOOL xenon_pixel_shaders_grow(struct xenon_pixel_shader_table *table)
{
	unsigned long block = table->room / XENON_PIXEL_SHADERS_BLOCK;

	if (block >= XENON_PIXEL_SHADER_BLOCKS)
		return FALSE;
	table->blocks[block] = malloc(XENON_PIXEL_SHADERS_BLOCK * sizeof(struct xenon_pixel_shader));
	if (!table->blocks[block])
		return FALSE;
	table->room += XENON_PIXEL_SHADERS_BLOCK;
	platform_log("xenon: the pixel shader table holds %lu shaders and grows to %lu places (%lu KB of the heap so far)", table->count,
		XENON_PIXEL_SHADERS_FIRST + table->room, (unsigned long)(table->room * sizeof(struct xenon_pixel_shader)) >> 10);
	return TRUE;
}

/* the entry not asked for the longest, out of its bucket. (A draw keeps its shader's handle and not the
entry, so even one asked for in this frame can be taken) */
static struct xenon_pixel_shader *xenon_pixel_shader_give_up(struct xenon_pixel_shader_table *table, unsigned long frame)
{
	struct xenon_pixel_shader *oldest = &table->first[0], **link;
	unsigned long index;

	for (index = 1; index < table->count; index++)
	{
		struct xenon_pixel_shader *entry = xenon_pixel_shader_at(table, index);

		if (frame - entry->last_frame > frame - oldest->last_frame)
			oldest = entry;
	}
	for (link = &table->buckets[oldest->hash % XENON_PIXEL_SHADER_BUCKETS]; *link != oldest; link = &(*link)->next)
		;
	*link = oldest->next;
	table->given_up++;
	if (!(table->given_up & (table->given_up - 1)))
		platform_log("xenon: no room for another pixel shader (%lu held): the one not asked for the longest, %lu frames, is given up: %lu times",
			table->count, frame - oldest->last_frame, table->given_up);
	return oldest;
}

/* the entry for a key and variant: the one there is (->used), or one for the caller to fill; never none */
static struct xenon_pixel_shader *xenon_pixel_shader_entry(struct xenon_pixel_shader_table *table,
	const struct nv2a_pixel_shader_key *key, unsigned int variant, unsigned long frame)
{
	unsigned long hash = xenon_pixel_shader_hash(key, variant);
	struct xenon_pixel_shader **bucket = &table->buckets[hash % XENON_PIXEL_SHADER_BUCKETS], *entry;

	for (entry = *bucket; entry; entry = entry->next)
	{
		if (entry->hash == hash && entry->variant == variant && words_equal(&entry->key, key, sizeof(*key)))
		{
			entry->last_frame = frame;
			return entry;
		}
	}
	if (table->count < XENON_PIXEL_SHADERS_FIRST + table->room || xenon_pixel_shaders_grow(table))
		entry = xenon_pixel_shader_at(table, table->count++);
	else
		entry = xenon_pixel_shader_give_up(table, frame);
	entry->hash = hash;
	entry->key = *key;
	entry->variant = variant;
	entry->handle = 0;
	entry->used = FALSE;
	entry->saved = FALSE;
	entry->asked_at = entry->last_frame = frame;
	entry->next = *bucket;
	*bucket = entry;
	return entry;
}

#endif
