/*
XENON_DRAWFAST.H

Halo 360 FPS experiment "drawfast" (2026-12-09): cheaper versions of
the hot loops of the console's drawing layer, each behind a bit of the setting
HALO_XENON_DRAWFAST (off unless set):

  1  an indexed draw's smallest and largest index found with the vector unit
     (xenon_df_index_range) instead of a compare and branch an index
  2  the kept vertices' sixteen check sums (xenon_df_parts) by a sum without
     multiplies, four words a vector step, instead of FNV-1a's word a 9-cycle
     multiply. The sums are only ever compared with sums made by the same
     function, and the setting is read once, so both sides change together
  4  a visibility test's two items written down without the state record they
     never read (xenon_d3d_drawfast.inl)
  8  the batch's lines claimed with dcbz as items are made (no memset of the
     item, no read of a line from memory when it is first written)
  16 the decals' colour set once a decal instead of once a vertex (the game's
     rasterizer_xbox_decals.c, one loop for both ways): every vertex gets the same
     position, texture coordinates and colour as with 16 off (compared vertex by vertex; 2026-12-09's first
     version swapped every decal's texture coordinates, which pictures did not show)
  32 check: with 1 or 2, every answer also made the old way (the part sums by their
     plain-C reference) and the disagreements logged; with 8, each claim's item
     checked nought and the bytes before it and past the batch checked untouched;
     with 4, each bare item's fields the hooks read compared with the full item's;
     and the visibility tests' counts logged by game step (xenon_d3d_drawfast.inl)

Bits 1 and 2 are plain functions here, also built into the bench, which checks them against the code they
replace.
*/

#ifndef XENON_DRAWFAST_H
#define XENON_DRAWFAST_H

enum
{
	XENON_DF_INDEX = 1,
	XENON_DF_PARTS = 2,
	XENON_DF_VISIBILITY = 4,
	XENON_DF_LINES = 8,
	XENON_DF_DECALS = 16,
	XENON_DF_CHECK = 32      /* 1 and 2 also done the old way in the game, disagreements counted (xenon_df_*_game) */
};

/* the setting's bits, -1 until read (xenon_drawfast_read: once, on the first ask) */
extern long xenon_drawfast_bits;
long xenon_drawfast_read(void);

/* whether bit is set in HALO_XENON_DRAWFAST. Inline, a load and a test: it is asked once an item and once a
draw, also with the setting off */
static __inline__ long xenon_drawfast_on(long bit)
{
	long bits = xenon_drawfast_bits;

	if (bits < 0)
		bits = xenon_drawfast_read();
	return (bits & bit) != 0;
}

/* the smallest and largest of count 16-bit indices a compare at a time (the code bit 1 replaces; count 0 gives
0xffff and 0) */
static __inline__ void xenon_df_index_range_plain(const unsigned short *indices, unsigned long count,
	unsigned long *smallest, unsigned long *largest)
{
	unsigned long index, low = 0xffff, high = 0;

	for (index = 0; index < count; index++)
	{
		if (indices[index] < low)
			low = indices[index];
		if (indices[index] > high)
			high = indices[index];
	}
	*smallest = low;
	*largest = high;
}

/* the smallest and largest of count 16-bit indices (count > 0) */
void xenon_df_index_range(const unsigned short *indices, unsigned long count, unsigned long *smallest,
	unsigned long *largest);

/* (the game's calls: as these, with HALO_XENON_DRAWFAST's 32 check) */
void xenon_df_index_range_game(const unsigned short *indices, unsigned long count, unsigned long *smallest,
	unsigned long *largest);
void xenon_df_parts_game(const unsigned long *base, const unsigned long *bytes, int part, unsigned long *out);

/* the sixteen parts' sums of a range's words in two streams (base[i], bytes[i]; bytes a multiple of 4):
the words of each stream in blocks of 64, block b going to part b & 15. part >= 0: that part's alone,
into out[part]; part < 0: all sixteen */
void xenon_df_parts(const unsigned long *base, const unsigned long *bytes, int part, unsigned long *out);

/* the same sums a word at a time, plain C: what xenon_df_parts must give (the bench's reference) */
void xenon_df_parts_reference(const unsigned long *base, const unsigned long *bytes, int part, unsigned long *out);

/* an item's room in a batch of limit bytes at base, from used for bytes, cleared: every 128-byte line that begins
in it by dcbz, the rest by stores. Every item of a fill must be taken this way, from the fill's start */
void xenon_df_claim(unsigned char *base, unsigned long used, unsigned long bytes, unsigned long limit);

#endif
