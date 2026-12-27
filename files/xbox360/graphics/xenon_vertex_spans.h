/* Halo 360 FPS: which of the game's vertices the console keeps converted, the part with no GPU in
it, so that it can be tested on the Mac.

The first form (xenon_d3d.inl, struct xenon_kept) kept a copy for every different range a draw
asked for. An indexed draw's range runs from its lowest to its highest index, which changes with
what is in view, so one vertex buffer was kept under many slightly different ranges, each a whole
copy: in a replay of the first level's opening the copies held 77 MB of the game's vertices of which 3 MB were different vertices, and the
96 MB room was full at tick 2,350.

Here a copy belongs to a vertex buffer (where its streams start), a layout (the declaration and
the shader entry) and the values of the registers no stream supplies, and covers an interval of
the buffer's vertices: every range asked for so far. A draw inside the interval points into the
copy. A draw outside it is converted for the frame as before, and the interval wanted grows to
take it in; once the wanted interval's bytes have been seen unchanged in four frames a new copy
of all of it is made and the old one's room is given back to be used again (struct xenon_room;
the whole room is still emptied if it runs out, xenon_gpu_kept_reset).

The rules about trust are the first form's: nothing is kept before it has been seen unchanged in
four different frames; a kept copy's bytes are looked at again, a sixteenth each frame it is
drawn; a copy found stale is dropped; after two changes the buffer is taken for one the game
rewrites and never kept.

Several threads draw (2026-12-21). The table and the room are changed only by a
thread that holds the caller's lock. A draw whose vertices are in a copy, nearly every one, is answered without it
(xenon_span_quick): an entry's version is odd while it is being changed, and a reader that finds it odd, or another after
reading than before, asks again with the lock. A copy's room is not used again for some frames after it is given back, so a
place read just before a change is still good for this frame's draws. The look at a sixteenth of the source's bytes, once a
frame, is done outside the lock by the first that asks in the frame (xenon_span_as_it_was); the others go on with the
copy. A copy is made outside the lock too (struct xenon_span_making): it was made with the lock held until halo_dd44, and in
the picture where a new view's sixty buffers were copied every other thread's draws stood behind it (14 to 22 ms of the
game's thread, c40 tick 15419). */
#ifndef XENON_VERTEX_SPANS_H
#define XENON_VERTEX_SPANS_H

struct xenon_span
{
	unsigned long data[2], stride[2];   /* where each stream starts and the bytes of one vertex; 0: not used */
	const void *declaration, *entry;
	unsigned long also;                 /* of the values of the registers no stream supplies */
	unsigned long first, count;         /* (state 2) the vertices the copy holds */
	unsigned long want_first, want_count;   /* the copy's and every range asked for since: what is watched */
	unsigned int offset;                /* (state 2) where vertex `first` is in the room */
	unsigned char state;                /* 0 free, 1 watched, 2 kept, 3 changes: never kept */
	unsigned char seen;                 /* frames the wanted interval has been seen unchanged in */
	unsigned char changes;              /* times its bytes changed while watched or kept */
	unsigned char no_growing;           /* (state 2) what lies outside the copy changes: the copy stays as it is */
	/* larger copies made of this buffer so far. (For a night each one waited twice as many
	unchanged frames as the one before. The replay of the first level's opening said no: draws
	that reach outside the copy are converted every frame while the larger copy is waited for,
	8,637 vertices a frame against 2,499 with a wait of four frames each time, and the room
	taken was the same once left room was used again.) */
	unsigned char regrown;
	unsigned long sample;               /* of the wanted interval's bytes */
	unsigned long seen_frame, check_frame, used_frame;
	unsigned long parts[16];            /* (state 2) the copy's source bytes, in sixteen interleaved parts */
	/* room a copy of this buffer no longer uses (a larger copy was made, or it went stale): the
	caller hands it to xenon_room_give and sets given_bytes to 0 */
	unsigned int given_offset, given_bytes;
	unsigned int version;               /* odd: being changed */
	unsigned int making;                /* a copy of the wanted interval is being made: its number; 0: none */
};

/* an entry's words that are read without the lock: whole, and in no order of their own (the version orders them) */
#define XENON_SPAN_READ(what) __atomic_load_n(&(what), __ATOMIC_RELAXED)
#define XENON_SPAN_SET(what, value) __atomic_store_n(&(what), (value), __ATOMIC_RELAXED)

static void xenon_span_change(struct xenon_span *span)
{
	__atomic_store_n(&span->version, span->version + 1, __ATOMIC_RELAXED);
	__atomic_thread_fence(__ATOMIC_RELEASE);
}

static void xenon_span_changed(struct xenon_span *span)
{
	__atomic_store_n(&span->version, span->version + 1, __ATOMIC_RELEASE);
}

/* Room that copies have left, to be used again. (In the replay of the first level's opening a
larger copy was made 1,012 times in 4,200 ticks and the room left behind was 65 of the 89 MB
used.) A piece given back may still be drawn from by frames the GPU has not
finished, so it can be taken again only XENON_ROOM_WAIT ends of frame later (xenon_room_frame). With direct draws that is
3: at the end of frame N the recorder has waited for the present of N - 2, and that present for the GPU to finish N - 3. */
#ifndef XENON_ROOM_WAIT
#define XENON_ROOM_WAIT 3
#endif
#define XENON_ROOM_PIECES 512
struct xenon_room
{
	struct { unsigned int offset, bytes, waits; } free[XENON_ROOM_PIECES], waiting[XENON_ROOM_PIECES];
	unsigned int free_count, waiting_count;
	unsigned long reused_bytes, lost_bytes;   /* taken again so far; given back with no place to note it */
	/* the room's memory is in blocks of this size, each somewhere of its own (xbox360/graphics/xgpu_kept_pieces.h): what lies on either side of a
	border is never joined, or a copy would run on into memory that is not the room's. 0: it is one block */
	unsigned int border;
};

static void xenon_room_give(struct xenon_room *room, unsigned int offset, unsigned int bytes)
{
	if (!bytes)
		return;
	if (room->waiting_count == XENON_ROOM_PIECES)
	{
		room->lost_bytes += bytes;
		return;
	}
	room->waiting[room->waiting_count].offset = offset;
	room->waiting[room->waiting_count].bytes = bytes;
	room->waiting[room->waiting_count].waits = XENON_ROOM_WAIT;
	room->waiting_count++;
}

/* a frame has ended: what was given back XENON_ROOM_WAIT ends of frame ago (this one counted) can be taken from now on */
static void xenon_room_frame(struct xenon_room *room)
{
	unsigned int index, still = 0;

	for (index = 0; index < room->waiting_count; index++)
	{
		unsigned int offset = room->waiting[index].offset, bytes = room->waiting[index].bytes, other;
		int joined;

		if (--room->waiting[index].waits)
		{
			room->waiting[still++] = room->waiting[index];
			continue;
		}

		/* (joined with free pieces that lie right before or after it: a buffer's copies are made
		one after another, each a little larger, and no single piece left would hold the next) */
		do
		{
			joined = 0;
			for (other = 0; other < room->free_count; other++)
			{
				if (room->border && room->free[other].offset / room->border != offset / room->border)
					continue;
				if (room->free[other].offset + room->free[other].bytes == offset)
					offset = room->free[other].offset;
				else if (offset + bytes != room->free[other].offset)
					continue;
				bytes += room->free[other].bytes;
				room->free[other] = room->free[--room->free_count];
				joined = 1;
				break;
			}
		} while (joined);
		if (room->free_count == XENON_ROOM_PIECES)
		{
			room->lost_bytes += bytes;
			continue;
		}
		room->free[room->free_count].offset = offset;
		room->free[room->free_count].bytes = bytes;
		room->free_count++;
	}
	room->waiting_count = still;
}

/* a piece of at least `bytes` (a multiple of 16) that was given back: 1 and its offset, the
smallest that fits, what is over staying free; 0 when there is none */
static int xenon_room_take(struct xenon_room *room, unsigned int bytes, unsigned int *offset)
{
	unsigned int index, best = XENON_ROOM_PIECES;

	for (index = 0; index < room->free_count; index++)
		if (room->free[index].bytes >= bytes && (best == XENON_ROOM_PIECES || room->free[index].bytes < room->free[best].bytes))
			best = index;
	if (best == XENON_ROOM_PIECES)
		return 0;
	*offset = room->free[best].offset;
	room->free[best].offset += bytes;
	room->free[best].bytes -= bytes;
	if (room->free[best].bytes < 256)
	{
		room->lost_bytes += room->free[best].bytes;
		room->free[best] = room->free[--room->free_count];
	}
	room->reused_bytes += bytes;
	return 1;
}

#define XENON_SPANS 4096
#define XENON_SPAN_PROBES 16
#define XENON_SPAN_SEEN_FRAMES 4
#define XENON_SPAN_FORGET_FRAMES 600

struct xenon_span_counts
{
	unsigned long served;       /* draws pointed into a copy */
	unsigned long converted;    /* draws converted for the frame */
	unsigned long made;         /* copies made */
	unsigned long regrown;      /* of them, larger copies of a buffer that had one */
	unsigned long stale;        /* copies dropped because the game's bytes had changed */
	unsigned long no_place;     /* draws for which the table had no place */
	unsigned long left_behind;  /* bytes of room left behind by larger copies */
};

/* (the caller's, as xenon_d3d.inl has them: a few words spread over the bytes; and the bytes'
sixteen parts' hashes, part >= 0: that one alone, into out[part]) */
static unsigned long xenon_vertex_sample(const unsigned long *base, const unsigned long *bytes);
static void xenon_vertex_parts(const unsigned long *base, const unsigned long *bytes, int part, unsigned long *out);

static void xenon_span_bytes(const struct xenon_span *span, unsigned long first, unsigned long count, unsigned long *base,
	unsigned long *bytes)
{
	int stream;

	for (stream = 0; stream < 2; stream++)
	{
		base[stream] = span->data[stream] ? span->data[stream] + first * span->stride[stream] : 0;
		bytes[stream] = span->data[stream] ? count * span->stride[stream] : 0;
	}
}

static void xenon_span_watch(struct xenon_span *span, unsigned long first, unsigned long count, unsigned long frame)
{
	unsigned long base[2], bytes[2];

	span->want_first = first;
	span->want_count = count;
	xenon_span_bytes(span, first, count, base, bytes);
	span->sample = xenon_vertex_sample(base, bytes);
	span->seen = 1;
	span->seen_frame = frame;
}

/* where the search for a buffer's entry begins */
static unsigned long xenon_span_place(const unsigned long *data, const void *declaration, const void *entry, unsigned long also)
{
	unsigned long place = (data[0] >> 4) * 2654435761UL ^ (data[1] >> 4) * 40503UL ^ ((unsigned long)entry >> 3) * 2246822519UL ^
		((unsigned long)declaration >> 2) * 3266489917UL ^ also;

	return place ^ place >> 15;
}

/* without the lock: 1 when a copy holds the vertices [first, first + count) of the buffer: *offset is where vertex `first`
is. *look: the copy, when this caller is the first to ask for it in this frame: it is to look at the source's bytes then
(xenon_span_as_it_was). 0: ask with the lock (xenon_span_ask) */
static int xenon_span_quick(struct xenon_span *table, const unsigned long *data, const unsigned long *stride,
	const void *declaration, const void *entry, unsigned long also, unsigned long first, unsigned long count,
	unsigned long out_stride, unsigned long frame, unsigned int *offset, struct xenon_span **look)
{
	const unsigned long place = xenon_span_place(data, declaration, entry, also);
	unsigned long probe;

	*look = NULL;
	for (probe = 0; probe < XENON_SPAN_PROBES; probe++)
	{
		struct xenon_span *span = &table[(place + probe) % XENON_SPANS];
		const unsigned int version = __atomic_load_n(&span->version, __ATOMIC_ACQUIRE);
		unsigned long has_first, has_count, checked;
		unsigned int at;
		int state;

		if (version & 1u)
			return 0;
		state = XENON_SPAN_READ(span->state);
		if (!state)
			return 0;
		if (XENON_SPAN_READ(span->data[0]) != data[0] || XENON_SPAN_READ(span->data[1]) != data[1] ||
			XENON_SPAN_READ(span->stride[0]) != stride[0] || XENON_SPAN_READ(span->stride[1]) != stride[1] ||
			XENON_SPAN_READ(span->declaration) != declaration || XENON_SPAN_READ(span->entry) != entry ||
			XENON_SPAN_READ(span->also) != also)
			continue;
		has_first = XENON_SPAN_READ(span->first);
		has_count = XENON_SPAN_READ(span->count);
		at = XENON_SPAN_READ(span->offset);
		checked = XENON_SPAN_READ(span->check_frame);
		__atomic_thread_fence(__ATOMIC_ACQUIRE);
		if (__atomic_load_n(&span->version, __ATOMIC_RELAXED) != version)
			return 0;
		if (state != 2 || first < has_first || first + count > has_first + has_count)
			return 0;
		if (checked != frame && __atomic_compare_exchange_n(&span->check_frame, &checked, frame, 0, __ATOMIC_RELAXED, __ATOMIC_RELAXED))
			*look = span;
		*offset = at + (unsigned int)((first - has_first) * out_stride);
		return 1;
	}
	return 0;
}

/* whether this frame's sixteenth of a copy's source bytes is as it was when the copy was made. Called without the lock too:
another thread may be making a larger copy meanwhile, so "no" is only a reason to ask again with the lock
(xenon_span_recheck) */
static int xenon_span_as_it_was(const struct xenon_span *span, unsigned long frame)
{
	unsigned long base[2], bytes[2], now[16];
	const int part = (int)(frame & 15), stream_count = 2;
	const unsigned long first = XENON_SPAN_READ(span->first), count = XENON_SPAN_READ(span->count);
	int stream;

	for (stream = 0; stream < stream_count; stream++)
	{
		const unsigned long data = XENON_SPAN_READ(span->data[stream]), stride = XENON_SPAN_READ(span->stride[stream]);

		base[stream] = data ? data + first * stride : 0;
		bytes[stream] = data ? count * stride : 0;
	}
	xenon_vertex_parts(base, bytes, part, now);
	return now[part] == XENON_SPAN_READ(span->parts[part]);
}

/* a copy whose source has changed: forgotten, its room given back, and what it held is watched afresh with this draw's */
static void xenon_span_stale(struct xenon_span *span, unsigned long first, unsigned long count, unsigned long out_stride,
	unsigned long frame, struct xenon_span_counts *counts)
{
	const unsigned long last = first + count;
	unsigned long low = span->first < first ? span->first : first;
	unsigned long high = span->first + span->count > last ? span->first + span->count : last;

	counts->stale++;
	counts->left_behind += span->count * out_stride;
	span->given_offset = span->offset;
	span->given_bytes = (unsigned int)((span->count * out_stride + 15) & ~15UL);
	if (span->changes < 255)
		span->changes++;
	span->no_growing = 0;
	span->making = 0;   /* (what is being made is from bytes that are no more) */
	xenon_span_change(span);
	XENON_SPAN_SET(span->state, (unsigned char)(span->changes >= 2 ? 3 : 1));
	XENON_SPAN_SET(span->first, 0);
	XENON_SPAN_SET(span->count, 0);
	xenon_span_changed(span);
	span->used_frame = frame;
	xenon_span_watch(span, low, high - low, frame);
}

/* with the lock, after a look without it said "no": looked at again, and dropped if it is out of date */
static void xenon_span_recheck(struct xenon_span *span, unsigned long out_stride, unsigned long frame, struct xenon_span_counts *counts)
{
	if (span->state == 2 && !xenon_span_as_it_was(span, frame))
		xenon_span_stale(span, span->first, span->count, out_stride, frame, counts);
}

/* What to do with a draw of the vertices [first, first + count) of the buffer.
0: convert them for this frame.
1: they are in the room: *offset is where vertex `first` is (out_stride bytes a vertex).
2: make a copy: the caller takes it on with xenon_span_making_begin, gets room for its `count` vertices, lets the lock go,
   converts the vertices from its `first` on into the room, and with the lock again calls xenon_span_making_end. */
static int xenon_span_ask(struct xenon_span *table, const unsigned long *data, const unsigned long *stride,
	const void *declaration, const void *entry, unsigned long also, unsigned long first, unsigned long count,
	unsigned long out_stride, unsigned long frame, struct xenon_span_counts *counts, unsigned int *offset,
	struct xenon_span **span_out)
{
	const unsigned long place = xenon_span_place(data, declaration, entry, also);
	struct xenon_span *span = NULL;
	unsigned long last = first + count, want_last, probe;

	for (probe = 0; probe < XENON_SPAN_PROBES; probe++)
	{
		struct xenon_span *candidate = &table[(place + probe) % XENON_SPANS];

		/* (free; or with nothing in the room and not asked for in a long while: a register value
		that changes every frame leaves one of those behind each time) */
		if (!candidate->state || (candidate->state != 2 && frame - candidate->used_frame > XENON_SPAN_FORGET_FRAMES))
		{
			if (candidate->state)
			{
				xenon_span_change(candidate);
				XENON_SPAN_SET(candidate->state, 0);
				xenon_span_changed(candidate);
			}
			span = candidate;
			break;
		}
		if (candidate->data[0] == data[0] && candidate->data[1] == data[1] && candidate->stride[0] == stride[0] &&
			candidate->stride[1] == stride[1] && candidate->declaration == declaration && candidate->entry == entry &&
			candidate->also == also)
		{
			span = candidate;
			break;
		}
	}
	*span_out = span;
	if (!span)
	{
		counts->no_place++;
		counts->converted++;
		return 0;
	}
	if (!span->state)
	{
		xenon_span_change(span);
		XENON_SPAN_SET(span->data[0], data[0]);
		XENON_SPAN_SET(span->data[1], data[1]);
		XENON_SPAN_SET(span->stride[0], stride[0]);
		XENON_SPAN_SET(span->stride[1], stride[1]);
		XENON_SPAN_SET(span->declaration, declaration);
		XENON_SPAN_SET(span->entry, entry);
		XENON_SPAN_SET(span->also, also);
		XENON_SPAN_SET(span->first, 0);
		XENON_SPAN_SET(span->count, 0);
		XENON_SPAN_SET(span->offset, 0);
		XENON_SPAN_SET(span->check_frame, 0);
		XENON_SPAN_SET(span->state, 1);
		xenon_span_changed(span);
		span->given_offset = span->given_bytes = 0;
		span->making = 0;
		span->changes = 0;
		span->no_growing = 0;
		span->regrown = 0;
		span->used_frame = frame;
		xenon_span_watch(span, first, count, frame);
		counts->converted++;
		return 0;
	}
	span->used_frame = frame;
	if (span->state == 3)
	{
		counts->converted++;
		return 0;
	}
	if (span->state == 2)
	{
		/* (a sixteenth of the copy's source bytes, once a frame, a different sixteenth each frame) */
		if (XENON_SPAN_READ(span->check_frame) != frame)
		{
			XENON_SPAN_SET(span->check_frame, frame);
			if (!xenon_span_as_it_was(span, frame))
			{
				xenon_span_stale(span, first, count, out_stride, frame, counts);
				counts->converted++;
				return 0;
			}
		}
		if (first >= span->first && last <= span->first + span->count)
		{
			*offset = span->offset + (unsigned int)((first - span->first) * out_stride);
			counts->served++;
			return 1;
		}
		if (span->no_growing)
		{
			counts->converted++;
			return 0;
		}
	}
	/* (another thread is making a copy of the wanted interval: it stays as it is until that has ended) */
	if (span->making)
	{
		counts->converted++;
		return 0;
	}
	/* (watched: the wanted interval takes this draw's range in) */
	want_last = span->want_first + span->want_count;
	if (first < span->want_first || last > want_last)
	{
		unsigned long low = span->want_first < first ? span->want_first : first;
		unsigned long high = want_last > last ? want_last : last;

		xenon_span_watch(span, low, high - low, frame);
		counts->converted++;
		return 0;
	}
	if (span->seen_frame != frame)
	{
		unsigned long base[2], bytes[2], sample;

		xenon_span_bytes(span, span->want_first, span->want_count, base, bytes);
		sample = xenon_vertex_sample(base, bytes);
		span->seen_frame = frame;
		if (sample != span->sample)
		{
			span->sample = sample;
			span->seen = 1;
			if (span->changes < 255)
				span->changes++;
			if (span->changes >= 2)
			{
				/* (the game rewrites these: never kept; or, with a copy, the copy stays as it is) */
				if (span->state == 2)
				{
					span->no_growing = 1;
					span->want_first = span->first;
					span->want_count = span->count;
				}
				else
					span->state = 3;
			}
			counts->converted++;
			return 0;
		}
		if (span->seen < 255)
			span->seen++;
	}
	if (span->seen < XENON_SPAN_SEEN_FRAMES)
	{
		counts->converted++;
		return 0;
	}
	return 2;
}

/* the copy asked for (2) could not be made (no room, or the bytes changed under the copying):
watched afresh */
static void xenon_span_not_made(struct xenon_span *span, unsigned long frame, struct xenon_span_counts *counts)
{
	span->seen = 1;
	span->seen_frame = frame;
	counts->converted++;
}

/* A copy on its way, made by one thread without the lock: from the game's bytes at base[], the buffer's vertices
[first, first + count). Meanwhile the entry's old copy, if it has one, serves whom it can, and other draws of the buffer are
converted for the frame. */
struct xenon_span_making
{
	struct xenon_span *span;
	unsigned int number;
	unsigned long first, count;
	unsigned long base[2], bytes[2];
	unsigned long parts[16];            /* of those bytes, as they were before the copying */
};

/* with the lock, when xenon_span_ask has said 2: the copy is this thread's to make */
static void xenon_span_making_begin(struct xenon_span *span, struct xenon_span_making *making)
{
	static unsigned int number;

	if (!++number)
		++number;
	making->span = span;
	making->number = span->making = number;
	making->first = span->want_first;
	making->count = span->want_count;
	xenon_span_bytes(span, making->first, making->count, making->base, making->bytes);
}

/* without it: before the vertices are converted, and after. Nonzero after: nothing was written into the buffer meanwhile */
static void xenon_span_making_before(struct xenon_span_making *making)
{
	xenon_vertex_parts(making->base, making->bytes, -1, making->parts);
}

static int xenon_span_making_after(const struct xenon_span_making *making)
{
	unsigned long now[16];
	int part;

	xenon_vertex_parts(making->base, making->bytes, -1, now);
	for (part = 0; part < 16; part++)
		if (now[part] != making->parts[part])
			return 0;
	return 1;
}

/* with the lock again: the copy is at `offset` in the room (made nonzero), or could not be made. 1: it is the buffer's from
here on; 0: it is not (not made, or its source was found changed while it was being made), and the room is the caller's to
give back */
static int xenon_span_making_end(const struct xenon_span_making *making, int made, unsigned int offset, unsigned long out_stride,
	unsigned long frame, struct xenon_span_counts *counts)
{
	struct xenon_span *span = making->span;
	int part;

	if (span->making != making->number)
	{
		counts->converted++;
		return 0;
	}
	span->making = 0;
	if (!made)
	{
		xenon_span_not_made(span, frame, counts);
		return 0;
	}
	counts->made++;
	if (span->state == 2)
	{
		counts->regrown++;
		if (span->regrown < 255)
			span->regrown++;
		counts->left_behind += span->count * out_stride;
		span->given_offset = span->offset;
		span->given_bytes = (unsigned int)((span->count * out_stride + 15) & ~15UL);
	}
	xenon_span_change(span);
	for (part = 0; part < 16; part++)
		XENON_SPAN_SET(span->parts[part], making->parts[part]);
	XENON_SPAN_SET(span->first, making->first);
	XENON_SPAN_SET(span->count, making->count);
	XENON_SPAN_SET(span->offset, offset);
	XENON_SPAN_SET(span->check_frame, frame);
	XENON_SPAN_SET(span->state, 2);
	xenon_span_changed(span);
	return 1;
}

#endif
