/*
STATE_PACK.C: see state_pack.h.
*/

#if defined(HALO_XENON) || defined(STATE_PACK_TEST)

#include <altivec.h>
#include <stdlib.h>
#include <string.h>

#include "speed/fast_copy.h"
#include "scheduler/job_sched.h"
#include "state_pack.h"

#define LINE 128UL
#define PIECE_LINES 1024UL
#define PIECES 256                 /* 32 MB at most */
#define ASKED_AHEAD 16             /* lines (state_copy.c's distance) */
#define ONE_THREAD_A_CORE 0x15     /* slots 0, 2 and 4: a second thread of a core gets no more out of the memory (state_copy.h) */
#define PACK_KIND 14               /* (the scheduler's kinds: with the copies of state_copy.c) */

typedef __vector unsigned int part;    /* 16 bytes */
#define LINE_PARTS (LINE / sizeof(part))

/* what is known of a piece of 1,024 lines. Its bits are 128 bytes, a line of their own: no two threads write in the same */
struct piece
{
	unsigned int bits[PIECE_LINES / 32];   /* a line's bit: 1, it is kept. The first line's is the highest */
	part sums[2];                          /* of the bits and of its lines as they lie in the room */
	unsigned int lines, place;             /* how many are kept; the number of the first in the room */
	unsigned int unused[22];
} __attribute__((aligned(128)));

struct room { unsigned char *memory, *lines; unsigned long line_count, bytes; };   /* `memory` as it was given, `lines` from its first whole line on */

/* two sets: while a new one is made, what was kept before stays as it is */
static struct piece sets[2][PIECES];
/* the lines that are looked at: a bit each, as a piece's */
static unsigned int looks[PIECES][PIECE_LINES / 32] __attribute__((aligned(128)));
static struct
{
	struct room room;
	struct piece *pieces;
	unsigned long bytes, lines;            /* of the state, 0: nothing is kept; the lines kept */
	unsigned long rooms, looked_at;
} kept;

/* what the blocks of one round work on */
static struct
{
	unsigned char *state;
	unsigned long bytes;
	struct piece *pieces;
	unsigned char *room;
	int wrong;
} job;
static struct sched_block blocks[PIECES];

/* ---------- lines */

static __inline__ int line_is_zero(unsigned char const *line)
{
	part const *const in = (part const *)line;

	/* (all of it in one question: it is answered the same way nearly every time) */
	return vec_all_eq(vec_or(vec_or(vec_or(in[0], in[1]), vec_or(in[2], in[3])), vec_or(vec_or(in[4], in[5]), vec_or(in[6], in[7]))),
		vec_splat_u32(0));
}

/* the parts added up, and the sums on the way added up: so their order counts */
static __inline__ void line_sum(void const *line, part sums[2])
{
	part const *const in = line;
	unsigned long index;

	for (index = 0; index < LINE_PARTS; index++)
	{
		sums[0] = vec_add(sums[0], in[index]);
		sums[1] = vec_add(sums[1], sums[0]);
	}
}

/* (the target's line is ours before it is written: it is not read from memory first) */
static __inline__ void line_copy(unsigned char *to, unsigned char const *from)
{
	part const *const in = (part const *)from;
	part *const out = (part *)to;
	part const a = in[0], b = in[1], c = in[2], d = in[3], e = in[4], f = in[5], g = in[6], h = in[7];

	FAST_CLEAR_LINE(to);
	out[0] = a, out[1] = b, out[2] = c, out[3] = d, out[4] = e, out[5] = f, out[6] = g, out[7] = h;
}

/* ---------- pieces: each a block for the scheduler */

static unsigned long piece_lines(int index)
{
	unsigned long const left = job.bytes / LINE - index * PIECE_LINES;

	return left < PIECE_LINES ? left : PIECE_LINES;
}

/* which of its lines are not zero, of those that are to be looked at */
static void piece_look(struct sched_block *block, struct sched_thread *self)
{
	int const index = block->first;
	struct piece *const piece = &job.pieces[index];
	unsigned int const *const wanted = looks[index];
	unsigned char const *from = job.state + index * PIECE_LINES * LINE;
	unsigned long word, count = 0;
	int asked = 0;                         /* the lines of this word have been asked for */

	(void)self;
	for (word = 0; word < PIECE_LINES / 32; word++, from += 32 * LINE)
	{
		unsigned int todo = wanted[word], bits = 0, ask;

		if (todo)
		{
			/* (this word's lines, if the one before had none, and the next one's: at most 32 are on their way while these are looked at) */
			for (ask = asked ? 0 : todo; ask; ask &= ~(0x80000000u >> __builtin_clz(ask)))
				FAST_ASK(from + __builtin_clz(ask) * LINE);
			for (ask = word + 1 < PIECE_LINES / 32 ? wanted[word + 1] : 0; ask; ask &= ~(0x80000000u >> __builtin_clz(ask)))
			{
				int const line = __builtin_clz(ask);

				/* (one asked for, one looked at: half a word ahead) */
				FAST_ASK(from + (32 + line) * LINE);
				if (todo)
				{
					unsigned int const one = 0x80000000u >> __builtin_clz(todo);

					if (!line_is_zero(from + __builtin_clz(todo) * LINE))
						bits |= one;
					todo &= ~one;
				}
			}
			for (; todo; todo &= ~(0x80000000u >> __builtin_clz(todo)))
				if (!line_is_zero(from + __builtin_clz(todo) * LINE))
					bits |= 0x80000000u >> __builtin_clz(todo);
			asked = 1;
		}
		else
			asked = 0;
		piece->bits[word] = bits;
		count += __builtin_popcount(bits);
	}
	piece->lines = count;
}

/* those lines, one behind the other from its place in the room on */
static void piece_copy(struct sched_block *block, struct sched_thread *self)
{
	int const index = block->first;
	struct piece *const piece = &job.pieces[index];
	unsigned char const *const from = job.state + index * PIECE_LINES * LINE;
	unsigned char *to = job.room + piece->place * LINE;
	part sums[2] = { vec_splat_u32(0), vec_splat_u32(0) };
	unsigned long word;

	(void)self;
	line_sum(piece->bits, sums);
	for (word = 0; word < PIECE_LINES / 32; word++)
	{
		unsigned char const *const here = from + word * 32 * LINE;
		unsigned int bits, ask;

		/* (the next 32 lines' while these are copied) */
		for (ask = word + 1 < PIECE_LINES / 32 ? piece->bits[word + 1] : 0; ask; ask &= ask - 1)
			FAST_ASK(here + (32 + 31 - __builtin_ctz(ask)) * LINE);
		for (bits = piece->bits[word]; bits; to += LINE)
		{
			int const line = __builtin_clz(bits);

			bits &= ~(0x80000000u >> line);
			line_sum(here + line * LINE, sums);
			line_copy(to, here + line * LINE);
		}
	}
	piece->sums[0] = sums[0], piece->sums[1] = sums[1];
}

/* is it still what was put there? */
static void piece_look_at_sums(struct sched_block *block, struct sched_thread *self)
{
	struct piece const *const piece = &job.pieces[block->first];
	unsigned char const *from = job.room + piece->place * LINE;
	part sums[2] = { vec_splat_u32(0), vec_splat_u32(0) };
	unsigned long line, count = 0, word;

	(void)self;
	for (word = 0; word < PIECE_LINES / 32; word++)
		count += __builtin_popcount(piece->bits[word]);
	if (count != piece->lines || piece->place + count > kept.lines)
	{
		job.wrong = 1;
		return;
	}
	line_sum(piece->bits, sums);
	for (line = 0; line < count; line++, from += LINE)
	{
		FAST_ASK(from + ASKED_AHEAD * LINE);
		line_sum(from, sums);
	}
	if (!vec_all_eq(sums[0], piece->sums[0]) || !vec_all_eq(sums[1], piece->sums[1]))
		job.wrong = 1;
}

/* its lines back to their places, all others cleared */
static void piece_back(struct sched_block *block, struct sched_thread *self)
{
	int const index = block->first;
	struct piece const *const piece = &job.pieces[index];
	unsigned char const *from = job.room + piece->place * LINE;
	unsigned char *to = job.state + index * PIECE_LINES * LINE;
	unsigned long const lines = piece_lines(index);
	unsigned long line;

	(void)self;
	for (line = 0; line < lines; line++, to += LINE)
	{
		if (piece->bits[line / 32] & (0x80000000u >> (line & 31)))
		{
			FAST_ASK(from + ASKED_AHEAD * LINE);
			line_copy(to, from);
			from += LINE;
		}
		else
			FAST_CLEAR_LINE(to);
	}
}

static void every_piece(void (*proc)(struct sched_block *block, struct sched_thread *self))
{
	int const count = (int)((job.bytes / LINE + PIECE_LINES - 1) / PIECE_LINES);
	struct sched_graph graph = { blocks, count };
	int index;

	memset(blocks, 0, count * sizeof(blocks[0]));
	for (index = 0; index < count; index++)
	{
		blocks[index].proc = proc;
		blocks[index].first = index;
		blocks[index].count = 1;
		blocks[index].kind = PACK_KIND;
		blocks[index].cost_ns = 50000;
	}
	if (job_sched_made() < 3)
	{
		for (index = 0; index < count; index++)
			proc(&blocks[index], NULL);
		return;
	}
	job_sched_priorities(&graph);
	job_sched_run(&graph, ONE_THREAD_A_CORE);
}

/* ---------- the whole */

static int room_take(struct room *room, unsigned long bytes)
{
	room->memory = malloc(bytes + LINE);
	if (!room->memory)
		return 0;
	room->lines = (unsigned char *)(((unsigned long)room->memory + LINE - 1) & ~(LINE - 1));
	room->line_count = bytes / LINE;
	room->bytes = bytes + LINE;
	kept.rooms++;
	return 1;
}

int state_pack_room(unsigned long bytes)
{
	return kept.room.memory || room_take(&kept.room, bytes);
}

/* a bit for every line of the state, and none for those that lie wholly in a hole. Returns how many are left */
static unsigned long lines_to_look_at(unsigned long lines, struct state_hole const *holes, int hole_count)
{
	unsigned int *const words = looks[0];
	unsigned long word, count = 0;

	memset(words, 0, sizeof(looks));
	memset(words, 0xFF, lines / 32 * 4);
	if (lines % 32)
		words[lines / 32] = ~(0xFFFFFFFFu >> (lines % 32));
	for (; hole_count > 0; holes++, hole_count--)
	{
		unsigned long line = (holes->from + LINE - 1) / LINE, end = holes->to / LINE;

		end = end < lines ? end : lines;
		for (; line < end && line % 32; line++)
			words[line / 32] &= ~(0x80000000u >> (line % 32));
		for (; line + 32 <= end; line += 32)
			words[line / 32] = 0;
		for (; line < end; line++)
			words[line / 32] &= ~(0x80000000u >> (line % 32));
	}
	for (word = 0; word * 32 < lines; word++)
		count += __builtin_popcount(words[word]);
	return count;
}

int state_pack_keep(void const *state, unsigned long bytes, struct state_hole const *holes, int hole_count)
{
	struct piece *const pieces = kept.pieces == sets[0] ? sets[1] : sets[0];
	struct room room = kept.room;
	unsigned long lines = 0;
	int index;

	if (!bytes || bytes > PIECES * PIECE_LINES * LINE || ((bytes | (unsigned long)state) & (LINE - 1)))
		return 0;
	job.state = (unsigned char *)state, job.bytes = bytes, job.pieces = pieces;
	kept.looked_at = lines_to_look_at(bytes / LINE, holes, hole_count);
	every_piece(piece_look);
	for (index = 0; index * PIECE_LINES < bytes / LINE; index++)
	{
		pieces[index].place = lines;
		lines += pieces[index].lines;
	}
	/* (a quarter more than now: the next checkpoints hold a little more or less, and are to find room) */
	if (lines > room.line_count && !room_take(&room, (lines + lines / 4) * LINE))
		return 0;
	job.room = room.lines;
	every_piece(piece_copy);
	if (room.memory != kept.room.memory)
		free(kept.room.memory);
	kept.room = room, kept.pieces = pieces, kept.bytes = bytes, kept.lines = lines;
	return 1;
}

int state_pack_back(void *state)
{
	if (!kept.bytes || ((unsigned long)state & (LINE - 1)))
		return 0;
	job.state = state, job.bytes = kept.bytes, job.pieces = kept.pieces, job.room = kept.room.lines, job.wrong = 0;
	every_piece(piece_look_at_sums);
	if (job.wrong)
		return 0;
	every_piece(piece_back);
	return 1;
}

void state_pack_size(struct state_pack_size *size)
{
	size->lines = kept.lines, size->room = kept.room.bytes, size->rooms = kept.rooms, size->looked_at = kept.looked_at;
}

unsigned long state_pack_lines_of(unsigned long first, unsigned long count)
{
	unsigned long index, lines = 0;

	for (index = first / PIECE_LINES; index < (first + count) / PIECE_LINES && index * PIECE_LINES < kept.bytes / LINE; index++)
		lines += kept.pieces[index].lines;
	return lines;
}

#endif
