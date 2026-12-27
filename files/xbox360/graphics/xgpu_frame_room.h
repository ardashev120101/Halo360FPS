/* xgpu_frame_room.h: the memory a frame's drawing is written into (command words, vertices, indices), one ring used
again as the GPU gets past it (2026-12-21).

One block of memory, a power of two long. Positions only grow (32 bits, going round); a position's place in the block is
its low bits. Pieces are taken in order and never cross the block's end. A frame's end is noted; when the GPU has
finished a frame, everything up to that end can be taken again.

  fr_setup     the block (its size a power of two)
  fr_take      a piece: its place in the block, or FR_NONE when the frames the GPU has not finished leave no room (the
               caller waits for the GPU and tells fr_finished, or hands over what it has and waits)
  fr_trim      the end of a piece given back, when nobody has taken one after it
  fr_frame_end the frame being written has ended: its number (they grow by one)
  fr_finished  the GPU has finished every frame up to this number
  fr_end_of    the position a frame ended at (one of the last FR_FRAMES)
  fr_lines     the lines a piece just taken may claim before it is written (dcbz: a line about to be written whole need not
               be read first). A claimed line can reach past the piece; what is there belongs to nobody yet, because frames
               begin on a line

Any thread takes and trims (since 2026-12-21: a compare-and-swap on the next piece's position),
at any time but while fr_frame_end or fr_drained runs: those are the game's thread's, with no other recorder at work.
fr_finished moves only the oldest byte; one thread at a time calls it, beside takers. */
#ifndef XGPU_FRAME_ROOM_H
#define XGPU_FRAME_ROOM_H

#include <stdint.h>

#define FR_NONE 0xffffffffu
#define FR_LINE 128u
#define FR_FRAMES 8u                 /* frames whose ends are remembered; more unfinished than that never happens: the
                                        hand-over waits for the frame before the last (xenon_batch_wait) */

struct fr_room
{
	unsigned char *base;             /* on a 128-byte line */
	uint32_t physical, size;         /* the block for the GPU; bytes, a power of two */
	uint32_t head, tail;             /* positions: the next piece; the oldest byte the GPU may still read */
	uint32_t ends[FR_FRAMES];        /* each frame's end, by its number */
	uint32_t ended, finished;        /* the last frame ended; the last the GPU has finished */
	uint32_t most, refused;          /* the most bytes in use at a frame's end; pieces refused for want of room */
};

static inline void fr_setup(struct fr_room *r, unsigned char *base, uint32_t physical, uint32_t size)
{
	r->base = base;
	r->physical = physical;
	r->size = size;
	r->head = r->tail = 0;
	r->ended = r->finished = 0;
	r->most = r->refused = 0;
}

static inline uint32_t fr_used(const struct fr_room *r) { return r->head - r->tail; }

/* bytes, starting on a multiple of align (a power of two) */
static inline uint32_t fr_take(struct fr_room *r, uint32_t bytes, uint32_t align)
{
	uint32_t head = __atomic_load_n(&r->head, __ATOMIC_RELAXED), at, place;

	do
	{
		at = (head + align - 1u) & ~(align - 1u);
		place = at & (r->size - 1u);
		/* (a piece is never cut in two: one that would cross the block's end starts at its beginning) */
		if (bytes > r->size - place)
		{
			at += r->size - place;
			place = 0;
		}
		/* (an old `tail` only says there is less room than there is; what it says is the GPU's past is seen as such) */
		if (bytes > r->size || at - __atomic_load_n(&r->tail, __ATOMIC_ACQUIRE) > r->size - bytes)
		{
			__atomic_add_fetch(&r->refused, 1u, __ATOMIC_RELAXED);
			return FR_NONE;
		}
	}
	while (!__atomic_compare_exchange_n(&r->head, &head, at + bytes, 1, __ATOMIC_RELAXED, __ATOMIC_RELAXED));
	return place;
}

/* a piece of `taken` bytes used only `bytes` of them: the rest is given back when nothing was taken after it (else it is
   free again with the frame) */
static inline void fr_trim(struct fr_room *r, uint32_t place, uint32_t taken, uint32_t bytes)
{
	uint32_t head = __atomic_load_n(&r->head, __ATOMIC_RELAXED);

	if (((head - (place + taken)) & (r->size - 1u)) == 0)
		__atomic_compare_exchange_n(&r->head, &head, head - (taken - bytes), 0, __ATOMIC_RELAXED, __ATOMIC_RELAXED);
}

/* the lines that begin in this piece: *first, and on to before *end. (The one the piece begins in the middle of was the
piece's before it to claim) */
static inline void fr_lines(uint32_t place, uint32_t bytes, uint32_t *first, uint32_t *end)
{
	*first = (place + FR_LINE - 1u) & ~(FR_LINE - 1u);
	*end = place + bytes;
}

static inline uint32_t fr_frame_end(struct fr_room *r)
{
	r->ended++;
	r->head = (r->head + FR_LINE - 1u) & ~(FR_LINE - 1u);
	if (r->head - r->tail > r->most)
		r->most = r->head - r->tail;
	r->ends[r->ended % FR_FRAMES] = r->head;
	return r->ended;
}

static inline uint32_t fr_end_of(const struct fr_room *r, uint32_t frame) { return r->ends[frame % FR_FRAMES]; }

static inline void fr_finished(struct fr_room *r, uint32_t frame)
{
	/* (numbers go round: "later than the last, not later than the last ended") */
	if ((int32_t)(frame - r->finished) <= 0 || (int32_t)(frame - r->ended) > 0)
		return;
	__atomic_store_n(&r->tail, r->ends[frame % FR_FRAMES], __ATOMIC_RELEASE);
	r->finished = frame;
}

/* nothing written so far is with the GPU any more (it was handed over in the middle of a frame and waited for) */
static inline void fr_drained(struct fr_room *r)
{
	r->head = (r->head + FR_LINE - 1u) & ~(FR_LINE - 1u);
	r->tail = r->head;
	r->finished = r->ended;
}

#endif
