/*
XENON_D3D_DIRECT.INL

Halo 360 FPS direct draws (2026-12-21): the game's draw calls are turned into the
GPU's commands by the thread that makes them, and handed to the GPU in order by another. Part of xenon_d3d.inl, which
includes it at its end.

Before (2026-12-01 to 2026-12-21) the game's thread wrote every call down with a copy of its state, and the hooks ran on
another hardware thread from that copy ("T1"). Now the hooks run at once, on the recorder; what they draw is written by
xbox360/graphics (xgpu_direct.inl) as command words. Nothing reads the game's memory after the call has returned.

The two threads:
  the recorder  makes the game's draw calls (the game's thread, or hardware thread 2 while it does a piece of the frame
                for it: xenon_split_draw.c). It fills the frame's list
  the hand-off  a thread of the game that nearly always waits (xenon_default_hook_thread), from its wait loop: it does the
                list's entries in order (xenon_list_take): finished commands to the GPU, another picture to draw into,
                clears, the visibility tests, the present. It is the only one that waits for the display

The frame's list is one of two, used in turn. The hand-off does a list's front while the recorder still fills it, as far as
it is finished, so that the GPU draws the frame's beginning while its end is recorded (since 2026-12-21); the rest, with the present, once the recorder has handed it over. xenon_list_gate.h has the
rules, and who may do what when: a list and what the hand-off hands back in it (the visibility tests' counts) belong to one
thread at a time, but for the entries still to be written, which are the recorder's.

The recorder waits for the list before the one it hands over (so it is at most one frame ahead of the present), and does
the list itself when nobody has started it. That wait has a limit (10 s, or the threads being told to stop): then the
frames recorded are dropped until the hand-off comes back. The hand-off reads only its list, xbox360/graphics's own memory
and the GPU: nothing of the game's, so a frame given up on endangers nothing.
*/

/* A list's room. An entry is 16 bytes and what goes with it: pieces of commands (about 100 bytes, 10 to 60 a frame),
visibility tests (the a10 hangar has about 1,100 a frame, two entries of 80 bytes each), the present. A list that fills is
handed over and the next goes on. (2 x 6 MB before, when it held the draws' states and vertices) */
#define XENON_LIST_BYTES (512u * 1024u)
enum { _xenon_entry_gpu = 1, _xenon_entry_visibility, _xenon_entry_visibility_end, _xenon_entry_present, _xenon_entry_part };
#include "xbox360/controllers/xenon_delay.h"
#include "xenon_list_gate.h"
#include "drawing/screen_notes.h"
struct xenon_entry_visibility
{
	struct list_entry entry;
	unsigned long slot;
	ULONGLONG number;
	struct xenon_visibility_test test;
};
struct xenon_entry_present
{
	struct list_entry entry;
	long frame, pace;
	unsigned int number;           /* xbox360/graphics's name for the frame (xenon_gpu_frame_recorded) */
	struct delay_stamp delay;      /* when the controller was read for the frame (xenon_delay.h) */
	const char *save;              /* the file its picture goes to, or NULL */
	int overlay;                   /* the numbers on the screen are to be shown: 0 not, 1 everywhere, 2 only while one plays (HALO_XENON_OVERLAY's numbers) */
	struct screen_notes screen;    /* what the picture shows, for the numbers to place themselves by */
};

static struct xenon_list
{
	unsigned char *base;
	unsigned int used;             /* the recorder's: bytes of entries */
	unsigned int ends;             /* the recorder's, when it hands it over: the frame it ends; 0: that one goes on */
	unsigned long long handed_at, done_at;   /* (the waits' numbers, xenon_waits.c) */
	/* written by the hand-off while it has the list; read by the recorder once it is back */
	int out_ready;
	unsigned long out_busy;        /* time base ticks spent on it */
	unsigned long fronts;          /* pieces of it done while it was being filled */
	unsigned long long began_at;   /* the first of them */
	struct xenon_outbox out;
	struct list_gate gate __attribute__((aligned(128)));   /* (a line of its own: both threads look at it all the time) */
} __attribute__((aligned(128))) xenon_lists[2];
static int xenon_fill;

/* ---------- parts of a frame

A part is a piece of the frame's drawing recorded by one thread beside others (game/source/drawing/draw_parts.c says what is a part and hands them out). Its entries go into pieces of memory of its own; the
frame's list has one entry for it (_xenon_entry_part), at the place the game's thread gives it, where the hand-off does the
part's entries, once the part is recorded. The game's thread hands a list over only when every part it has started is done
(draw_parts_finish).
The memory is used again three frames on: the hand-off is at most one frame behind.
(2026-12-23) A part's commands lie in xbox360/graphics's rings; its own list only says where: some hundred bytes. Its pieces were of 8 KB, one at
least for each part, so 32 parts filled a frame's memory, and the rest came from the heap, under its lock: 60 pieces a picture with four
players on one screen, 9 in Two Betrayals' fight. And with four players there were more parts than lists: 2,880 of them in the first ten
seconds of a match were recorded by the game's thread, where they stood */
#define XENON_PARTS 256
#define XENON_PIECE_BYTES 2048u
#define XENON_PARTS_BYTES (512u * 1024u)
struct xenon_piece
{
	struct xenon_piece *next;
	unsigned int used, room, spilled;      /* bytes of entries; spilled: from the heap, the frame's memory was used up */
	unsigned char entries[];
};
struct xenon_part
{
	struct xenon_piece *first, *last;
	struct xenon_gpu_part start;
	unsigned int done;                     /* not 0: recorded, nothing of it changes any more (xenon_list_gate.h) */
} __attribute__((aligned(128)));   /* (each written by the thread that records it, at the same time as its neighbours) */
struct xenon_entry_part
{
	struct list_entry entry;
	struct xenon_part *part;
};
static struct
{
	unsigned char *base;
	unsigned int used, count;              /* bytes given out (any recorder); parts (the game's thread) */
	struct xenon_part parts[XENON_PARTS];
} xenon_part_rooms[3];
static unsigned int xenon_part_room;     /* this frame's */
static RECORDER_LOCAL struct xenon_part *xenon_part_now;   /* the part this thread records; NULL: the frame's list */
int draw_parts_finish(void);             /* game/source/drawing/draw_parts.c: every part started is done */
int draw_parts_without_place(void);      /* and: one of them has no place in the picture yet */

static struct xenon_piece *xenon_piece_new(unsigned int bytes)
{
	const unsigned int room = bytes > XENON_PIECE_BYTES - (unsigned int)sizeof(struct xenon_piece) ? bytes :
		XENON_PIECE_BYTES - (unsigned int)sizeof(struct xenon_piece);
	const unsigned int whole = (room + (unsigned int)sizeof(struct xenon_piece) + 127u) & ~127u;
	const unsigned int at = __atomic_fetch_add(&xenon_part_rooms[xenon_part_room].used, whole, __ATOMIC_RELAXED);
	struct xenon_piece *piece = at + whole <= XENON_PARTS_BYTES ? (struct xenon_piece *)(xenon_part_rooms[xenon_part_room].base + at) :
		malloc(whole);

	if (!piece)
		return NULL;
	piece->next = NULL;
	piece->used = 0;
	piece->room = room;
	piece->spilled = at + whole > XENON_PARTS_BYTES;
	if (piece->spilled)
		__atomic_add_fetch(&xenon_part_counts.spilled, 1ul, __ATOMIC_RELAXED);
	return piece;
}

/* room for an entry in a part's own list; NULL: no memory (the entry is left out) */
static struct list_entry *xenon_part_entry(struct xenon_part *part, int kind, unsigned int bytes)
{
	struct xenon_piece *piece = part->last;
	struct list_entry *entry;

	if (!piece || piece->used + bytes > piece->room)
	{
		piece = xenon_piece_new(bytes);
		if (!piece)
			return NULL;
		if (part->last)
			part->last->next = piece;
		else
			part->first = piece;
		part->last = piece;
	}
	entry = (struct list_entry *)(piece->entries + piece->used);
	piece->used += bytes;
	entry->bytes = bytes;
	entry->kind = kind;
	return entry;
}

/* the frame's end: the next one's parts go into the memory of the frame before the last */
static void xenon_part_rooms_turn(void)
{
	unsigned int index;

	xenon_part_room = (xenon_part_room + 1) % 3;
	for (index = 0; index < xenon_part_rooms[xenon_part_room].count; index++)
	{
		struct xenon_piece *piece = xenon_part_rooms[xenon_part_room].parts[index].first, *next;

		for (; piece; piece = next)
		{
			next = piece->next;
			if (piece->spilled)
				free(piece);
		}
	}
	xenon_part_rooms[xenon_part_room].used = xenon_part_rooms[xenon_part_room].count = 0;
}

/* how long the recorder has waited for lists with the hand-off, in all: ticks of the time base (xenon_split_draw.c takes a
drawing job's waits out of its time with it) */
unsigned long xenon_batch_waited_ticks;
/* (the hand-off's: when it began the list it does; xbox360/graphics's early flip times the frame's path from it) */
volatile unsigned int xenon_batch_began_ticks;
extern volatile unsigned int xenon_gpu_kicked_frames;   /* xbox360/graphics/xgpu.c */
void xenon_present_gate_handed(unsigned int kicked, int frame_a_refresh);   /* xenon_present_wait.c */

/* the recorder's counts, logged every 300 frames */
static struct
{
	unsigned long long waited, busy;
	unsigned long waits, gave_up, dropped, done_here, full, tests_lost;
	unsigned long fronts, early;           /* pieces done before their list was handed over; the lists that had one, */
	unsigned long long early_ticks;        /* and how long before its hand-over the GPU got the first, in all */
} xenon_list_counts;

static inline unsigned long long xenon_list_clock(void)
{
	unsigned int upper, lower, again;

	do
	{
		__asm__ volatile("mftbu %0" : "=r"(upper));
		__asm__ volatile("mftbl %0" : "=r"(lower));
		__asm__ volatile("mftbu %0" : "=r"(again));
	}
	while (upper != again);
	return ((unsigned long long)upper << 32) | lower;
}

/* whether a frame's list is handed to another thread (HALO_XENON_HOOK_THREAD=<hardware thread, 1 to 5>; unset, the one
xenon_main.c gives; 0: the recorder does each list itself at the frame's end) */
static BOOL xenon_threaded(void)
{
	static int state = -1;

	if (state < 0)
	{
		const char *setting = getenv("HALO_XENON_HOOK_THREAD");
		extern int xenon_default_hook_thread(void);
		int number = setting ? atoi(setting) : xenon_default_hook_thread();

		state = number >= 1 && number <= 5;
		/* (the Mac's shader server is not asked while a game is played: a shader the file lacks is drawn plain, logged and
		saved to the drive) */
		platform_log("xenon: draws are written as the GPU's commands at once; hardware thread %d hands them to the GPU from its "
			"waits (HALO_XENON_HOOK_THREAD)", state ? number : 0);
	}
	return state > 0;
}

/* a list of which everything is done, to be filled anew. The hand-off may do its front meanwhile, when there is one (and not
in the check mode, which looks into what the game's thread has recorded) */
static void xenon_list_new(int list)
{
	xenon_lists[list].used = 0;
	list_begin(&xenon_lists[list].gate, xenon_threaded() && !xenon_checking());
}

/* the lists' memory, once, before the first call. FALSE: no memory (nothing is drawn) */
static BOOL xenon_lists_ready(void)
{
	static int state = -1;

	if (state < 0)
	{
		xenon_lists[0].base = malloc(XENON_LIST_BYTES);
		xenon_lists[1].base = malloc(XENON_LIST_BYTES);
		xenon_part_rooms[0].base = memalign(128, XENON_PARTS_BYTES);
		xenon_part_rooms[1].base = memalign(128, XENON_PARTS_BYTES);
		xenon_part_rooms[2].base = memalign(128, XENON_PARTS_BYTES);
		xenon_cv_main.gpu = xenon_gpu_recorder_first();
		state = xenon_lists[0].base && xenon_lists[1].base && xenon_part_rooms[0].base && xenon_part_rooms[1].base &&
			xenon_part_rooms[2].base && xenon_cv_main.gpu;
		/* (what the hand-off would otherwise make on first use, beside this thread: made now) */
		xenon_targets_wanted();
		xenon_visibility_on();
		if (!state)
			platform_log("xenon: no memory for the drawing's lists: nothing is drawn");
		else
			xenon_list_new(0);
	}
	return state > 0;
}

/* ---------- the hand-off */

static void xenon_list_present(const struct xenon_entry_present *p)
{
	/* (its own converter: the hooks' state is the recorder's) */
	xenon_gpu_overlay_screen(&p->screen, sizeof(p->screen));
	{
		extern void xenon_gpu_overlay_show(int shown);

		xenon_gpu_overlay_show(p->overlay);
	}
	xenon_visibility_seal((unsigned long)p->frame);
	xenon_delay_present(p->delay);
	xenon_gpu_present_number(p->number);
	xenon_gpu_present((int)p->pace, p->save);
	xenon_visibility_collect((unsigned long)p->frame);
}

static void xenon_entries_run(const unsigned char *base, unsigned int at, unsigned int to)
{
	while (at < to)
	{
		const struct list_entry *entry = (const struct list_entry *)(base + at);
		const struct xenon_entry_visibility *v = (const struct xenon_entry_visibility *)entry;
		const struct xenon_piece *piece;

		switch (entry->kind)
		{
		case _xenon_entry_gpu: xenon_gpu_item_run(entry + 1); break;
		case _xenon_entry_part:
			for (piece = ((const struct xenon_entry_part *)entry)->part->first; piece; piece = piece->next)
				xenon_entries_run(piece->entries, 0, piece->used);
			break;
		case _xenon_entry_visibility: xenon_visibility_put(&v->test, TRUE); break;
		case _xenon_entry_visibility_end: xenon_visibility_ended(v->slot, v->number); break;
		case _xenon_entry_present: xenon_list_present((const struct xenon_entry_present *)entry); break;
		default: break;
		}
		at += entry->bytes;
	}
}

/* a list to its end, from where its fronts ended; whoever has it */
static void xenon_list_run(int list, unsigned int to)
{
	struct xenon_list *const l = &xenon_lists[list];
	const unsigned int began = xenon_gpu_ticks();

	xenon_batch_began_ticks = began;
	xenon_out = &l->out;
	xenon_gpu_list_begins(l->ends);
	xenon_entries_run(l->base, l->gate.done, to);
	l->out_busy += xenon_gpu_ticks() - began;
	l->out_ready = 1;
	xenon_out = NULL;
}

/* (xenon_list_gate.h) an entry that is a part still being recorded: its word that says so */
static const unsigned int *xenon_entry_unfinished(const struct list_entry *entry)
{
	const struct xenon_part *part = entry->kind == _xenon_entry_part ? ((const struct xenon_entry_part *)entry)->part : NULL;

	return part && !__atomic_load_n(&part->done, __ATOMIC_ACQUIRE) ? &part->done : NULL;
}

/* fronts come a millisecond apart at least: each costs this hardware thread, which records parts as well, some tens of
microseconds, and the GPU's ring some 40 words of the 3,000 a frame may put there. A frame's first comes at once */
#define XENON_FRONT_TICKS 49875u
static unsigned int xenon_front_at;    /* (the hand-off's) the last front's end */

static unsigned int xenon_front_ticks(void)
{
	return XENON_FRONT_TICKS;
}

/* the list's front, from `from` to `to` as far as it is finished, to the GPU, which starts on it now */
static void xenon_list_front(int list, unsigned int to)
{
	struct xenon_list *const l = &xenon_lists[list];
	const unsigned int began = xenon_gpu_ticks(), from = l->gate.done;
	const unsigned int *waits_for;

	to = list_finished_to(l->base, from, to, xenon_entry_unfinished, &waits_for);
	if (to > from)
	{
		if (!l->fronts++)
			l->began_at = xenon_list_clock();
		xenon_out = &l->out;
		xenon_gpu_list_begins(0);
		xenon_entries_run(l->base, from, to);
		xenon_gpu_list_started();
		xenon_out = NULL;
		xenon_front_at = xenon_gpu_ticks();
		l->out_busy += xenon_front_at - began;
	}
	list_give_back(&l->gate, to, waits_for);
}

/* a list, if nobody has it: all of it when it has been handed over, else its front. Done here, by whichever thread calls.
fronts_only: one that has been handed over is left to the next look (its present waits for the display) */
static void xenon_list_take(int list, BOOL fronts_only)
{
	struct xenon_list *const l = &xenon_lists[list];
	unsigned int to;

	switch (list_take(&l->gate, &xenon_lists[list ^ 1].gate, &to))
	{
	case LIST_FRONT:
		xenon_list_front(list, to);
		break;
	case LIST_ALL:
		if (fronts_only)
			list_give_back(&l->gate, l->gate.done, NULL);
		else
		{
			unsigned long long picked = xenon_list_clock();

			xenon_list_run(list, to);
			l->done_at = xenon_list_clock();
			xenon_front_at = (unsigned int)l->done_at - XENON_FRONT_TICKS;
			list_finished(&l->gate);
		}
		break;
	}
}

static BOOL xenon_front_ready(void)
{
	return xenon_gpu_ticks() - xenon_front_at >= xenon_front_ticks() &&
		(list_front_ready(&xenon_lists[0].gate, &xenon_lists[1].gate) || list_front_ready(&xenon_lists[1].gate, &xenon_lists[0].gate));
}

/* (xenon_waits.c) there is something for the hand-off */
int xenon_d3d_idle_ready(void)
{
	return list_whole_ready(&xenon_lists[0].gate) || list_whole_ready(&xenon_lists[1].gate) || xenon_front_ready();
}

/* what is finished of the frame being recorded, to the GPU */
static void xenon_front_work(void)
{
	if (!xenon_front_ready())
		return;
	xenon_list_take(list_front_ready(&xenon_lists[0].gate, &xenon_lists[1].gate) ? 0 : 1, TRUE);
}

/* a finished picture to the display (xbox360/graphics/xgpu_flip.inl flip_poll) */
static void xenon_picture_out(void)
{
	extern void xenon_gpu_flip_poll(void) __attribute__((weak));

	if (xenon_gpu_flip_poll)
		xenon_gpu_flip_poll();
}

/* from the scheduler's loop on the hand-off's hardware thread, between two blocks (game/source/scheduler/job_sched.c): the hand-off
gets no turn there while blocks are left, which in a fight is most of the time. What is finished of the frame being recorded
goes to the GPU, and the picture the GPU has finished to the display. (2026-12-22: without the second a picture finished right
after a refresh, which must wait for that blank's end, was looked at again only at the next picture's present, some 16 ms later:
it came a refresh late, the next was finished as late, and Two Betrayals ran at 30 for five seconds, halo_dd80) */
void xenon_d3d_between_blocks(void)
{
	xenon_picture_out();
	xenon_front_work();
}

/* from the hand-off's thread's wait loop (xbox360/system/xenon_threads.c). Two lists are never handed over at once: the
recorder waits for the older before it hands over the newer */
void xenon_d3d_idle_work(void)
{
	xenon_picture_out();
	if (list_whole_ready(&xenon_lists[0].gate))
		xenon_list_take(0, FALSE);
	if (list_whole_ready(&xenon_lists[1].gate))
		xenon_list_take(1, FALSE);
	xenon_front_work();
}

/* ---------- the recorder: the list */

/* what the hand-off handed back with a list that is back (once) */
static void xenon_outbox_take(int list)
{
	struct xenon_outbox *out = &xenon_lists[list].out;
	unsigned long index;

	if (!xenon_lists[list].out_ready)
		return;
	for (index = 0; index < out->visibility_count; index++)
	{
		device.visibility_known[out->visibility[index].slot] = out->visibility[index].known;
		device.visibility_counted[out->visibility[index].slot] = out->visibility[index].test;
	}
	xenon_list_counts.busy += xenon_lists[list].out_busy;
	if (xenon_lists[list].fronts)
	{
		xenon_list_counts.fronts += xenon_lists[list].fronts;
		xenon_list_counts.early++;
		if (xenon_lists[list].handed_at > xenon_lists[list].began_at)
			xenon_list_counts.early_ticks += xenon_lists[list].handed_at - xenon_lists[list].began_at;
		xenon_lists[list].fronts = 0;
	}
	xenon_lists[list].out_busy = 0;
	out->visibility_count = 0;
	xenon_lists[list].out_ready = 0;
}

/* everything of that list is done: it is the recorder's */
static inline BOOL xenon_list_is_done(int list)
{
	return __atomic_load_n(&xenon_lists[list].gate.state, __ATOMIC_ACQUIRE) == LIST_CLOSED;
}

/* the list being filled, the recorder's alone again (list_close; a front of it takes some tens of microseconds) */
static void xenon_list_take_back(void)
{
	extern void xenon_thread_nap(void);

	while (!list_close(&xenon_lists[xenon_fill].gate))
		xenon_thread_nap();
}

/* that list is done with from here on. FALSE: given up (10 s, logged once), or the threads are being stopped */
static BOOL xenon_list_wait(int list)
{
	extern volatile int xenon_threads_stopping;
	extern void xenon_threads_waited(uint32_t ticks);
	static int stuck;   /* (1 + the list given up on) */
	unsigned int started;

	if (!xenon_list_is_done(list))
	{
		if (list_whole_ready(&xenon_lists[list].gate))
			xenon_list_take(list, FALSE);
		/* (one given up on before and still not done: not waited for again, counted) */
		if (!xenon_list_is_done(list) && stuck == list + 1)
		{
			xenon_list_counts.gave_up++;
			return FALSE;
		}
		started = xenon_gpu_ticks();
		while (!xenon_list_is_done(list))
		{
			/* (a low-priority nap each turn, not a tight spin: this thread's core partner gets the core) */
			{ extern void xenon_thread_nap(void); xenon_thread_nap(); }
			if (xenon_gpu_ticks() - started > 498750000u || xenon_threads_stopping)
			{
				xenon_list_counts.gave_up++;
				if (!stuck)
					platform_log("xenon: a frame with the hand-off was not finished within %s: what the game draws is dropped "
						"until it is", xenon_threads_stopping ? "the stop" : "10 seconds");
				stuck = list + 1;
				return FALSE;
			}
		}
		/* (waiting, not work: the counter on the screen showed a menu's game thread at 90 % for it) */
		xenon_threads_waited(xenon_gpu_ticks() - started);
		xenon_list_counts.waited += xenon_gpu_ticks() - started;
		xenon_batch_waited_ticks += xenon_gpu_ticks() - started;
		xenon_list_counts.waits++;
	}
	if (stuck == list + 1)
	{
		platform_log("xenon: the frame with the hand-off that was given up on is done");
		stuck = 0;
	}
	__sync_synchronize();
	xenon_outbox_take(list);
	return TRUE;
}

/* the list filled so far goes to the hand-off, and the other is the one to fill. here: done by this thread before
returning (a frame that is saved, or no hand-off thread). frame: the one it ends, 0 when it goes on in the next list. FALSE:
the other list is still not back; what this one held is dropped. *kicked: the frames given to the GPU when the list before
was done (for the present gate), or NULL */
static BOOL xenon_list_hand_over(BOOL here, unsigned int frame, unsigned int *kicked)
{
	struct xenon_list *const l = &xenon_lists[xenon_fill];
	int other = xenon_fill ^ 1;

	if (kicked)
		*kicked = 0;
	if (!xenon_list_wait(other))
	{
		xenon_list_take_back();
		/* (nothing of it has been done, since the older list is not; but when the hand-off came back this very moment it may
		have begun on it, and then it is a frame like any other) */
		if (!l->gate.done)
		{
			xenon_list_new(xenon_fill);
			xenon_list_counts.dropped++;
			return FALSE;
		}
		list_open_again(&l->gate);
		if (!xenon_list_wait(other))
			return FALSE;
	}
	l->ends = frame;
	if (here)
	{
		unsigned long long began = xenon_list_clock();

		xenon_list_take_back();
		xenon_list_counts.done_here++;
		l->handed_at = began;
		xenon_list_run(xenon_fill, l->used);
		xenon_outbox_take(xenon_fill);
		xenon_list_new(xenon_fill);
		return TRUE;
	}
	if (kicked)
		*kicked = xenon_gpu_kicked_frames;
	l->handed_at = xenon_list_clock();
	list_hand_over(&l->gate, l->used);
	xenon_fill = other;
	xenon_list_new(other);
	return TRUE;
}

/* room for an entry in the list, or in the part's this thread records; a full list is handed over in the middle of the
frame (every part started done first) and the next goes on. The entry's head is set, the rest is not nought. NULL: no
memory for a part's */
static struct list_entry *xenon_entry_new(int kind, unsigned int bytes)
{
	struct list_entry *entry;

	bytes = (bytes + 15u) & ~15u;
	if (xenon_part_now)
		return xenon_part_entry(xenon_part_now, kind, bytes);
	if (xenon_lists[xenon_fill].used + bytes > XENON_LIST_BYTES)
	{
		xenon_list_counts.full++;
		draw_parts_finish();
		xenon_list_hand_over(!xenon_threaded(), 0, NULL);
	}
	/* (what the last call gave room for has been written since) */
	list_show(&xenon_lists[xenon_fill].gate, xenon_lists[xenon_fill].used);
	entry = (struct list_entry *)(xenon_lists[xenon_fill].base + xenon_lists[xenon_fill].used);
	xenon_lists[xenon_fill].used += bytes;
	entry->bytes = bytes;
	entry->kind = kind;
	return entry;
}

/* xbox360/graphics/xgpu_direct.inl: room for one of its items */
void *xenon_d3d_gpu_item(unsigned int bytes)
{
	struct list_entry *entry = xenon_entry_new(_xenon_entry_gpu, (unsigned int)sizeof(struct list_entry) + bytes);

	return entry ? entry + 1 : NULL;
}

/* xbox360/graphics/xgpu_direct.inl, direct_drain: everything recorded so far (its last item waits for the GPU) handed over and
done. FALSE: the hand-off did not come back */
int xenon_d3d_gpu_drain(void)
{
	int list = xenon_fill;

	/* (a part's list is not the frame's: it cannot be handed over by itself. Nor can the rings be called empty while a part whose place has not
	come yet has its commands in them: they would be written over before the GPU gets them. The draw that found no room is left out then,
	and counted. No picture so far has needed a whole ring; found by a review, 2026-12-23) */
	if (xenon_part_now || !draw_parts_finish() || draw_parts_without_place())
		return FALSE;
	if (!xenon_threaded())
		return xenon_list_hand_over(TRUE, 0, NULL);
	return xenon_list_hand_over(FALSE, 0, NULL) && xenon_list_wait(list);
}

/* (game/source/drawing/draw_parts.c: the game's thread, about to wait for parts) all it has put in the list is written out */
void xenon_d3d_list_written(void)
{
	if (!xenon_part_now && xenon_lists[xenon_fill].base)
		list_show(&xenon_lists[xenon_fill].gate, xenon_lists[xenon_fill].used);
}

/* a visibility test's rectangle (end FALSE) or its end, for the hand-off, which counts them (xenon_visibility_put,
xenon_visibility_ended). FALSE: no list */
static BOOL xenon_visibility_entry(BOOL end, unsigned long index, ULONGLONG number, const struct xenon_visibility_test *rectangle)
{
	struct xenon_entry_visibility *v;

	if (!xenon_lists_ready())
		return FALSE;
	/* (the copy of depth the test is counted in must have the depths drawn before it) */
	if (!end)
		xenon_gpu_cut_for_depth(xenon_cv_own->gpu);
	v = (struct xenon_entry_visibility *)xenon_entry_new(end ? _xenon_entry_visibility_end : _xenon_entry_visibility, sizeof(*v));
	if (!v)
		return FALSE;
	v->slot = index;
	v->number = number;
	if (rectangle)
		v->test = *rectangle;
	return TRUE;
}

/* ---------- the recorder: the game's calls (d3d8_gl.c). TRUE: the console's GPU has it (drawn or skipped), and d3d8_gl.c
does no more */

void draw_mt_particles_note_d3d_call(void);   /* game/source/drawing/draw_mt_particles.c */

/* whether calls are drawn at all; the call counted for the particles' blocks, which must make none */
static BOOL xenon_recording(void)
{
	draw_mt_particles_note_d3d_call();
	return xenon_drawing() && xenon_lists_ready() && xenon_cv_own->gpu;
}

/* a visibility test given as its rectangle, with no draw made up for it (xgpu.h): the thousand lamps of The Pillar of Autumn's
bridge took 3.4 ms a picture as draws of four corners each (2026-12-22) */
static BOOL xenon_visibility_rectangle(float left, float top, float right, float bottom, float depth)
{
	return xenon_recording() &&
		xenon_visibility_note(left, top, right, bottom, depth);
}

/* a draw from the vertex streams; indices NULL when it is not indexed */
static BOOL xenon_d3d_draw(D3DPRIMITIVETYPE primitive_type, unsigned long first, unsigned long count, const WORD *indices)
{
	struct xenon_cv *const cv = xenon_cv_own;

	if (!xenon_recording())
		return FALSE;
	xenon_look_into(cv);
	if (xenon_stretch_open())
	{
		BOOL drawn;

		xenon_stretch_draw(1, 0, indices != NULL);
		drawn = xenon_hook_draw(cv, primitive_type, first, count, indices);
		xenon_stretch_draw(0, 0, 0);
		return drawn;
	}
	return xenon_hook_draw(cv, primitive_type, first, count, indices);
}

#include "xenon_d3d_drawopt_main.inl"
#include "xenon_d3d_layer.inl"

/* ---------- parts, for game/source/drawing/draw_parts.c */

/* (the game's thread, once for each scheduler slot whose thread will record) what it needs to record: a converter here, a
recorder in xbox360/graphics. 0: no memory, that thread records nothing */
int xenon_d3d_recorder_ready(int slot)
{
	if (slot < 0 || slot >= XENON_RECORDERS || !xenon_drawing() || !xenon_lists_ready())
		return 0;
	if (!xenon_cvs[slot])
	{
		struct xenon_cv *cv = memalign(128, sizeof(*cv));

		if (!cv)
			return 0;
		memset(cv, 0, sizeof(*cv));
		cv->gpu = xenon_gpu_recorder_new();
		if (!cv->gpu)
		{
			free(cv);
			return 0;
		}
		__atomic_store_n(&xenon_cvs[slot], cv, __ATOMIC_RELEASE);
	}
	return 1;
}

/* (the game's thread) whether there is room for several threads to record into: xbox360/graphics's rings under half full */
int xenon_d3d_room_for_parts(void)
{
	return xenon_gpu_room_for_parts();
}

/* (HALO_XENON_PASS_TIMES=1, a measurement switch: xbox360/graphics/xgpu_pass_times.inl) this thread begins to
draw the pass of that name: how long the GPU takes over it is in the log */
void xenon_d3d_pass(const char *name)
{
	if (xenon_gpu_pass_times() && xenon_recording())
		xenon_gpu_pass(xenon_cv_own->gpu, name);
}

/* 0 off, 1 the passes, 2 also the see-through groups by their shaders' names */
int xenon_d3d_pass_level(void)
{
	return xenon_gpu_pass_times();
}

/* (the game's thread, recording the frame's own list) a part that begins with the state things are in here. NULL: there
are no more this frame */
struct xenon_part *xenon_d3d_part_new(void)
{
	struct xenon_part *part;

	if (xenon_part_now || xenon_part_rooms[xenon_part_room].count == XENON_PARTS || !xenon_recording())
		return NULL;
	part = &xenon_part_rooms[xenon_part_room].parts[xenon_part_rooms[xenon_part_room].count++];
	part->first = part->last = NULL;
	__atomic_store_n(&part->done, 0u, __ATOMIC_RELAXED);
	xenon_gpu_part_start(xenon_cv_own->gpu, &part->start);
	xenon_part_counts.parts++;
	return part;
}

/* (the game's thread, recording the frame's own list) the part's commands come here */
void xenon_d3d_part_place(struct xenon_part *part)
{
	struct xenon_entry_part *entry;

	xenon_gpu_part_placed(xenon_cv_own->gpu);
	entry = (struct xenon_entry_part *)xenon_entry_new(_xenon_entry_part, sizeof(*entry));
	entry->part = part;
}

/* (the game's thread, before the part's list is handed over) what was recorded is forgotten: it is recorded again */
void xenon_d3d_part_empty(struct xenon_part *part)
{
	struct xenon_piece *piece = part->first, *next;

	for (; piece; piece = next)
	{
		next = piece->next;
		if (piece->spilled)
			free(piece);
	}
	part->first = part->last = NULL;
}

/* (between direct_vertices_begin and its end, below: the primitive whose vertices the caller writes) */
static RECORDER_LOCAL struct
{
	const struct xenon_program *entry;
	const float *vertices;
	unsigned long count, program;
} xenon_own;

/* What this file and the ones it is made with keep for a thread and the Direct3D state does not hold, as at the program's start:
a part begins with nothing of what the thread recorded before it. (2026-12-22: where the drawing goes was left as the thread's last
part had it. When that was a shadow's picture, the sky, recorded next by the same thread, was taken for one drawn into a small
picture and not put at the farthest depth: it lay in front of the ships of The Pillar of Autumn's opening film and of whoever stood
before a window, for a picture at a time, on both drives from halo_dd68 on. A new variable of a thread's own goes here, or into
the state's copy, d3d8_recorder_copy)
HALO_XENON_RECORDER_FORGET=0, for a test: nothing forgotten, that fault back again */
static void xenon_recorder_forget(void)
{
	static int planted = -1;

	if (planted < 0)
		planted = getenv("HALO_XENON_RECORDER_FORGET") && getenv("HALO_XENON_RECORDER_FORGET")[0] == '0';
	if (planted)
		return;
	memset(&xenon_into, 0, sizeof(xenon_into));      /* (looked up anew at the next call) */
	memset(&xenon_bounds, 0, sizeof(xenon_bounds));
	memset(&xenon_own, 0, sizeof(xenon_own));
	xenon_behind = 0;
	xenon_ip_state.active = 0;
	xenon_visibility_active = xenon_main_visibility_drawn = FALSE;
}

/* this thread, of that scheduler slot, records the part from here to xenon_d3d_part_end. The Direct3D state it begins with
is set after this call (d3d8_recorder_copy). The game's thread (slot 0) leaves the frame's own list for it */
void xenon_d3d_part_begin(struct xenon_part *part, int slot)
{
	xenon_cv_own = xenon_cvs[slot];
	if (!slot)
		xenon_gpu_part_placed(xenon_cv_own->gpu);
	xenon_part_now = part;
	xenon_gpu_part_begin(xenon_cv_own->gpu, &part->start);
	xenon_recorder_forget();
}

/* before: (the game's thread) what xenon_d3d_part_state gave before the part */
void xenon_d3d_part_end(int slot, const struct xenon_gpu_part *before)
{
	xenon_gpu_part_end(xenon_cv_own->gpu);
	xenon_part_now = NULL;
	if (!slot)
		xenon_gpu_part_begin(xenon_cv_own->gpu, before);
}

/* the thread that has recorded it, after xenon_d3d_part_end: nothing of the part changes any more, the hand-off may do it.
(Not said of a part that has to be recorded again: draw_parts_end) */
void xenon_d3d_part_done(struct xenon_part *part)
{
	__atomic_store_n(&part->done, 1u, __ATOMIC_RELEASE);
}

void xenon_d3d_part_state(struct xenon_gpu_part *state)
{
	xenon_gpu_part_start(xenon_cv_own->gpu, state);
}

/* an immediate-mode draw (the HUD, the menus, some effects): count vertices, packed for the vertex shader as they were
given (xenon_d3d_layer.inl) or, when they could not be, sixteen registers of four floats each in recording.immediate_vertices */
static BOOL xenon_d3d_immediate(D3DPRIMITIVETYPE primitive_type, unsigned long count)
{
	struct xenon_cv *const cv = xenon_cv_own;

	if (!xenon_recording())
		return FALSE;
	if (xenon_stretch_open())
		xenon_stretch_draw(1, 1, 0);
	if (xenon_visibility_draw(count))
		xenon_ip_state.active = 0;
	else
	{
		xenon_look_into(cv);
		xenon_hook_immediate(cv, primitive_type, count, xenon_ip_taken(count));
	}
	if (xenon_stretch_open())
		xenon_stretch_draw(0, 1, 0);
	return TRUE;
}

/* a primitive whose vertices the caller writes itself into the GPU's memory (game/include/direct_vertices.h): what
xenon_d3d_immediate does for one given by the calls, in two halves with the writing between them */
#include "direct_vertices.h"
int direct_vertices_begin(int primitive, unsigned long count, unsigned int registers, struct direct_vertices *vertices)
{
	struct xenon_cv *const cv = xenon_cv_own;
	struct vertex_shader_object *program;
	const struct xenon_program *entry;
	unsigned int index, place = 0;
	int made = 0;

	if (!count || !xenon_recording() ||
		xenon_visibility_active || recording.fixed_function)
		return 0;
	if (xenon_stretch_open())
		xenon_stretch_draw(1, 1, 0);
	xenon_look_into(cv);
	program = current_program();
	entry = program && program->instructions && !xenon_off_screen(cv) ? xenon_program_get(cv, program, 0, TRUE) : NULL;
	if (entry && entry->shader && entry->inputs == registers && entry->stride == xenon_ip_popcount(registers) * 16 &&
		xenon_primitive((D3DPRIMITIVETYPE)primitive, count, &cv->draw))
	{
		vertices->at = xenon_gpu_vertex_space(cv->gpu, (unsigned int)(count * entry->stride), &cv->draw.vertex_offset);
		made = vertices->at ? 1 : -1;
	}
	if (made <= 0)
	{
		if (xenon_stretch_open())
			xenon_stretch_draw(0, 1, 0);
		return made;
	}
	vertices->stride = entry->stride / 4;
	for (index = 0; index < 16; index++)
		if (registers >> index & 1)
		{
			vertices->place[index] = place;
			place += 4;
		}
	xenon_own.entry = entry;
	xenon_own.vertices = vertices->at;
	xenon_own.count = count;
	xenon_own.program = program->id;
	return 1;
}

void direct_vertices_end(void)
{
	struct xenon_cv *const cv = xenon_cv_own;
	const struct xenon_program *const entry = xenon_own.entry;
	const float *last = xenon_own.vertices + (xenon_own.count - 1) * (entry->stride / 4);
	unsigned int index;

	/* (the drawing's registers as the last vertex leaves them) */
	for (index = 0; index < 16; index++)
		if (entry->inputs >> index & 1)
		{
			memcpy(recording.attributes[index], last, 16);
			last += 4;
		}
	cv->draw.index_count = cv->draw.first_index = 0;
	cv->draw.vertex_count = (unsigned int)xenon_own.count;
	cv->draw.vertices_kept = 0;
	xenon_submit(cv, entry, xenon_own.program);
	if (xenon_stretch_open())
		xenon_stretch_draw(0, 1, 0);
}

/* a moving light's or a shadow's draws kept to what it reaches (game/include/light_bounds.h) */
#include "light_bounds.h"
#include "xenon_light_bounds.h"

/* this thread's draws are kept to what lies in the box, from here on (light_bounds_rectangle has the rest) */
static void xenon_bounds_begin(struct xenon_bounds_count *count, const float (*corners)[3], const float *center, float ball)
{
	const float (*const constants)[4] = (const float (*)[4])recording.constants;
	struct light_view view;
	struct xenon_view_place place;
	unsigned int width, height;
	unsigned long pixels, all;
	int rectangle[4];

	xenon_bounds.from = xenon_bounds.to = 0;
	if (!xenon_recording())
		return;
	xenon_look_into(xenon_cv_own);
	/* (the check mode compares with a way that knows no such thing) */
	if (xenon_into.target || xenon_checking())
		return;
	view.world = constants[0];
	view.scale = constants[58];
	view.offset = constants[59];
	xenon_view_now(&place);
	view.viewport_scale = place.scale;
	view.viewport_offset = place.offset;
	view.shift = (float)ui_offset;
	xenon_gpu_screen_size(&width, &height);
	view.width = (int)width;
	view.height = (int)height;
	all = pixels = (unsigned long)((place.rectangle[2] - place.rectangle[0]) * (place.rectangle[3] - place.rectangle[1]));
	if (light_bounds_rectangle(&view, corners, center, ball, rectangle))
	{
		if (place.part)
			view_clip(&place, rectangle);
		pixels = (unsigned long)((rectangle[2] - rectangle[0]) * (rectangle[3] - rectangle[1]));
		xenon_bounds.from = view_corner(rectangle[0], rectangle[1]);
		xenon_bounds.to = view_corner(rectangle[2], rectangle[3]);
	}
	/* (one thread draws the light and another the shine: a sum lost now and then is as good) */
	count->passes++;
	count->whole += pixels == all;
	count->pixels += pixels;
	count->screen = width * height;
}

void light_bounds_begin(const float *center, float box, float ball)
{
	float corners[8][3];

	light_bounds_light(center, box, corners);
	xenon_bounds_begin(&xenon_light_count, (const float (*)[3])corners, center, ball);
}

void shadow_bounds_begin(const float *center, const float *forward, const float *left, const float *up, float radius)
{
	float corners[8][3];

	light_bounds_shadow(center, forward, left, up, radius, corners);
	xenon_bounds_begin(&xenon_shadow_count, (const float (*)[3])corners, center, 0.0f);
}

void picture_rows_begin(int from, int to)
{
	unsigned int width, height;
	int first, end;

	xenon_bounds.from = xenon_bounds.to = 0;
	if (to <= from || !xenon_recording())
		return;
	xenon_look_into(xenon_cv_own);
	if (xenon_into.target || xenon_checking())
		return;
	xenon_gpu_screen_size(&width, &height);
	picture_rows_on_screen(from, to, (int)height, &first, &end);
	xenon_bounds.from = view_corner(0, first);
	xenon_bounds.to = view_corner((int)width, end);
	xenon_rows_count.passes++;
	xenon_rows_count.whole += end - first == (int)height;
	xenon_rows_count.pixels += (unsigned long)((end - first) * (int)width);
	xenon_rows_count.screen = width * height;
}

void light_bounds_end(void)
{
	xenon_bounds.from = xenon_bounds.to = 0;
}

/* the sky after what hides it (game/include/sky_behind.h) */
#include "sky_behind.h"
void sky_behind_begin(void)
{
	xenon_behind = 0;
	if (!xenon_recording())
		return;
	/* (where the drawing goes, asked now: what was known is of this thread's last call, which may have been another part's) */
	xenon_look_into(xenon_cv_own);
	xenon_behind = xenon_into.target == 0;
}
void sky_behind_end(void) { xenon_behind = 0; }

static void xenon_d3d_clear(DWORD flags, D3DCOLOR color)
{
	struct xenon_cv *const cv = xenon_cv_own;

	if (!xenon_recording())
		return;
	xenon_look_into(cv);
	xenon_hook_clear(cv, flags, color);
}

/* Before a resource's memory is freed or used for something else: whether a call may still read it. None may: what a call
draws has been read when it returns. (Until 2026-12-21 the hooks read textures and vertices later, on another thread, and
this waited for them) */
BOOL xenon_d3d_resource_busy(const D3DResource *resource, int why)
{
	(void)resource;
	(void)why;
	return FALSE;
}

/* (xenon_threads.c calls it: the test of asks from other threads went with the waits it tested, 2026-12-21) */
void xenon_d3d_other_ask_test(void)
{
}

/* ---------- the recorder: a frame's end */

static BOOL xenon_d3d_present(void)
{
	struct xenon_cv *const cv = xenon_cv_own;
	const long pace = 1;   /* (each picture for one refresh) */
	static long frame;
	struct xenon_entry_present *p;
	const char *const save = NULL;
	const BOOL trace = FALSE;
	int overlay = 0;
	unsigned int number, kicked;

	if (!xenon_recording())
		return FALSE;
	draw_parts_finish();
	/* (a missing shader's text to the data drive, one a frame: xenon_shader_save_offer) */
	xenon_shader_save_drain();
	/* (Halo 360 FPS drawopt: the memcpy census of a build that links it, every 600 frames: xenon_d3d_drawopt_main.inl) */
	xenon_memcount_frame();
	/* (the thread that makes the HUD pictures nobody knew ahead, when one has been asked for: xenon_hudwork.h) */
	xenon_hudwork_start();
	/* (the Xbox button's menu: the game stopped or started again, the menu's picture, the quit; xenon_run.c) */
	{
		extern void xenon_menu_frame(void);   /* xenon_run.c */

		xenon_menu_frame();
	}
	frame++;
	/* (the performance numbers: as the pause menu's VIDEO SETUP has them, and no button changes that (2026-12-23: "back button should no
	longer trigger the FPS counter, it will just be triggered by the settings toggle"); what is to be shown goes with the frame:
	xenon_list_present) */
	{
		extern unsigned char options_counter_shown(void), options_counter_everywhere(void);

		overlay = !options_counter_shown() ? 0 : options_counter_everywhere() ? 1 : 2;
	}
	/* the frame's drawing ends: what the hooks keep looked after, the last commands to the list, and the present after them */
	xenon_frame_end(cv, frame, trace);
	number = xenon_gpu_frame_recorded();
	xenon_part_rooms_turn();
	p = (struct xenon_entry_present *)xenon_entry_new(_xenon_entry_present, sizeof(*p));
	p->frame = frame;
	p->pace = pace;
	p->number = number;
	p->delay = xenon_delay_of_frame();
	p->save = save;
	p->overlay = overlay;
	screen_notes_take(&p->screen);
	if (frame % 300 == 0)
	{
		platform_log("xenon: the hand-off, last 300 frames: waited for %lu times, %llu ms in all; it worked %llu ms; lists done here "
			"%lu, handed over full %lu; gave up %lu, frames dropped %lu; visibility tests lost %lu; the GPU began on %lu lists while "
			"they were being recorded, %llu us before their end on average, in %lu pieces", xenon_list_counts.waits,
			xenon_list_counts.waited / 49875ULL, xenon_list_counts.busy / 49875ULL, xenon_list_counts.done_here,
			xenon_list_counts.full, xenon_list_counts.gave_up, xenon_list_counts.dropped, xenon_main_visibility_lost,
			xenon_list_counts.early, xenon_list_counts.early ? xenon_list_counts.early_ticks * 8ull / 399ull / xenon_list_counts.early : 0,
			xenon_list_counts.fronts);
		memset(&xenon_list_counts, 0, sizeof(xenon_list_counts));
		xenon_main_visibility_lost = 0;
	}
	if (frame % 600 == 0)
	{
		xenon_gpu_direct_say();
		xenon_memo_say();
	}
	/* (a frame that is saved is done by this thread, before it goes on: the drive's code takes one thread) */
	if (save || !xenon_threaded())
	{
		if (!xenon_list_hand_over(TRUE, number, NULL) && save)
			platform_log("xenon: frame %ld was not saved: the hand-off has a frame given up on", frame);
	}
	else
	{
		xenon_list_hand_over(FALSE, number, &kicked);
		xenon_present_gate_handed(kicked, pace == 1);
	}
	/* (the kept vertices' room has run out: the frames that read it drawn, then all of it forgotten) */
	if (xenon_gpu_kept_full())
		xenon_kept_forget(frame);
	return TRUE;
}
