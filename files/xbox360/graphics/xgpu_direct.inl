/* xgpu_direct.inl: draws written straight as the GPU's commands by the threads that record them, and what the ordered
   hand-off does with them (2026-12-21).
   Part of xbox360/graphics/xgpu.c, which #includes it at its end: not compiled on its own.

   The threads:
     a recorder    (the game's thread, and the scheduler's loops while they record a part of the frame) calls
                   xenon_gpu_draw and asks for room for vertices and indices. It writes command words into pages of one
                   ring and vertices and indices into pages of another, and waits for the GPU only when a ring is full of
                   frames the GPU has not finished. What it needs is its own struct xenon_gpu_recorder, which it passes
     the hand-off  (the drawing layer's thread, hardware thread 4) takes what the recorders left in the frame's list
                   (xenon_d3d_gpu_item, OpenCE xenon_d3d_direct.inl), in order: finished pieces go into the GPU's own
                   ring as indirect buffers; copies, clears and the present are drawn with libxenon as before. It takes the
                   list's front while the rest is still being recorded, and the GPU starts on it (xenon_gpu_list_started): so what a finished cut needs is in memory when the cut is in the list
   What each owns: libxenon's device, the current target, the depth copies, the display: the hand-off's. The two rings,
   the shaders, the textures and the kept vertices, the memory given back: the recorders', together. A texture or a kept
   copy is made by one thread at a time (OpenCE's xenon_tables_lock) and read by any; direct_enter guards what is left. A
   number crosses the other way: the last frame the GPU has finished, read from the word the GPU itself writes
   (direct_look).

   A cut is a stretch of draws nothing else draws between. A recorder cuts where the hand-off must do something:
   another target, a copy of the screen, a clear, a copy of depth for visibility tests (only when a draw since the last
   one wrote depth), the end of a part or of the frame. A cut's first draw takes nothing as known (xd_begin): the
   hand-off's own drawing, or another recorder's, has changed the registers.

   A texture written again gets new memory; the old is given back to the heap once the GPU has finished the last frame
   that may read it (direct_retire). So a piece of memory holds one thing a frame, and what was written anew is forgotten
   by the GPU once, before the first command of the stretch of the list it is handed over with (xenon_gpu_list_begins). */

/* (a line that is about to be written whole: ours without reading it from memory first. dcbz clears 128 bytes here) */
#define XD_CLAIM(line) __asm__ volatile("dcbz 0,%0" : : "r"(line) : "memory")
#include "xgpu_direct.h"
#include "xgpu_frame_room.h"

/* xbox360/graphics/xenon_d3d_direct.inl: room for one of our items in the frame's list; everything written so far
   handed over and done by the GPU (0: it was not) */
extern void *xenon_d3d_gpu_item(unsigned int bytes) __attribute__((weak));
extern int xenon_d3d_gpu_drain(void) __attribute__((weak));
void Xe_pRBKickSegment(struct XenosDevice *xe, int base, int len);
void Xe_pInvalidateGpuCache_Primary(struct XenosDevice *xe, int base, int size);
void TEXTURE_FETCH(u32 *dst, u32 base, int width, int height, int pitch, int tiled, int format, u32 base_mip, int anisop,
	int filter, int uaddr, int vaddr);

/* The rings (powers of two). Measured use a frame (job p1, 2026-12-19): a30's fight 0.7 MB of vertices and 0.3 of
   indices, Blood Gulch 0.13; a level's first frames, before vertices are kept, up to 11 MB. The
   high points are in the 10-second line; a frame that does not fit is handed over in parts (direct_take) */
/* 8 MB of commands (2026-12-24; 4 until then). A crowded picture takes 2.4 to 2.8 MB of them, and a picture's parts are given out only while less than half is in use (xenon_gpu_room_for_parts): with 4 the game's
   thread waited until the chip had done with the picture before, 4.5 ms at a time, the chip then stood still for want of the next one, and that one came late: 11 pictures of Two Betrayals' fight on a day when
   chance made it a large one (halo_dd129a), and 452 waits, 2.5 s, in one round of Team Race with sixteen players (halo_dd121a). Up to 3.6 MB were in use at once in ordinary play */
#define DIRECT_WORD_BYTES (8u << 20)
/* 8 MB (2026-12-23; 16 until then, from the time when every vertex was converted anew for its frame). At most 3.7 MB of it were ever
   in use in 176 runs of halo_dd94 to dd99, and a picture's parts are given out while less than half of it is (xenon_gpu_room_for_parts). The check of
   direct draws writes each draw's vertices a second time and needs all of the 16; so does the tour of a world that stands still, which jumps to parts of the
   level whose vertices are not prepared (7.9 MB in c40's). HALO_XENON_RING_MB=1, 2, 4, 8 or 16, for a test: what becomes of a picture that is too large */
static uint32_t direct_data_bytes(void)
{
	return 8u << 20;
}
#define DIRECT_PAGE_BYTES 32768u     /* a page of commands: about 75 draws of a30's; shared by a recorder's cuts that fit in it */
#define DIRECT_PAGES 128u            /* pages in a cut, at most: 4 MB, half the ring */
#define DIRECT_SPACE_BYTES 32768u    /* a recorder's piece of the other ring, for vertices and indices (a30's fight: about 1 MB
                                        a frame). One draw's that take over a quarter of it are taken from the ring itself */
#define DIRECT_WHOLE 32u             /* of those, how many are remembered until they are sent on their way to memory */

enum direct_kind { DIRECT_PIECES = 1, DIRECT_TARGET, DIRECT_COPY, DIRECT_CLEAR_COLOR, DIRECT_CLEAR_WITHIN, DIRECT_FILL, DIRECT_PASS, DIRECT_KEEP, DIRECT_DRAIN,
	DIRECT_DEPTH, DIRECT_SMOOTH, DIRECT_KINDS };
struct direct_span { uint32_t at, count; };   /* a GPU address; words of commands, or bytes of memory changed */
struct direct_item
{
	enum direct_kind kind;
	unsigned int page_count, draws, vertices;
	int writes_depth, draws_screen;  /* (writes_depth: depth or stencil; changes_depth: depth) */
	int changes_depth;
	int target, alpha, depth, keep_color;
	unsigned int level, color, from, to;   /* (from, to: DIRECT_CLEAR_WITHIN's and DIRECT_SMOOTH's part of the screen; to 0: all of it) */
	const char *name;                /* DIRECT_PASS */
	struct direct_span pages[];
};

/* direct_on (xgpu.c): xenon_gpu_direct_start was called, draws go this way */
/* the frame each of the GPU's end marks stands for (written by the hand-off before the GPU is given the mark) */
static struct { volatile uint32_t mark, frame; } direct_marks[8];
static uint32_t direct_present_number;   /* (the hand-off's) the frame about to be presented */
/* the last frames that something was left out of for want of room (direct_take_slow), by their numbers; any recorder writes */
static volatile uint32_t direct_lacking[8];
static uint32_t direct_ring_words;       /* (the hand-off's) words this frame put in the GPU's ring */
static uint32_t direct_frame_from;       /* (the hand-off's; with the lists done, direct_drain's) where in `data` the frame it
                                            does begins */
static int direct_early;                 /* (the hand-off's) the GPU has begun on that frame: its front was finished first */

/* what one thread needs to write draws */
#define DIRECT_NO_TARGET (-1)
struct xenon_gpu_recorder
{
	struct xd_writer writer;
	uint32_t *piece;                 /* where the open cut's words begin in the open page */
	int open;
	struct direct_span pages[DIRECT_PAGES];
	unsigned int page_count, draws, vertices;
	int writes_depth, draws_screen, changes_depth;
	/* its piece of the vertices' and indices' ring: the next free byte, the end, and from where on memory does not hold
	   yet what was written; and what it took from the ring itself since then */
	uint32_t space, space_end, space_from;
	struct { uint32_t place, bytes; } whole[DIRECT_WHOLE];
	unsigned int whole_count;
	uint32_t frame;                  /* the frame its page and its piece belong to (struct direct, `frame`) */
	int began;                       /* (a cut has begun: the check mode's) */
	int target;                      /* what is drawn into after everything it has recorded so far; DIRECT_NO_TARGET: it cannot
	                                    know, another recorder's commands come between */
	unsigned int level;
	int hiz_live, screen_copy_stale;
	int depth_given;                 /* the level's depth has been asked for (DIRECT_DEPTH), and nothing came since that changes it or
	                                    the chip's textures */
	/* the texture at each stage, and the words made for textures drawn lately (direct_fetch) */
	struct { int handle; uint32_t how, serial; } stage[XD_STAGES];
	struct direct_words { int handle; uint32_t how, serial, words[6]; } made[256];
	/* what the last draw was, kept for the next (direct_draw). behind: XD_SAME_* parts that have changed since the last
	   draw written */
	int taken;                       /* there was one */
	unsigned int behind;
	struct xd_state state;
	int state_hiz_live, state_target;
	struct shader *vertex, *pixel;   /* of `program` */
	const struct xvp_layout *own;    /* and the game's own vertices it reads; NULL: converted ones */
	struct xd_program program;
	int pixel_constants_owed;        /* the writer does not hold the game's pixel constants as they were last given */
	int tested;                      /* the last draw's pixel shader has a twin that reads the level's depth, or is one */
	struct { unsigned long cuts, by[DIRECT_KINDS], waits, wait_ticks, dropped; } counts;
} __attribute__((aligned(128)));

#define DIRECT_RECORDERS 6u          /* one a hardware thread */
#define DIRECT_RANGES 64u            /* pieces of memory changed between two stretches; more: the GPU forgets all it has read */
static struct
{
	struct fr_room words, data;
	uint32_t frame;                  /* the frame being recorded: its pages and pieces are no other's */
	uint32_t texture_serial;         /* raised when any texture's memory or place changes */
	struct xd_target screen;
	int gave_up;                     /* the GPU did not come back in time (direct_take_slow) */
	uint32_t lacked;                 /* the last picture that a ring had no room for: draws of it were left out; 0: none */
	struct xenon_gpu_recorder *recorders[DIRECT_RECORDERS];
	unsigned int recorder_count;
	/* ---- with direct_enter held */
	struct { volatile int held; unsigned int thread, depth; } lock __attribute__((aligned(128)));
	/* memory changed since the GPU was last told to forget */
	struct direct_span ranges[DIRECT_RANGES];
	unsigned int range_count;
	int all_changed;
	/* memory the GPU may still read, by the frame it was given up in */
	struct { void *memory; uint32_t frame; } *retired;
	unsigned int retired_count, retired_room;
	struct { unsigned long drains, renewed, ranges_full, lock_waits, room_waits, room_ticks, ring_waits, alone; unsigned int ring_most; } counts;
	/* the most that was in use of each ring when a picture's parts were to be given out, since the start (xenon_gpu_room_for_parts: more than half, and one waits) */
	struct { uint32_t words, data; } before_parts;
} direct __attribute__((aligned(128)));

/* the GPU's ring holds 8,192 words and may still hold the frame before: one frame puts at most this many in, then the
   GPU is waited for (a30's fight: about 1,500, arithmetic; the log's line of every 600 frames says what was needed). 3,000 until
   2026-12-22: The Maw's closing film needs 3,040 and waited 84 times, Keyes' fights 3,007 */
#define DIRECT_RING_MOST 3900u

/* xgpu_pass_times.inl (a measurement switch) */
static void pass_mark(const char *name);
static void pass_frame_end(void);
static const char PASS_WAITS[];

/* what is left to guard between recorders: memory changed and given back, a pair of shaders seen for the first time, a
   full ring. A few times a frame, for a moment. The thread that has it may take it again */
static void direct_enter(void)
{
	const unsigned int me = hardware_thread_now() + 1u;
	int none = 0;

	if (__atomic_load_n(&direct.lock.thread, __ATOMIC_RELAXED) == me)
	{
		direct.lock.depth++;
		return;
	}
	if (!__atomic_compare_exchange_n(&direct.lock.held, &none, 1, 0, __ATOMIC_ACQUIRE, __ATOMIC_RELAXED))
	{
		do
		{
			while (direct.lock.held)
				wait_turn();
			none = 0;
		}
		while (!__atomic_compare_exchange_n(&direct.lock.held, &none, 1, 0, __ATOMIC_ACQUIRE, __ATOMIC_RELAXED));
		direct.counts.lock_waits++;
	}
	__atomic_store_n(&direct.lock.thread, me, __ATOMIC_RELAXED);
}

static void direct_leave(void)
{
	if (direct.lock.depth)
	{
		direct.lock.depth--;
		return;
	}
	__atomic_store_n(&direct.lock.thread, 0u, __ATOMIC_RELAXED);
	__atomic_store_n(&direct.lock.held, 0, __ATOMIC_RELEASE);
}

/* libxenon calls that write a cache invalidate into the device's own ring are given this one by the recorder: the
   device proper is the hand-off's. What they invalidate, the recorder notes itself (direct_changed) */
static struct XenosDevice direct_side;
static uint32_t direct_side_words[1024];

static struct XenosDevice *recorder_xe(void)
{
	if (!direct_on)
		return xe;
	direct_side.rb_secondary = direct_side_words;
	direct_side.rb_secondary_wptr = direct_side.last_wptr = 0;
	return &direct_side;
}

/* the game's side, once, before the GPU is started: draws go this way from the first */
void xenon_gpu_direct_start(void)
{
	if (state == 0 && xenon_d3d_gpu_item && xenon_d3d_gpu_drain)
		direct_on = 1;
}

/* a recorder's structure, for one thread's use from here on (the first is the game's thread's: direct_setup). NULL: no
   memory, or there are six */
struct xenon_gpu_recorder *xenon_gpu_recorder_new(void)
{
	struct xenon_gpu_recorder *r = direct.recorder_count < DIRECT_RECORDERS ? memalign(128, sizeof(*r)) : NULL;

	if (!r)
		return NULL;
	memset(r, 0, sizeof(*r));
	r->screen_copy_stale = 1;
	direct.recorders[direct.recorder_count++] = r;
	return r;
}

/* the game's thread's; NULL before the GPU is started */
struct xenon_gpu_recorder *xenon_gpu_recorder_first(void)
{
	return direct.recorders[0];
}

/* start(), in place of the frame's vertex and index buffers. 0: no memory */
static int direct_setup(void)
{
	const uint32_t data_bytes = direct_data_bytes();
	unsigned char *words = memalign(128, DIRECT_WORD_BYTES), *data = memalign(128, data_bytes);

	if (!words || !data)
	{
		free(words);
		free(data);
		return 0;
	}
	if (!xenon_gpu_recorder_new())
	{
		free(words);
		free(data);
		return 0;
	}
	direct.frame = 1;
	fr_setup(&direct.words, words, chip_address(words), DIRECT_WORD_BYTES);
	fr_setup(&direct.data, data, chip_address(data), data_bytes);
	direct.screen.surface_info = (uint32_t)xe->edram_pitch | ((uint32_t)xe->edram_hizpitch << 18);
	direct.screen.color_info = ((uint32_t)xe->edram_colorformat << 16) | (uint32_t)xe->edram_color0base;
	direct.screen.depth_info = (uint32_t)xe->edram_depthbase;
	direct.screen.width = (uint32_t)xe->vp_xres;
	direct.screen.height = (uint32_t)xe->vp_yres;
	printf("xgpu: draws are written straight as the GPU's commands: rings of %u KB of commands and %u KB of vertices and "
		"indices\n", DIRECT_WORD_BYTES >> 10, (unsigned int)data_bytes >> 10);
	return 1;
}

/* (xgpu_stall.inl) the ring of the draws' own words, for the file of a stop */
static const void *direct_words_at(uint32_t *bytes)
{
	*bytes = direct_on ? DIRECT_WORD_BYTES : 0;
	return direct.words.base;
}

/* ---- the recorder: memory */

/* what was written into these bytes goes to memory, where the GPU reads it */
static void direct_to_memory(const void *start, uint32_t bytes)
{
	uint32_t at = (uint32_t)start & ~127u;
	const uint32_t end = (uint32_t)start + bytes;

	for (; at < end; at += 128)
		__asm__ volatile("dcbst 0, %0" : : "r"(at));
}

/* this memory holds something new: on its way to where the GPU reads it, and the GPU is to forget what it read there
   before what is recorded from now on is drawn (xenon_gpu_list_begins). In memory when this returns: another recorder may use
   it at once, and its cut be drawn while this one goes on */
static void direct_changed(const void *start, unsigned int bytes)
{
	const uint32_t first = (uint32_t)start & 0x7FFFFF80u, last = (((uint32_t)start + bytes + 127u) & 0x7FFFFF80u);

	if (!bytes)
		return;
	direct_to_memory(start, bytes);
	__asm__ volatile("sync");
	direct_enter();
	if (direct.range_count && direct.ranges[direct.range_count - 1].at + direct.ranges[direct.range_count - 1].count == first)
		direct.ranges[direct.range_count - 1].count += last - first;
	else if (direct.range_count < DIRECT_RANGES)
	{
		direct.ranges[direct.range_count].at = first;
		direct.ranges[direct.range_count++].count = last - first;
	}
	else
	{
		direct.all_changed = 1;
		direct.counts.ranges_full++;
	}
	direct_leave();
}

/* memory the GPU may still read: given back to the heap when the frame being recorded has been drawn */
static void direct_retire(void *memory)
{
	if (!memory)
		return;
	direct_enter();
	if (direct.retired_count == direct.retired_room)
	{
		unsigned int room = direct.retired_room ? direct.retired_room * 2 : 256;
		void *more = realloc(direct.retired, room * sizeof(*direct.retired));

		if (more)
		{
			direct.retired = more;
			direct.retired_room = room;
		}
	}
	/* (no memory to note it: lost, not reused under the GPU) */
	if (direct.retired_count < direct.retired_room)
	{
		direct.retired[direct.retired_count].memory = memory;
		direct.retired[direct.retired_count++].frame = direct.words.ended + 1;
	}
	direct_leave();
}

/* what the GPU has finished, from the mark it writes at each frame's end: room and memory back (with direct_enter) */
static void direct_look_held(void)
{
	uint32_t mark, frame;
	unsigned int index, kept_count = 0;

	Xe_pSyncFromDevice(xe, xe->rb + 0x10100, 4);   /* (libxenon's SCRATCH_WRITEBACK) */
	mark = *(volatile uint32_t *)(xe->rb + 0x10100);
	if (direct_marks[mark & 7].mark != mark)
		return;
	__sync_synchronize();
	frame = direct_marks[mark & 7].frame;
	if ((int32_t)(frame - direct.words.finished) <= 0)
		return;
	direct.gave_up = 0;
	fr_finished(&direct.words, frame);
	fr_finished(&direct.data, frame);
	for (index = 0; index < direct.retired_count; index++)
		if ((int32_t)(direct.retired[index].frame - frame) <= 0)
			free(direct.retired[index].memory);
		else
			direct.retired[kept_count++] = direct.retired[index];
	direct.retired_count = kept_count;
}

static void direct_look(void)
{
	direct_enter();
	direct_look_held();
	direct_leave();
}

/* everything written so far drawn: the rings are empty again (the game's thread, no part out). 0: it was not (the hand-off
   is stuck, or parts are being recorded) */
static void direct_cut(struct xenon_gpu_recorder *r);
static void direct_space_to_memory(struct xenon_gpu_recorder *r, unsigned int kept);
static struct direct_item *direct_item(struct xenon_gpu_recorder *r, enum direct_kind kind, unsigned int spans);
static int direct_drain(struct xenon_gpu_recorder *r)
{
	if (r != direct.recorders[0])
		return 0;
	direct_cut(r);
	/* (also what a draw has written that is not in a cut yet) */
	direct_space_to_memory(r, 0);
	__asm__ volatile("sync");
	direct_item(r, DIRECT_DRAIN, 0);
	if (!xenon_d3d_gpu_drain())
		return 0;
	/* (every open page goes too: its place in the ring counts as free from here on) */
	direct.frame++;
	fr_drained(&direct.words);
	fr_drained(&direct.data);
	direct_frame_from = direct.data.head;
	direct.counts.drains++;
	return 1;
}

/* a piece of a ring; when unfinished frames leave no room the GPU is waited for, and a frame that fills the ring by
   itself is handed over and drawn so far. FR_NONE: neither helped (said, counted; the draw is left out) */
static __attribute__((noinline)) uint32_t direct_take_slow(struct xenon_gpu_recorder *r, struct fr_room *room, uint32_t bytes, uint32_t align)
{
	uint64_t before = mftb();
	uint32_t place = FR_NONE;
	int drained = 0;
	static int said;

	if (bytes <= room->size)
		for (;;)
		{
			direct_look();
			place = fr_take(room, bytes, align);
			if (place != FR_NONE)
				break;
			if (room->finished == room->ended)
			{
				if (drained || !direct_drain(r))
					break;
				drained = 1;
				continue;
			}
			/* (a GPU or a hand-off that did not come back in 5 s is not waited for again until it moves: the game goes on,
			its draws left out) */
			if (direct.gave_up)
				break;
			wait_turn();
			if (tb_diff_msec(mftb(), before) >= 5000)
				direct.gave_up = 1;
		}
	r->counts.waits++;
	r->counts.wait_ticks += (unsigned long)(mftb() - before);
	waited_since(before);
	if (place == FR_NONE)
	{
		const uint32_t frame = direct.words.ended + 1u;   /* (the one being recorded: xenon_gpu_frame_recorded) */

		direct_lacking[frame & 7u] = frame;
		__atomic_store_n(&direct.lacked, frame, __ATOMIC_RELAXED);
		r->counts.dropped++;
		if (!said)
			printf("xgpu: no room for %u bytes of a draw (%u in use of %u; the GPU has finished frame %u of %u): left out\n",
				(unsigned int)bytes, (unsigned int)fr_used(room), (unsigned int)room->size, (unsigned int)room->finished,
				(unsigned int)room->ended);
		said = 1;
	}
	return place;
}

static inline uint32_t direct_take(struct xenon_gpu_recorder *r, struct fr_room *room, uint32_t bytes, uint32_t align)
{
	uint32_t place = fr_take(room, bytes, align);

	return __builtin_expect(place != FR_NONE, 1) ? place : direct_take_slow(r, room, bytes, align);
}

/* a texture written again: new memory of the same size for it (what is in the old copied when `keep`), the old given
   back once the GPU is past it. 0: no memory, nothing changed */
static int direct_renew(void **memory, unsigned int bytes, int keep)
{
	void *more;

	if (!bytes)
		return 1;
	more = memalign(4096, bytes);
	if (!more)
	{
		statistics.textures_refused++;
		return 0;
	}
	if (keep)
		memcpy(more, *memory, bytes);
	else
		memset(more, 0, bytes);
	direct_retire(*memory);
	*memory = more;
	__atomic_add_fetch(&direct.texture_serial, 1u, __ATOMIC_RELEASE);
	direct.counts.renewed++;
	return 1;
}

/* ---- the recorder: cuts */

/* the open cut's words in the open page, one more piece for the hand-off */
static void direct_piece_end(struct xenon_gpu_recorder *r)
{
	uint32_t *at = r->writer.at;

	if (!at || at == r->piece)
		return;
	direct_to_memory(r->piece, (uint32_t)((char *)at - (char *)r->piece));
	r->pages[r->page_count].at = chip_address(r->piece);
	r->pages[r->page_count++].count = (uint32_t)(at - r->piece);
	/* (the next piece starts on a line) */
	r->writer.at = r->piece = (uint32_t *)(((uint32_t)at + 127u) & ~127u);
}

/* HALO_XENON_FORGET_PAGES=0, for a test: both things direct_forget's comment tells of as they were until 2026-12-22 */
static int direct_whole_pages(void)
{
	static int on = -1;

	if (__builtin_expect(on < 0, 0))
	{
		const char *setting = getenv("HALO_XENON_FORGET_PAGES");

		on = !(setting && setting[0] == '0');
		if (!on)
			printf("xgpu: PLANTED: the GPU is told to forget no whole pages, and stretches share lines (HALO_XENON_FORGET_PAGES=0)\n");
	}
	return on;
}

/* the vertices and indices written since the last time, on their way to memory. `kept`: how many of the pieces taken last
   from the ring itself may not be written yet (they stay remembered) */
static void direct_space_to_memory(struct xenon_gpu_recorder *r, unsigned int kept)
{
	unsigned int index, done = r->whole_count - kept;

	if (r->space_from != r->space)
		direct_to_memory(direct.data.base + r->space_from, r->space - r->space_from);
	r->space_from = r->space;
	for (index = 0; index < done; index++)
		direct_to_memory(direct.data.base + r->whole[index].place, r->whole[index].bytes);
	for (index = 0; index < kept; index++)
		r->whole[index] = r->whole[done + index];
	r->whole_count = kept;
}

static struct direct_item *direct_item(struct xenon_gpu_recorder *r, enum direct_kind kind, unsigned int spans)
{
	struct direct_item *item = xenon_d3d_gpu_item(sizeof(struct direct_item) + spans * sizeof(struct direct_span));

	r->counts.by[kind]++;
	/* (what libxenon draws there takes the chip's textures) */
	if (kind != DIRECT_PIECES && kind != DIRECT_PASS && kind != DIRECT_CLEAR_COLOR)
		r->depth_given = 0;
	if (item)
	{
		memset(item, 0, sizeof(*item));
		item->kind = kind;
	}
	return item;
}

/* the open cut ends: its pieces go to the hand-off */
static void direct_cut(struct xenon_gpu_recorder *r)
{
	struct direct_item *item;

	if (!r->open)
		return;
	r->open = 0;
	direct_piece_end(r);
	direct_space_to_memory(r, 0);
	__asm__ volatile("sync");
	/* (the next draw's vertices begin on a line of their own: the GPU may read this cut's last line, with nothing behind it yet,
	before they are there. direct_forget) */
	if (direct_whole_pages())
		r->space = r->space_from = (r->space + 127u) & ~127u;
	item = direct_item(r, DIRECT_PIECES, r->page_count);
	if (item)
	{
		item->draws = r->draws;
		item->vertices = r->vertices;
		item->writes_depth = r->writes_depth;
		item->changes_depth = r->changes_depth;
		item->draws_screen = r->draws_screen;
		item->page_count = r->page_count;
		memcpy(item->pages, r->pages, r->page_count * sizeof(struct direct_span));
	}
	r->counts.cuts++;
	r->page_count = r->draws = r->vertices = 0;
	r->writes_depth = r->draws_screen = r->changes_depth = 0;
}

/* before a visibility test: the copy of depth it is counted in must have every depth written so far */
void xenon_gpu_cut_for_depth(struct xenon_gpu_recorder *r)
{
	if (r->writes_depth)
		direct_cut(r);
	/* (the hand-off's copy of depth leaves the screen as what is drawn into) */
	if (r->target)
	{
		direct_cut(r);
		direct_item(r, DIRECT_TARGET, 0);   /* (nought: the screen) */
		r->target = 0;
		r->level = 0;
	}
}

/* ---- a part of the frame: recorded by a thread with a recorder of its own, its commands in their place in the frame's
   list (OpenCE xenon_d3d_direct.inl) */

/* what a part that begins where this recorder is now needs to know of it */
void xenon_gpu_part_start(const struct xenon_gpu_recorder *r, struct xenon_gpu_part *start)
{
	start->hiz_live = r->hiz_live;
}

/* this recorder begins a part. What the commands before it leave drawn into, and whether they changed the screen, it does
   not know: its first draw says what it goes into, and the screen's copy is made before it is read */
void xenon_gpu_part_begin(struct xenon_gpu_recorder *r, const struct xenon_gpu_part *start)
{
	r->target = DIRECT_NO_TARGET;
	r->level = 0;
	r->hiz_live = start->hiz_live;
	r->screen_copy_stale = 1;
	r->depth_given = 0;
}

/* its last commands go to its list */
void xenon_gpu_part_end(struct xenon_gpu_recorder *r)
{
	direct_cut(r);
	/* (nothing is owed to memory: room taken for a draw that was left out) */
	direct_space_to_memory(r, 0);
	__asm__ volatile("sync");
}

/* another recorder's part comes here among this one's commands */
void xenon_gpu_part_placed(struct xenon_gpu_recorder *r)
{
	direct_cut(r);
	r->target = DIRECT_NO_TARGET;
	r->level = 0;
	r->screen_copy_stale = 1;
	r->depth_given = 0;
}

/* what is drawn from here on is timed by the GPU under this name (xgpu_pass_times.inl; the name stays where it is) */
static void direct_pass(struct xenon_gpu_recorder *r, const char *name)
{
	struct direct_item *item;

	direct_cut(r);
	item = direct_item(r, DIRECT_PASS, 0);
	if (item)
		item->name = name;
}

void xenon_gpu_pass(struct xenon_gpu_recorder *r, const char *name)
{
	if (xenon_gpu_pass_times() != 3)
		direct_pass(r, name);
}

/* (HALO_XENON_PASS_TIMES=3) a draw with another pixel program than the one before: timed under its fingerprint. Two threads
   may write the same name at once, the same letters */
static void direct_pass_program(struct xenon_gpu_recorder *r)
{
	static char (*names)[9];
	char *name;

	if (!names && !(names = calloc(MAXIMUM_SHADERS, sizeof(names[0]))))
		return;
	name = names[r->pixel - shaders];
	if (!name[0])
		snprintf(name, sizeof(names[0]), "%08x", (unsigned int)r->pixel->hash);
	direct_pass(r, name);
}

/* whether the rings have room to let several threads fill them (only the game's thread can hand a frame over in parts when
   one is full): under half of each in use */
/* (2026-12-21) when unfinished frames hold more than half a ring the GPU is waited for, until it has finished enough of them:
   it is two frames behind at the most. Until then a picture that began so was drawn by the game's thread alone, 57 ms of it
   where a new place came into view in c40 (tick 14123). 0: the frame being recorded fills
   the rings by itself, or the GPU does not come (50 ms).
   (2026-12-23) Nor is a picture given out within a second of one that a ring had no room for: only the game's thread can hand over what there is and go on
   (direct_drain); what the others cannot place is left out. Until then a commands' ring that had once been full to the byte ended the spreading for good, and
   a full ring of vertices was not asked about */
#define LACKED_FRAMES 60u
int xenon_gpu_room_for_parts(void)
{
	const uint64_t before = mftb();
	int waited = 0;

	for (;; waited = 1, wait_turn())
	{
		direct_look();
		if (!waited)
		{
			const uint32_t words = fr_used(&direct.words), data = fr_used(&direct.data);

			if (words > direct.before_parts.words)
				direct.before_parts.words = words;
			if (data > direct.before_parts.data)
				direct.before_parts.data = data;
		}
		if ((direct.lacked && direct.words.ended + 1u - direct.lacked < LACKED_FRAMES) || direct.gave_up)
		{
			direct.counts.alone++;
			return 0;
		}
		if (fr_used(&direct.words) < direct.words.size / 2u && fr_used(&direct.data) < direct.data.size / 2u)
			break;
		if (direct.words.finished == direct.words.ended || tb_diff_msec(mftb(), before) >= 50)
			return 0;
	}
	if (waited)
	{
		direct.counts.room_waits++;
		direct.counts.room_ticks += (unsigned long)(mftb() - before);
		waited_since(before);
	}
	return 1;
}

void xenon_gpu_screen_size(unsigned int *width, unsigned int *height)
{
	*width = direct.screen.width;
	*height = direct.screen.height;
}

static void direct_target_of(int handle, unsigned int level, struct xd_target *t)
{
	const int deep = target_has_depth(handle);

	if (!handle)
	{
		*t = direct.screen;
		return;
	}
	/* (as target_switch sets libxenon's device) */
	t->width = target_across(natives[handle - 1], level);
	t->height = target_down(natives[handle - 1], level);
	t->surface_info = (deep ? 320u : 160u) | ((deep ? 320u : 160u) << 18);
	t->color_info = TARGET_FIRST_TILE;
	t->depth_info = TARGET_FIRST_TILE + (deep ? 64u : 16u);
}

/* a new frame, or the rings emptied in the middle of one: this recorder's page and piece of before are no longer its own */
static inline void direct_frame_of(struct xenon_gpu_recorder *r)
{
	if (r->frame == direct.frame)
		return;
	r->frame = direct.frame;
	r->writer.at = NULL;
	r->space = r->space_end = r->space_from = 0;
	r->whole_count = 0;
}

/* a page with room for one draw, and a cut open in it. 0: no room (the draw is left out) */
static int direct_ready(struct xenon_gpu_recorder *r)
{
	direct_frame_of(r);
	if (!r->writer.at || !xd_room(&r->writer))
	{
		uint32_t place;

		/* (the open cut goes on in the next page: the GPU keeps its registers from one indirect buffer to the next) */
		if (r->open)
			direct_piece_end(r);
		if (r->page_count == DIRECT_PAGES - 1)
			direct_cut(r);
		r->writer.at = NULL;
		place = direct_take(r, &direct.words, DIRECT_PAGE_BYTES, 128);
		if (place == FR_NONE)
		{
			direct_cut(r);
			return 0;
		}
		direct_frame_of(r);          /* (the rings may have been emptied for it) */
		xd_page(&r->writer, (uint32_t *)(direct.words.base + place), DIRECT_PAGE_BYTES / 4);
		r->piece = r->writer.at;
	}
	if (!r->open)
	{
		struct xd_target target;

		direct_target_of(r->target, r->level, &target);
		xd_begin(&r->writer, &target);
		r->open = 1;
		r->began = 1;
	}
	return 1;
}

/* ---- the recorder: a draw */

/* a shader's own constants, set when it comes into use. 1: some lie in the first `game` registers, the game's: those are
   to be given again after it */
static int direct_literals(struct xenon_gpu_recorder *r, const struct shader *shader, unsigned int base, unsigned int game)
{
	unsigned int index;
	int among = 0;

	for (index = 0; index < shader->literal_count && index < MAXIMUM_LITERALS; index++)
	{
		const unsigned char *literal = shader->literals + index * 20;   /* (the file is in this processor's byte order) */
		unsigned int reg = be32(literal);

		if (reg >= 256 || (!base && reg < XD_HOME_GROUPS * 4u))
		{
			/* (a vertex shader's among the 192 the game keeps itself: none has any, all 3,755 looked at 2026-12-21) */
			static int said;

			if (!said++)
				printf("xgpu: shader %08x has a constant of its own at register %u: left out\n", (unsigned int)shader->hash, reg);
			continue;
		}
		among |= reg < game;
		xd_constant(&r->writer, base + reg, literal + 4);
	}
	return among;
}

/* the texture at a stage, handed to the writer when it is another than the last draw's: draw_emit's six words, made
   again only when something they come from changed */
static void direct_fetch(struct xenon_gpu_recorder *r, const struct xenon_gpu_draw *draw, unsigned int stage)
{
	const int handle = draw->textures[stage] >= 1 && draw->textures[stage] <= (int)texture_count ? draw->textures[stage] : 0;
	const uint32_t how = (uint32_t)draw->address_u[stage] | ((uint32_t)draw->address_v[stage] << 8) |
		((uint32_t)draw->filter[stage] << 16) | ((uint32_t)draw->stage_levels[stage] << 24);
	const uint32_t serial = __atomic_load_n(&direct.texture_serial, __ATOMIC_ACQUIRE);
	struct direct_words *made;
	uint32_t *words;
	const struct native_texture *native;
	const struct XenosSurface *surface;

	if (r->stage[stage].handle == handle && r->stage[stage].how == how && r->stage[stage].serial == serial)
		return;
	r->stage[stage].handle = handle;
	r->stage[stage].how = how;
	r->stage[stage].serial = serial;
	made = &r->made[((uint32_t)handle ^ (how * 37u >> 8)) & 255u];
	words = made->words;
	if (made->handle == handle && made->how == how && made->serial == serial && handle)
	{
		xd_texture(&r->writer, stage, words);
		return;
	}
	made->handle = handle;
	made->how = how;
	made->serial = serial;
	memset(words, 0, 24);
	native = handle ? natives[handle - 1] : NULL;
	surface = handle ? textures[handle - 1] : NULL;
	if (native && native->depth)
	{
		unsigned int filter = STAGE_SMOOTH(draw, stage);

		words[0] = 2u | ((uint32_t)draw->address_u[stage] << 10) | ((uint32_t)draw->address_v[stage] << 13) |
			((uint32_t)draw->address_u[stage] << 16) | ((native->layout.pitch_texels / 32) << 22);
		words[1] = native->layout.format | (native->layout.endian << 6) | (chip_address(native->base) & 0xFFFFF000u);
		words[2] = (native->layout.width - 1) | ((native->layout.height - 1) << 11) | ((native->depth - 1) << 22);
		words[3] = (native->layout.swizzle << 1) | (filter << 19) | (filter << 21) | (2u << 23);
		words[5] = 2u << 9;
	}
	else if (native)
	{
		struct xtexture seen = native->layout;
		const int cube = native->layout.faces == 6;

		if (native->target && draw->stage_levels[stage] && draw->stage_levels[stage] < seen.levels)
			seen.levels = draw->stage_levels[stage];
		xtexture_describe(&seen, chip_address(native->base), chip_address(native->mips),
			cube ? 2u : draw->address_u[stage], cube ? 2u : draw->address_v[stage], STAGE_SMOOTH(draw, stage), words);
		words[4] |= stage_level_bias(draw, stage);
	}
	else if (surface)
	{
		const int cube = texture_is_cube[handle - 1];

		TEXTURE_FETCH(words, surface->ptr, surface->width - 1, surface->height - 1, surface->wpitch, surface->tiled,
			surface->format, surface->ptr_mip, 2, STAGE_SMOOTH(draw, stage), cube ? XE_TEXADDR_CLAMP : draw->address_u[stage],
			cube ? XE_TEXADDR_CLAMP : draw->address_v[stage]);
		if (cube)
			words[5] |= 0x600;
	}
	xd_texture(&r->writer, stage, words);
}

static uint32_t own_form(struct shader *shader, const struct xvp_layout *layout);   /* xgpu_own_vertices.inl */

/* how the draw's vertices lie, if they are the game's own */
static inline const struct xvp_layout *own_of(const struct xenon_gpu_draw *draw)
{
	return draw->vertices_kept == 2 ? draw->own_layout : NULL;
}

/* HALO_XENON_SMOKE_DEPTH, for a test: 0, as before; 2, as before in one picture of SMOKE_TURN, for a world that stands still
   (a test finds that picture if a point of it is another) */
#define SMOKE_TURN 240u
static int smoke_tests_depth(void)
{
	static int on = -1;

	if (__builtin_expect(on < 0, 0))
	{
		const char *setting = getenv("HALO_XENON_SMOKE_DEPTH");

		on = setting && (setting[0] == '0' || setting[0] == '2') ? setting[0] - '0' : 1;
		if (on != 1)
			printf("xgpu: PLANTED: smoke gives a depth for every pixel, as until halo_dd93%s (HALO_XENON_SMOKE_DEPTH=%d)\n",
				on ? ", in one picture of 240" : "", on);
	}
	return depth_read_own && (on == 1 || (on == 2 && direct.frame % SMOKE_TURN));
}

/* whether a draw whose pixel shader sets a depth may take its twin (TESTED_MIX in xgpu.c): the chip's own test asks "as near or nearer",
   nothing of it is written, and the stencil is only looked at */
static int direct_may_test(const struct xenon_gpu_draw *draw)
{
	return !draw->target && draw->depth_test && !draw->depth_write && draw->depth_function == XE_CMP_GREATEREQUAL &&
		(xe->clear_stencil_z >> 8) < 0x800000 && !(draw->stencil && (draw->stencil_fail | draw->stencil_depth_fail | draw->stencil_pass)) &&
		smoke_tests_depth();
}

/* the two shaders of a draw, when they are not the last one's */
static void direct_program(struct xenon_gpu_recorder *r, const struct xenon_gpu_draw *draw)
{
	const struct xvp_layout *const layout = own_of(draw);
	struct shader *vertex, *pixel;
	uint32_t form;

	draw_shaders(draw, &vertex, &pixel);
	r->tested = pixel->tested != 0;
	if (__builtin_expect(r->tested, 0) && direct_may_test(draw))
		pixel = &shaders[pixel->tested - 1];
	if (r->taken && vertex == r->vertex && pixel == r->pixel && layout == r->own)
		return;
	form = layout ? own_form(vertex, layout) : 0;
	if (layout && !form)
	{
		static int said;

		if (said++ < 5)
			printf("xgpu: FAULT: vertex shader %08x (%x) has no form for the game's own vertices: the draw reads them as converted ones\n",
				(unsigned int)vertex->hash, (unsigned int)vertex->handed);
	}
	r->own = layout;
	if (vertex != r->vertex)
		direct_literals(r, vertex, 0, 0);
	/* (the pixel shader's own lie past the game's 33, or among them: then the game's are owed to the next) */
	r->program.pixel_address = pixel->loaded->shader_phys[0];
	r->program.pixel_words = pixel->loaded->shader_phys_size;
	r->program.vertex_address = form ? form : vertex->loaded->shader_phys[0];
	r->program.vertex_words = vertex->loaded->shader_phys_size;
	r->program.control = pixel->loaded->program_control | vertex->loaded->program_control;
	r->program.misc = pixel->loaded->context_misc | vertex->loaded->context_misc;
	r->vertex = vertex;
	r->pixel = pixel;
	r->behind |= XD_SAME_PROGRAM;
}

/* everything of the draw but its vertices and indices, taken into the writer. Only what changed since the last draw is
   looked at; that holds for a draw that is left out afterwards too */
static void direct_take_state(struct xenon_gpu_recorder *r, const struct xenon_gpu_draw *draw)
{
	struct emitter recorder = { &device, NULL, &r->hiz_live, &r->screen_copy_stale, &statistics, &draw_ticks, 0 };
	struct xd_writer *w = &r->writer;
	const unsigned int same = r->taken ? draw->same : 0;
	const struct shader *pixel_before = r->taken ? r->pixel : NULL;
	unsigned int stage;

	if (!(same & XENON_GPU_SAME_SHADERS) || own_of(draw) != r->own || (r->tested && (!(same & XENON_GPU_SAME_STATE) || draw->target != r->state_target)))
		direct_program(r, draw);
	/* the constants: the game's 192 from where it keeps them, the five after them, the pixel shader's */
	xd_home(w, draw->constants);
	if (draw->constants_new)
	{
		xd_home_new(w, draw->constants_new[0], draw->constants_new[1]);
		draw->constants_new[0] = draw->constants_new[1] = 0;
	}
	else
		xd_home_new(w, ~0u, ~0u);
	if (draw->constants_extra && !(same & XENON_GPU_SAME_EXTRA))
		xd_constants(w, 192, draw->constants_extra, XENON_GPU_VERTEX_CONSTANTS - 192);
	if (!(same & XENON_GPU_SAME_PIXEL_CONSTANTS) || r->pixel_constants_owed || r->pixel != pixel_before)
	{
		const unsigned int count = draw->pixel_constant_count ? draw->pixel_constant_count : XENON_GPU_PIXEL_CONSTANTS;
		/* (the plain shader takes none, xgpu_state.inl draw_constants: they are owed to the next) */
		const int give = r->pixel != plain && draw->pixel_constants;

		if (give && (!(same & XENON_GPU_SAME_PIXEL_CONSTANTS) || r->pixel_constants_owed || count > XENON_GPU_PIXEL_CONSTANTS))
		{
			xd_constants(w, 256, draw->pixel_constants, count);
			r->pixel_constants_owed = 0;
		}
		else if (!give && !(same & XENON_GPU_SAME_PIXEL_CONSTANTS))
			r->pixel_constants_owed = 1;
		if (direct_literals(r, r->pixel, 256, XENON_GPU_PIXEL_CONSTANTS))
			r->pixel_constants_owed = 1;
	}
	for (stage = 0; stage < XD_STAGES; stage++)
		direct_fetch(r, draw, stage);
	/* the control words: also when the coarse depth test ends, or the picture drawn into has another depth buffer */
	if (!(same & XENON_GPU_SAME_STATE) || draw->target != r->state_target || r->hiz_live != r->state_hiz_live ||
		r->pixel != pixel_before)
	{
		xd_state_of(&r->state, draw, !draw->target || target_has_depth(draw->target), hiz_for_draw(&recorder, draw, r->pixel));
		/* (the shader tests: the chip lets every pixel through, near and far) */
		if (r->pixel->reads_depth)
		{
			r->state.control[0] |= 7u << 4;
			r->state.control[3] = 0;
		}
		r->state_target = draw->target;
		r->state_hiz_live = r->hiz_live;
		r->behind |= XD_SAME_CONTROL;
	}
	else
		xd_count_of(&r->state, draw);
	r->taken = 1;
}

static void direct_draw(struct xenon_gpu_recorder *r, const struct xenon_gpu_draw *draw)
{
	struct xd_writer *w = &r->writer;
	struct xd_state *s = &r->state;
	const struct shader *const pixel_before = r->taken ? r->pixel : NULL;
	const uint32_t *from;

	if (state <= 0 || draw->shader < 1 || draw->shader > (int)shader_count)
		return;
	direct_take_state(r, draw);
	/* what the hand-off has to do before this draw */
	if (draw->copy_screen && screen_copy_handle && r->screen_copy_stale)
	{
		direct_cut(r);
		direct_item(r, DIRECT_COPY, 0);
		r->screen_copy_stale = 0;
		r->target = 0;
		r->level = 0;
	}
	if (r->pixel->reads_depth && !r->depth_given)
	{
		direct_cut(r);
		direct_item(r, DIRECT_DEPTH, 0);
		r->depth_given = 1;
		/* (a copy leaves the screen as what is drawn into) */
		r->target = 0;
		r->level = 0;
	}
	if (draw->target != r->target || (draw->target && draw->target_level != r->level))
	{
		struct direct_item *item;

		direct_cut(r);
		item = direct_item(r, DIRECT_TARGET, 0);
		if (item)
		{
			item->target = draw->target;
			item->level = draw->target_level;
		}
		r->target = draw->target;
		r->level = draw->target_level;
	}
	if (__builtin_expect(xenon_gpu_pass_times() == 3, 0) && r->pixel != pixel_before)
		direct_pass_program(r);
	from = r->open && r->frame == direct.frame && xd_room(w) ? w->at : NULL;
	if (!direct_ready(r))
		return;
	if (!from)
		from = r->piece;             /* (a page or a cut has begun with this draw) */
	s->program = &r->program;
	if (r->own)
	{
		s->vertices = draw->own_vertices[0];
		s->vertex_words = draw->vertex_count * r->own->stride[0] / 4u;
		s->second = draw->own_vertices[1];
		s->second_words = draw->vertex_count * r->own->stride[1] / 4u;
	}
	else
	{
		s->vertices = draw->vertices_kept ? kept_piece(draw->vertex_offset)->phys_base + draw->vertex_offset % KEPT_PIECE_BYTES : direct.data.physical + draw->vertex_offset;
		s->vertex_words = draw->vertex_count * r->vertex->stride / 4u;
		s->second = s->second_words = 0;
	}
	s->indices = draw->index_count ? direct.data.physical + draw->first_index * 2u : 0;
	s->window_from = draw->scissor_from;
	s->window_to = draw->target ? 0 : draw->scissor_to;
	s->farthest = draw->behind;
	xd_draw(w, s, ~r->behind);
	r->behind = 0;
	r->draws++;
	r->vertices += draw->vertex_count;
	if (draw->depth_write || draw->stencil)
		r->writes_depth = 1;
	if (draw->depth_write && !draw->target)
	{
		r->changes_depth = 1;
		r->depth_given = 0;
	}
	if (!draw->target)
		r->draws_screen = r->screen_copy_stale = 1;
}

/* xenon_gpu_draw: a draw, or one of the orders that used to travel as one (end_frame: 1 a frame's end, 2 a picture
   filled with one colour, 3 a clear in the middle of a frame, from a recorder; 4 a copy of depth, from the hand-off's
   own visibility tests, which has no recorder) */
static void direct_other(struct xenon_gpu_recorder *r, const struct xenon_gpu_draw *draw)
{
	struct direct_item *item;

	switch (draw->end_frame)
	{
	case 0:
		direct_draw(r, draw);
		break;
	case 2:
		direct_cut(r);
		item = direct_item(r, DIRECT_FILL, 0);
		if (item)
		{
			item->target = draw->target;
			item->color = draw->first_index;
		}
		r->target = draw->target;
		r->level = 0;
		break;
	case 3:
		direct_cut(r);
		item = direct_item(r, DIRECT_CLEAR_WITHIN, 0);
		if (item)
		{
			item->alpha = !draw->keep_alpha;
			item->depth = draw->depth_write;
			item->keep_color = draw->keep_color;
			item->color = draw->blend_color;
			item->from = draw->scissor_from;
			item->to = draw->scissor_to;
		}
		/* (depth goes away from the viewer: the coarse depth test is off for the rest of the frame, clear_within) */
		if (draw->depth_write)
			r->hiz_live = 0;
		r->target = 0;
		r->level = 0;
		break;
	case 4:
		depth_copy_make((int)draw->first_index, draw->scissor_from, draw->scissor_to);
		break;
	default:
		break;
	}
}

/* the screen so far, for the next frame to read */
int xenon_gpu_screen_keep(struct xenon_gpu_recorder *r)
{
	if (!direct_on || state <= 0 || !screen_copy_handle)
		return 0;
	direct_cut(r);
	direct_item(r, DIRECT_KEEP, 0);
	/* (the copy leaves the screen as what is drawn into; and it is this frame's: the next one's screen is cleared) */
	r->target = 0;
	r->level = 0;
	r->screen_copy_stale = 1;
	return 1;
}

/* the colour the screen is cleared to at this frame's end */
void xenon_gpu_clear_color(struct xenon_gpu_recorder *r, unsigned int argb)
{
	struct direct_item *item;

	if (!direct_on)
	{
		clear_color = red_low(argb);
		return;
	}
	item = direct_item(r, DIRECT_CLEAR_COLOR, 0);
	if (item)
		item->color = red_low(argb);
}

/* a piece's lines, claimed before it is written (fr_lines). A piece over a quarter of the second-level cache is left to
   be read: its first lines would be pushed out again before they are written */
#define DIRECT_CLAIM_BYTES (256u << 10)
static inline void direct_claim(uint32_t place, uint32_t bytes)
{
	uint32_t line, end;

	if (bytes > DIRECT_CLAIM_BYTES)
		return;
	for (fr_lines(place, bytes, &line, &end); line < end; line += FR_LINE)
		__asm__ volatile("dcbz 0,%0" : : "r"(direct.data.base + line) : "memory");
}

/* room for a draw's vertices or indices, on 16 bytes: from the recorder's own piece of the ring, or, for much, from the
   ring itself */
static uint32_t direct_space(struct xenon_gpu_recorder *r, uint32_t bytes)
{
	uint32_t place;

	bytes = (bytes + 15u) & ~15u;
	direct_frame_of(r);
	if (bytes > DIRECT_SPACE_BYTES / 4u)
	{
		/* (whole lines, so that no other recorder's bytes share the last one) */
		if (r->whole_count == DIRECT_WHOLE)
			direct_space_to_memory(r, 1);
		place = direct_take(r, &direct.data, (bytes + 127u) & ~127u, 128);
		if (place == FR_NONE)
			return place;
		direct_frame_of(r);          /* (the rings may have been emptied for it) */
		r->whole[r->whole_count].place = place;
		r->whole[r->whole_count++].bytes = bytes;
	}
	else
	{
		if (r->space + bytes > r->space_end)
		{
			direct_space_to_memory(r, r->whole_count ? 1 : 0);
			place = direct_take(r, &direct.data, DIRECT_SPACE_BYTES, 128);
			if (place == FR_NONE)
			{
				r->space = r->space_end = r->space_from = 0;
				return place;
			}
			direct_frame_of(r);
			r->space = r->space_from = place;
			r->space_end = place + DIRECT_SPACE_BYTES;
		}
		place = r->space;
		r->space += bytes;
	}
	direct_claim(place, bytes);
	return place;
}

/* the frame ends (the game's thread, no part out): its last cut goes to the hand-off. The frame's number, for its present */
unsigned int xenon_gpu_frame_recorded(void)
{
	struct xenon_gpu_recorder *r = direct.recorders[0];
	uint32_t frame;

	direct_cut(r);
	direct_space_to_memory(r, 0);
	__asm__ volatile("sync");
	/* (what is left of this thread's open page and piece goes back when nothing was taken after them; every recorder's is
	given up here, `frame` says so) */
	if (r->frame == direct.frame)
	{
		if (r->writer.at)
			fr_trim(&direct.words, (uint32_t)((unsigned char *)r->writer.page - direct.words.base), DIRECT_PAGE_BYTES,
				(uint32_t)((unsigned char *)r->writer.at - (unsigned char *)r->writer.page));
		if (r->space_end)
			fr_trim(&direct.data, r->space_end - DIRECT_SPACE_BYTES, DIRECT_SPACE_BYTES, DIRECT_SPACE_BYTES - (r->space_end - r->space));
	}
	direct.frame++;
	frame = fr_frame_end(&direct.words);
	fr_frame_end(&direct.data);
	r->target = 0;
	r->level = 0;
	r->depth_given = 0;
	/* (the hand-off's present clears depth and sets the coarse depth test up: xgpu_hiz.inl, hiz_frame) */
	r->hiz_live = hiz_wanted > 0 && !small;
	direct_look();
	return frame;
}

/* every 600 frames (the game's thread, no part out): what the recorders did (question 3) */
void xenon_gpu_direct_say(void)
{
	struct xd_counts c;
	unsigned long cuts = 0, targets = 0, copies = 0, clears = 0, waits = 0, wait_ticks = 0, dropped = 0;
	unsigned int one;
	double draws;

	memset(&c, 0, sizeof(c));
	for (one = 0; one < direct.recorder_count; one++)
	{
		struct xenon_gpu_recorder *r = direct.recorders[one];
		const struct xd_counts *w = &r->writer.counts;

		c.draws += w->draws;
		c.control += w->control;
		c.program += w->program;
		c.constant += w->constant;
		c.fetch += w->fetch;
		c.draw += w->draw;
		cuts += r->counts.cuts;
		targets += r->counts.by[DIRECT_TARGET];
		copies += r->counts.by[DIRECT_COPY] + r->counts.by[DIRECT_KEEP];
		clears += r->counts.by[DIRECT_CLEAR_WITHIN] + r->counts.by[DIRECT_FILL];
		waits += r->counts.waits;
		wait_ticks += r->counts.wait_ticks;
		dropped += r->counts.dropped;
		memset(&r->writer.counts, 0, sizeof(r->writer.counts));
		memset(&r->counts, 0, sizeof(r->counts));
	}
	draws = c.draws ? (double)c.draws : 1.0;
	printf("xgpu: direct: %lu draws, %lu cuts (target %lu, screen copy %lu, clear %lu); words a draw %.1f: control %.1f, shaders "
		"%.1f, constants %.1f, fetch %.1f, draw %.1f\n", c.draws, cuts, targets, copies, clears,
		(double)(c.control + c.program + c.constant + c.fetch + c.draw) / draws, (double)c.control / draws,
		(double)c.program / draws, (double)c.constant / draws, (double)c.fetch / draws, (double)c.draw / draws);
	printf("xgpu: direct: rings, most in use: commands %u KB of %u, vertices and indices %u KB of %u; waited for the GPU %lu "
		"times, %lu us, and %lu times, %lu us, before a picture's parts; %lu frames drawn in parts; %lu draws left out; %lu textures "
		"given new memory; all forgotten %lu; the short lock waited for %lu times; when a picture's parts were to be given out there were in use, at the most, %u KB of "
		"commands and %u KB of vertices and indices; %lu pictures left to one thread after one that found no room\n",
		(unsigned int)direct.words.most >> 10, DIRECT_WORD_BYTES >> 10, (unsigned int)direct.data.most >> 10, (unsigned int)direct.data.size >> 10,
		waits, wait_ticks * 1000ul / 49875ul, direct.counts.room_waits, direct.counts.room_ticks / 50ul, direct.counts.drains, dropped,
		direct.counts.renewed, direct.counts.ranges_full,
		direct.counts.lock_waits, (unsigned int)direct.before_parts.words >> 10, (unsigned int)direct.before_parts.data >> 10, direct.counts.alone);
	printf("xgpu: direct: the GPU's own ring: at most %u words in one frame, of %u; full %lu times, the GPU waited for in the "
		"middle of a frame\n", direct.counts.ring_most, DIRECT_RING_MOST, direct.counts.ring_waits);
	/* (the hand-off's counts, read as they are) */
	printf("xgpu: direct: the level's depth given to smoke %lu times, copied for it alone %lu times\n", depth_read_given, depth_read_made);
	depth_read_given = depth_read_made = 0;
	memset(&direct.counts, 0, sizeof(direct.counts));
}

/* ---- the hand-off (the drawing layer's thread) */

static void direct_ring_put(uint32_t word)
{
	*(volatile uint32_t *)((volatile char *)xe->rb_primary + xe->rb_primary_wptr * 4) = word;
	if (++xe->rb_primary_wptr == 0x8000 / 4)   /* (xe.c, RINGBUFFER_PRIMARY_SIZE) */
		xe->rb_primary_wptr = 0;
	direct_ring_words++;
}

/* The GPU is told how far its ring is written.
   THE FREEZE (halo_dd88, halo_dd91, once each in 12 hours of play). A line sent to memory (dcbst, then sync) is on its way in order,
   but not there yet: the GPU is also the memory's controller, and under heavy storing the line waits in its queue, while the word that tells the
   GPU of it takes another road and is quicker. A GPU that has run dry pounces on the new words and reads what stood there a lap of
   the ring ago. In the middle of an order it loses its place and stands still for good (status 80050110); nothing but the power
   switch brings it back. Shown, where the GPU itself is the witness.
   So, since 2026-12-22:
     - the GPU takes the word only TELL_DELAY of its clocks after it was told (its own register for just this, CP_RB_WPTR_DELAY;
       libxenon sets 16 clocks, 32 ns). HALO_XENON_TELL_DELAY=<clocks>, for a test: 16 as it was
     - the ring is told of in whole blocks of RING_BLOCK words, filled up with words that say nothing: should a block ever be an old one after
       all, it holds whole orders, and the GPU leaves one out instead of losing its place. HALO_XENON_RING_BLOCK=1, for a test: any
       word, as it was
   HALO_XENON_TELL_EACH=1, for a test: told after every order, not only at a stretch's end, so that what is rare is not */
#define RING_BLOCK 32u                     /* (a line of the processor's cache: none is written again once the GPU was told of it) */
#define RING_NOTHING 0x80000000u

/* (start(), once libxenon has set the GPU up: its own tellings are covered as well) */
#define TELL_DELAY 2048u                   /* clocks of 2 ns */
static void tell_delay_start(void)
{
	const char *setting = getenv("HALO_XENON_TELL_DELAY");
	const uint32_t clocks = setting ? (uint32_t)atoi(setting) & 0xFFFFFu : TELL_DELAY;

	xe->regs[0x0718 / 4] = clocks;
	printf("xgpu: %sthe GPU takes a new end of its ring %u clocks after it was told (HALO_XENON_TELL_DELAY); libxenon's 16 were too few for "
		"words still on their way to memory\n", clocks == TELL_DELAY ? "" : "PLANTED: ", (unsigned int)clocks);
}

/* nothing: this many words that say nothing first (libxenon's 32: no order of ours is among the last the GPU has) */
static void direct_tell(unsigned int nothing)
{
	static uint32_t told;                  /* up to where in the ring, the last time */
	const uint32_t block = RING_BLOCK;
	uint32_t at, end;

	while (nothing--)
		direct_ring_put(RING_NOTHING);
	while (xe->rb_primary_wptr & (block - 1u))
		direct_ring_put(RING_NOTHING);
	end = (xe->rb_primary_wptr + 31u) & ~31u & (RING_WORDS - 1u);
	for (at = told & ~31u; at != end; at = (at + 32u) & (RING_WORDS - 1u))
		__asm__ volatile("dcbst 0, %0" : : "r"((char *)(uintptr_t)xe->rb_primary + at * 4u));
	__asm__ volatile("sync");
	xe->regs[0x0714 / 4] = xe->rb_primary_wptr;
	/* (out of this hardware thread before the list is given back: another one's telling must not overtake it. A release's lwsync does not hold
	a store to a register) */
	__asm__ volatile("sync");
	told = xe->rb_primary_wptr;
}

/* an order is in the ring, whole */
static void direct_order_done(void)
{
}

/* what libxenon's own drawing has written since, into the GPU's ring (its Xe_pRBKick without telling the GPU yet) */
static void direct_kick_pending(void)
{
	if (xe->rb_secondary_wptr == xe->last_wptr)
		return;
	Xe_pRBKickSegment(xe, xe->last_wptr, xe->rb_secondary_wptr - xe->last_wptr);
	xe->rb_secondary_wptr += (-xe->rb_secondary_wptr) & 0x1F;
	if (xe->rb_secondary_wptr > (0x400000 - 0x200000) / 4)   /* (xe.c, the ring's size less its guard) */
		xe->rb_secondary_wptr = 0;
	xe->last_wptr = xe->rb_secondary_wptr;
	direct_ring_words += 14;
	direct_order_done();
}

/* all of libxenon's own drawing so far to the GPU, in place of its Xe_Execute */
static void gpu_execute(void)
{
	if (!direct_on)
	{
		Xe_Execute(xe);
		return;
	}
	Xe_pBlockUntilIdle(xe);
	direct_kick_pending();
	direct_tell(32);
}

/* room for this many more words in the GPU's ring */
static void direct_ring_room(uint32_t words)
{
	if (direct_ring_words > direct.counts.ring_most)
		direct.counts.ring_most = direct_ring_words;
	if (direct_ring_words + words <= DIRECT_RING_MOST)
		return;
	gpu_sync_us();
	direct_ring_words = 0;
	direct.counts.ring_waits++;
}

/* the GPU is to forget what it has read of this memory. In whole pages of 4 KB: told of less, its vertex cache keeps some of it
   (measured by the makers of xsdk, its docs/HARDWARE.md, "small vertex invalidates don't take"; libxenon's own calls all add a
   page). Until 2026-12-22 a range that began in the middle of a page ended up to 4 KB too early, one time in four, and what lies
   at the end is the newest: with the GPU at work on a picture that is still being recorded (since halo_dd54) a draw could get
   the corners that lay there before. halo_dd91 tore a triangle of The Maw's sky for one picture in 4,426.
   textures: these may lie there too, and are forgotten by their own cache as well (libxenon's call empties only the vertices'; the
   same day). 11 words in the GPU's ring */
#define FORGET_VERTICES 0x01000000u
#define FORGET_TEXTURES 0x02000000u
static void direct_forget(uint32_t at, uint32_t bytes, int textures)
{
	const int whole = direct_whole_pages();
	const uint32_t first = whole ? at & ~4095u : at;
	const uint32_t size = whole ? ((at + bytes + 4095u) & ~4095u) - first : (bytes + 0x1FFFu) & ~0x1FFFu;

	direct_ring_put(0x00000A31u);    /* COHER_STATUS_HOST: which caches; then the size and the beginning */
	direct_ring_put(FORGET_VERTICES | (textures && whole ? FORGET_TEXTURES : 0));
	direct_ring_put(0x00010A2Fu);
	direct_ring_put(size);
	direct_ring_put(first);
	direct_ring_put(0xC0043C00u);    /* WAIT_REG_MEM: until its bit 31 is 0 */
	direct_ring_put(3u);
	direct_ring_put(0x0A31u);
	direct_ring_put(0);
	direct_ring_put(0x80000000u);
	direct_ring_put(8u);
	direct_order_done();
}

/* a stretch of a frame's list begins: a front of it, or the rest. What the GPU must forget before its first command: what
   was changed since the last time, and the vertices and indices of the whole frame so far. All of them each time: until
   2026-12-22 a recorder wrote on into a piece of the ring after its first draws were drawn, and the line where they met was one
   the GPU had read; now each cut's begin on a line (direct_cut), and this is the second safeguard.
   frame: the one that ends with this stretch, 0 when it goes on */
void xenon_gpu_list_begins(unsigned int frame)
{
	struct direct_span spans[DIRECT_RANGES + 2u];
	uint32_t from, to, bytes;
	unsigned int count = 0, index, ours;
	int all;

	if (!direct_on)
		return;
	to = frame ? fr_end_of(&direct.data, frame) : __atomic_load_n(&direct.data.head, __ATOMIC_RELAXED);
	from = direct_frame_from & (direct.data.size - 1u);
	bytes = to - direct_frame_from;
	/* (round the ring's end in two) */
	if (bytes > direct.data.size - from)
	{
		spans[count].at = direct.data.physical;
		spans[count++].count = (bytes - (direct.data.size - from) + 127u) & ~127u;
		bytes = direct.data.size - from;
	}
	if (bytes)
	{
		spans[count].at = direct.data.physical + (from & ~127u);
		spans[count++].count = (bytes + (from & 127u) + 127u) & ~127u;
	}
	ours = count;                    /* (the ring's own: no textures in there) */
	direct_enter();
	all = direct.all_changed;
	memcpy(spans + count, direct.ranges, direct.range_count * sizeof(struct direct_span));
	count += direct.range_count;
	direct.range_count = 0;
	direct.all_changed = 0;
	direct_leave();
	if (frame)
		direct_frame_from = to;
	if (!count && !all)
		return;
	direct_kick_pending();
	direct_ring_room((all ? 1u : count) * 11u);
	if (all)
		direct_forget(0, 0x20000000u - 0x2000u, 1);
	else
		for (index = 0; index < count; index++)
			direct_forget(spans[index].at, spans[index].count, index >= ours);
}

/* the stretch just done was the front of a frame still being recorded: the GPU starts on it now */
void xenon_gpu_list_started(void)
{
	if (!direct_on)
		return;
	direct_kick_pending();
	direct_tell(32);
	/* (the GPU's time on the frame counts from here, gaps while it waits for more of it included) */
	if (!direct_early)
		gpu_handed_at = mftb();
	direct_early = 1;
}

/* the level's depth, for the shaders that read it (TESTED_MIX in xgpu.c): copied unless there is a copy of it as it is now, and given
   to the chip as its texture DEPTH_SLOT. (No other order's words come between this and the draws: direct_item) */
static void depth_read_ready(void)
{
	static const struct xtexture form = { .format = 6, .endian = 2, .swizzle = 0x688, .width = 1280, .height = 720, .pitch_texels = 1280,
		.tiled = 1, .levels = 1, .faces = 1 };   /* (four bytes, the lowest first: the stencil, then the depth's three) */
	uint32_t words[6];
	unsigned int i;

	target_switch(0, 0);
	if (depth_read_stale)
	{
		depth_copy_into(depth_read_own, 0, 0);
		depth_read_made++;
	}
	depth_read_given++;
	xtexture_describe(&form, depth_read_at, 0, 2, 2, 0, words);
	direct_kick_pending();
	direct_ring_room(16);
	/* (a texture's words begin on 16 bytes, and the chip forgets the textures' words it holds: xgpu_direct.h) */
	while ((xe->rb_primary_wptr & 3u) != 3u)
		direct_ring_put(RING_NOTHING);
	direct_ring_put(5u << 16 | (0x4800u + DEPTH_SLOT * 6u));
	for (i = 0; i < 6; i++)
		direct_ring_put(words[i]);
	direct_ring_put(2u << 16 | 0x5000u);
	direct_ring_put(0);
	direct_ring_put(0x00025000u);
	direct_ring_put(0);
	direct_order_done();
}

static void direct_pieces(const struct direct_item *item)
{
	const struct direct_span *span = item->pages;
	unsigned int index;

	direct_kick_pending();
	direct_ring_room(item->page_count * 14u);
	for (index = 0; index < item->page_count; index++)
	{
		/* (the GPU forgets what it has read of that memory, as in libxenon's own ring: 11 of the 14 words. Left out, 2026-12-24, the pictures were the same and neither the chip nor a late picture gained by it) */
		Xe_pInvalidateGpuCache_Primary(xe, (int)span[index].at, (int)(span[index].count * 4u + 0x1000u));
		direct_ring_words += 11u;
		direct_ring_put(0xC0013F00u);
		direct_ring_put(span[index].at);
		direct_ring_put(span[index].count);
		direct_order_done();
	}
	statistics.draws += item->draws;
	statistics.vertices += item->vertices;
	if (item->writes_depth)
		visibility_copy_stale = 1;
	if (item->changes_depth)
		depth_read_stale = 1;
	if (item->draws_screen)
		screen_copy_stale = 1;
}

/* one of the recorder's items, in the frame's order */
void xenon_gpu_item_run(const void *payload)
{
	const struct direct_item *item = payload;

	switch (item->kind)
	{
	case DIRECT_PIECES:
		direct_pieces(item);
		break;
	case DIRECT_TARGET:
		target_switch(item->target, item->level);
		break;
	case DIRECT_COPY:
		screen_copy_make();
		break;
	case DIRECT_KEEP:
		/* (made whatever was copied before; and a later draw that asks for the screen as it is gets a new one) */
		screen_copy_stale = 1;
		screen_copy_make();
		screen_copy_stale = 1;
		break;
	case DIRECT_CLEAR_COLOR:
		clear_color = item->color;
		break;
	case DIRECT_CLEAR_WITHIN:
	{
		struct xenon_gpu_draw clear;

		/* (a view that begins with the colour the last present left everywhere) */
		if (!item->keep_color && red_low(item->color) == xe->clear_color)
			break;
		memset(&clear, 0, sizeof(clear));
		clear.keep_color = item->keep_color;
		clear.keep_alpha = !item->alpha;
		clear.depth_write = item->depth != 0;
		clear.blend_color = item->color;
		clear.scissor_from = item->from;
		clear.scissor_to = item->to;
		target_switch(0, 0);
		Xe_InvalidateState(xe);
		clear_within(&clear);
		if (item->depth)
			visibility_copy_stale = depth_read_stale = 1;
		break;
	}
	case DIRECT_SMOOTH:
		smooth_within(item->from, item->to);
		break;
	case DIRECT_FILL:
		target_switch(0, 0);
		target_switch(item->target, 0);
		target_fill(item->color);
		break;
	case DIRECT_PASS:
		pass_mark(item->name);
		break;
	case DIRECT_DEPTH:
		depth_read_ready();
		break;
	case DIRECT_KINDS:
		break;
	case DIRECT_DRAIN:
		direct_kick_pending();
		gpu_finish_frame();
		gpu_sync_us();
		direct_ring_words = 0;
		break;
	}
}

/* a present begins: what is recorded starts on the GPU now, while the frame before may still be waited for */
static void direct_present_begin(void)
{
	target_switch(0, 0);
	direct_kick_pending();
	pass_mark(PASS_WAITS);
	direct_tell(32);
	if (!direct_early)
		gpu_handed_at = mftb();
	direct_early = 0;
	depth_read_stale = 1;            /* (the present clears it) */
	Xe_InvalidateState(xe);
}

/* (a present) whether nothing was left out of the picture for want of room. One that lacks something is not shown and the one
   before it stays on the screen: the first picture of a level, whose pieces have no lasting vertices yet, can need more than
   the room there is (b30, 16 MB, in every run until 2026-12-22). Not many in a row: a picture with a hole is better than a
   still one */
static int direct_picture_whole(void)
{
	static unsigned int unseen;

	if (!direct_present_number || direct_lacking[direct_present_number & 7u] != direct_present_number || unseen >= 8u)
	{
		unseen = 0;
		return 1;
	}
	unseen++;
	printf("xgpu: frame %u lacks something for want of room: it is not shown\n", (unsigned int)direct_present_number);
	return 0;
}

/* just before the frame's end mark goes to the GPU: the frame it stands for */
static void direct_present_mark(void)
{
	const uint32_t mark = (uint32_t)xe->frameidx;

	pass_frame_end();
	direct_marks[mark & 7].frame = direct_present_number;
	__sync_synchronize();
	direct_marks[mark & 7].mark = mark;
	__sync_synchronize();
	direct_ring_words = 0;
}

void xenon_gpu_present_number(unsigned int frame)
{
	direct_present_number = frame;
}
