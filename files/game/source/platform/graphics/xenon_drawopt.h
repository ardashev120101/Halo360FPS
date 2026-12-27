/*
XENON_DRAWOPT.H

Halo 360 FPS experiment "drawopt" (2026-12-16): the drawing
code made to suit the Xenon processor, each change behind a bit of the setting HALO_XENON_DRAWOPT. The ranks
are the document's. The console's default is 19 (1 + 2 + 16: the bits that gained without adding controller delay
or game-thread work in the 2026-12-16 console runs, docs section 8); 0 turns them all off. The Mac never reads it.

  1  (rank 2) the hooks' thread takes an indexed draw's smallest and largest index from the game's thread,
     which found them already (xenon_d3d_draw), instead of a compare and branch an index again; and makes
     the draw's indices less the smallest eight at a time with the vector unit (xenon_do_rebase)
  2  (rank 3) the hooks' thread asks for the next item's first lines with dcbt as it starts an item
     (xenon_do_ahead), so they are in the cache when it gets there: the game's thread wrote them on another
     core. HALO_XENON_DRAWOPT_AHEAD: how many 128-byte lines (default 16, at most 64)
  4  (rank 9) the pixel shaders' table hashes a key four words at a time without multiplies
     (xenon_do_words_hash) instead of FNV-1a's 9-cycle multiply a word. The hash only picks a bucket and is
     compared with hashes made by the same function (the setting is read once); every key is compared whole
  8  (rank 1, dropped 2026-12-16) immediate-mode vertices with the written registers alone: slower on the game's
     thread (decals 6.8 to 8.6 ms a frame in a30) and a longer tail on the hooks' (99th 23 to 39 ms); removed here
     (its code is on the OpenCE branch drawopt, 8384b5ed)
  16 (rank 4) a decal's texture coordinates turned into floats sixteen vertices at a time, the integers
     stored first and read back as floats after all of them, so that no load waits on the store just
     before it; exactly the game's s / 32767.0f (xenon_do_texcoords_unit)
  32 check: with 1, the hooks' thread also finds the range and makes the indices the old way and counts
     disagreements; with 2, every line asked for is checked to lie inside the batch

Pure functions here.
*/

#ifndef XENON_DRAWOPT_H
#define XENON_DRAWOPT_H

enum
{
	XENON_DO_INDEX = 1,
	XENON_DO_AHEAD = 2,
	XENON_DO_KEYHASH = 4,
	XENON_DO_TEXCOORDS = 16,
	XENON_DO_CHECK = 32,
	XENON_DO_DEFAULT = XENON_DO_INDEX | XENON_DO_AHEAD | XENON_DO_TEXCOORDS   /* (19) */
};

/* the setting's bits, -1 until read (xenon_drawopt_read: once, on the first ask) */
extern long xenon_drawopt_bits;
long xenon_drawopt_read(void);

static __inline__ long xenon_drawopt_on(long bit)
{
	long bits = xenon_drawopt_bits;

	if (bits < 0)
		bits = xenon_drawopt_read();
	return (bits & bit) != 0;
}

/* ---------- rank 2: an indexed draw's indices less their smallest */

/* out[i] = in[i] - minimum, a word at a time (the code bit 1 replaces) */
static __inline__ void xenon_do_rebase_plain(unsigned short *out, const unsigned short *in, unsigned long count,
	unsigned long minimum)
{
	unsigned long index;

	for (index = 0; index < count; index++)
		out[index] = (unsigned short)(in[index] - minimum);
}

/* the same, eight a vector step once out is at a 16-byte boundary (in may be anywhere: two aligned loads and a
permute); the first and last few a word at a time. Reads no byte of in outside the 16-byte blocks that hold
in[0 .. count-1], writes no byte outside out[0 .. count-1] */
void xenon_do_rebase(unsigned short *out, const unsigned short *in, unsigned long count, unsigned long minimum);

/* ---------- rank 3: the next item's lines asked for ahead */

/* the bytes [*from, *to) of the batch to ask for when the item at offset at (of bytes bytes) starts: the next
item's first lines lines, never past used (the batch's end). Nothing (from == to) for the last item */
static __inline__ void xenon_do_ahead_range(unsigned long at, unsigned long bytes, unsigned long used, unsigned long lines,
	unsigned long *from, unsigned long *to)
{
	unsigned long next = at + bytes, end = next + lines * 128;

	if (next >= used || bytes == 0)
	{
		*from = *to = used;
		return;
	}
	*from = next;
	*to = end < used ? end : used;
}

/* ---------- rank 9: a key's hash without multiplies */

/* size bytes (a multiple of 4) of words: four lanes, each word to lane i & 3 as s += w; s ^= s >> 7;
s = s rotated left 13 (each step one to one, as drawfast's part sums); then the
four lanes folded with FNV-1a and a final mix. Four chains, so each word costs about an add, a shift, an
exclusive or and a rotate, none waiting on a multiply */
static __inline__ unsigned long xenon_do_words_hash(const void *data, unsigned long size)
{
	const unsigned int *words = (const unsigned int *)data;
	unsigned int lane[4] = { 2166136261u, 2166136261u ^ 0x9e3779b9u, 2166136261u ^ 0x3c6ef372u, 2166136261u ^ 0xdaa66d2bu };
	unsigned long count = size / 4, index;
	unsigned int hash = 2166136261u;
	int k;

	for (index = 0; index + 4 <= count; index += 4)
	{
		for (k = 0; k < 4; k++)
		{
			unsigned int s = lane[k] + words[index + k];

			s ^= s >> 7;
			lane[k] = (s << 13) | (s >> 19);
		}
	}
	for (k = 0; index < count; index++, k++)
	{
		unsigned int s = lane[k] + words[index];

		s ^= s >> 7;
		lane[k] = (s << 13) | (s >> 19);
	}
	for (k = 0; k < 4; k++)
		hash = (hash ^ lane[k]) * 16777619u;
	hash ^= hash >> 15;
	hash *= 2246822519u;
	hash ^= hash >> 13;
	return hash;
}

/* ---------- rank 4: a decal's texture coordinates */

/* the most vertices one turn converts: 2 shorts each, stored before any is read back */
#define XENON_DO_TEXCOORD_TURN 16

/* for count (at most XENON_DO_TEXCOORD_TURN) vertices of stride bytes from first, whose texcoord word is at
offset bytes: out[2v] and out[2v+1] the vertex's u and v as floats, s / 32767.0f exactly as the game makes them
((real)u / 32767.0f, rasterizer_xbox_decals.c). in_order: u is the word's first short (the 2026-12-03 fix),
else its second.
A short becomes a float without a trip through the scalar conversion's memory pair: the word 0x4B400000 + s
read as a float is 12582912 + s exactly (|s| < 2^22), and the subtraction gives s exactly. All the words are
stored first and only then read back as floats, so no load waits for the store just before it. The divide is
done as the game does it */
static __inline__ void xenon_do_texcoords_unit(const unsigned char *first, unsigned long stride, unsigned long offset,
	int in_order, int count, float *out)
{
	union { unsigned int word; float number; } volatile converted[2 * XENON_DO_TEXCOORD_TURN];
	int index;

	for (index = 0; index < count; index++)
	{
		const short *in_place = (const short *)(first + index * stride + offset);
		short u = in_order ? in_place[0] : in_place[1];
		short v = in_order ? in_place[1] : in_place[0];

		converted[2 * index].word = 0x4B400000u + (unsigned int)(int)u;
		converted[2 * index + 1].word = 0x4B400000u + (unsigned int)(int)v;
	}
	for (index = 0; index < 2 * count; index++)
		out[index] = (converted[index].number - 12582912.0f) / 32767.0f;
}

#endif
