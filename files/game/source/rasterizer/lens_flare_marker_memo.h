/* port (Halo 360 FPS, 2026-12-05): a lens flare marker's direction and up, compressed, remembered.

rasterizer_lens_flare_submit_for_cluster made them again for every marker in view, every frame,
from the marker's three direction bytes alone (rasterizer_lights.c): two normalizations, two
square roots, six floors and six roundings, about 2,500 markers a frame in the first level's hangar. The BSP's markers do not change, so the results are kept here,
a slot for each marker (its index, wrapping past the table's end), with the three bytes they were
made from. A slot whose bytes are not the marker's is made again: whatever the BSP, a marker gets
what the code gives for its bytes, so nothing has to be emptied when another BSP is loaded (two
markers sharing a slot only make it again).
The game's thread alone uses it (the rendering of a frame). NOT THREAD-SAFE: a slot is three words
written with no lock, so a reader on another thread could pair one marker's key with another's
vectors. The multithreaded game loop must change this before rendering runs on more than one thread:
a table for each thread, or a sequence number around each slot's writes (a seqlock). Its 48 KB static
table is also the size of the unused array that alone moved T1's glow counts (2026-12-05): a layout change, not a fault of the table, but it bears on that hunt. */
#ifndef LENS_FLARE_MARKER_MEMO_H
#define LENS_FLARE_MARKER_MEMO_H

#define LENS_FLARE_MARKER_MEMO_SLOTS 4096

struct lens_flare_marker_memo_slot
{
	unsigned long bytes;   /* the direction bytes, i j k, with 0x01000000: 0 is an empty slot */
	unsigned long compressed_direction, compressed_up;
};

/* the direction and up for marker `index`, whose direction bytes are i, j, k: from its slot,
or made by make() and kept */
static __inline void lens_flare_marker_memo_get(
	struct lens_flare_marker_memo_slot *slots,
	long index,
	char i,
	char j,
	char k,
	void (*make)(char i, char j, char k, unsigned long *compressed_direction, unsigned long *compressed_up),
	unsigned long *compressed_direction,
	unsigned long *compressed_up)
{
	struct lens_flare_marker_memo_slot *slot = &slots[(unsigned long)index % LENS_FLARE_MARKER_MEMO_SLOTS];
	unsigned long bytes = 0x01000000UL | (unsigned long)(unsigned char)i << 16 | (unsigned long)(unsigned char)j << 8 |
		(unsigned long)(unsigned char)k;

	if (slot->bytes != bytes)
	{
		make(i, j, k, &slot->compressed_direction, &slot->compressed_up);
		slot->bytes = bytes;
	}
	*compressed_direction = slot->compressed_direction;
	*compressed_up = slot->compressed_up;
}

#endif
