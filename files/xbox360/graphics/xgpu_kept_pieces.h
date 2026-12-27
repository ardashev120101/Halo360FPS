/* xgpu_kept_pieces.h: where in the kept vertices' room a copy goes (2026-12-23). No GPU and no libxenon in it, so that the
   Mac can test it.

   The room was one block of 32 MB, taken at the start and kept for good, though eight of the ten levels never keep a vertex (a30 17 MB, c10 10). Now it
   is made of pieces of 4 MB, each asked for when the level first needs it and all given back at the level's end. A place in it is a number from 0
   on, as if it were one block still; the piece it lies in is the number divided by a piece's size. So nothing may lie across the border of two. */
#ifndef XGPU_KEPT_PIECES_H
#define XGPU_KEPT_PIECES_H

#define KEPT_PIECE_BYTES (4u << 20)
#define KEPT_PIECES_MOST 24u               /* (HALO_XENON_KEPT_MB allows 96 MB) */

#define KEPT_TOO_LARGE 0xFFFFFFFFu         /* larger than a piece: it is not kept, but converted for each picture */
#define KEPT_NO_MORE 0xFFFFFFFEu           /* the room has no place for it any more: to be emptied */

/* the first place from `used` on for `bytes` that lies in one piece */
static inline unsigned int kept_place(unsigned int used, unsigned int bytes, unsigned int room)
{
	unsigned int at = used;

	if (!bytes || bytes > KEPT_PIECE_BYTES)
		return KEPT_TOO_LARGE;
	if (at / KEPT_PIECE_BYTES != (at + bytes - 1u) / KEPT_PIECE_BYTES)
		at = (at / KEPT_PIECE_BYTES + 1u) * KEPT_PIECE_BYTES;
	return at + bytes > room ? KEPT_NO_MORE : at;
}

#endif
