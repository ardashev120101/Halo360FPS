/*
DRAW_GEOMETRY_SLOTS.C

Halo 360 FPS draw-blocks (2026-12-18, HALO_XENON_DRAW_BLOCKS bit 0x8): draw_geometry_slots.h. Why: console job db1
found the particles' blocks waiting 90-133 ms per 10 s on the old
jobs' lock in the a30 cliff fight, taken around every dynamic vertex and triangle call and every texture lookup.

Design ("vertex and triangle memory": V2 per-slot sub-pools with
V3's sizing): each thread that draws while blocks are out (the game's thread and each scheduler loop) has its own
ranges of the pool's vertices (per vertex type), vertex records, triangles and triangle records, on its own 128-byte
lines. A call takes from its ranges without atomics; an empty range is refilled with one compare-and-swap on the
pool's shared counter (rasterizer_xbox_draw_primitives.c), sized from that thread's use in the last window it drew in
less what it used so far (at least the call's need): no fixed size, and what is left unused at the window's end (the
waste, counted) is about the change of use from one window to the next. A refill that does not fit takes the call's
need alone, so the pool is full only when the original would be full counting the waste. And of the vertices no more than
its share of twice as many threads in what the pool has left (2026-12-21: with the particles' groups beside one another a
thread that drew four of them in one window draws one in the next, and c40's fight fills the pool by itself): the fuller
the pool, the smaller the refills, and what is left unused at the end is next to nothing where it would cost a sprite.

360 fit: the hot path is a load and a store on the thread's own line; the shared counters see one lwarx/stwcx. a
refill (a few a window a thread). The records (16 and 12 bytes) of two threads may share a line at a range's edge:
one line a refill, not a call.

Which thread: on the console the hardware thread (processor number; every thread that draws is the only one that
does on its hardware thread: the game's thread on 0, the loops on 1-5), because libxenon's thread-local variables are
a call a use; on the Mac the scheduler's slot (the game's thread outside a block: 0).
*/
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

void platform_log(char const *format, ...);

#include "cseries/cseries.h"
#include "rasterizer/rasterizer.h"
#include "rasterizer/rasterizer_geometry.h"
#include "draw_blocks.h"
#include "draw_parts.h"
#include "draw_geometry_slots.h"
#include "draw_mt_particle_chunks.h"
#include "scheduler/job_sched.h"

/* rasterizer_xbox_draw_primitives.c */
long rasterizer_dynamic_vertices_take(short type, long count, int plant);
long rasterizer_dynamic_vertices_room(short type);
long rasterizer_dynamic_vertex_records_take(long count, int plant);
void rasterizer_dynamic_vertices_place(long record, short type, long first_vertex, long count);
long rasterizer_dynamic_triangles_take(long count, int plant);
long rasterizer_dynamic_triangle_records_take(long count, int plant);
void rasterizer_dynamic_triangles_place(long record, long first_triangle, long count);
void rasterizer_dynamic_geometry_use(long *vertices, long *vertex_limits, long *vertex_records, long *triangles,
	long *triangle_records);

#define KEYS 6
#define TYPES NUMBER_OF_RASTERIZER_VERTEX_TYPES

/* one range: [next, end) of a pool; used and last: this window's and the last drawn window's need */
struct range
{
	long next, end, used, last;
};

/* a hand-out, kept for the checks (bit 0x100): its kind (0..TYPES-1 a vertex type, TYPES triangles), range, record */
struct handed
{
	short kind;
	long first, count, record;
};

#define LOG_ENTRIES (RASTERIZER_MAXIMUM_DYNAMIC_VERTEX_BUFFERS + RASTERIZER_MAXIMUM_DYNAMIC_TRIANGLE_BUFFERS)

/* what there was no room for */
enum { FULL_VERTEX_RECORDS, FULL_VERTICES, FULL_TRIANGLE_RECORDS, FULL_TRIANGLES, FULL_KINDS };

struct key_ranges
{
	unsigned long generation;
	struct range vertices[TYPES], vertex_records, triangles, triangle_records;
	/* counts since the last line (the owner adds, the game's thread takes them with an exchange) */
	unsigned long refills, refill_short, full[FULL_KINDS], calls, wasted;
	struct handed *log;
	long log_count;
} __attribute__((aligned(128)));

static struct key_ranges keys[KEYS];

static struct
{
	int read, on, plant, check;
	volatile unsigned long generation;
	/* the game's thread's: peaks of the pools' use at the join (of the limits), faults */
	long peak_records, peak_triangle_records, peak_triangles, peak_vertices[TYPES], limits[TYPES];
	unsigned long joins, faults, cache_writes, line_at;
} gs;

static void slots_read(void)
{
	gs.read = 1;
	gs.on = draw_blocks_on(DRAW_BLOCKS_GEOMETRY);
	gs.plant = draw_blocks_on(DRAW_BLOCKS_PLANT_GEOMETRY);
	gs.check = draw_blocks_on(DRAW_BLOCKS_CHECK);
	if (gs.on && gs.check)
	{
		int k;

		for (k = 0; k < KEYS; k++)
		{
			keys[k].log = malloc(sizeof(struct handed) * LOG_ENTRIES);
			if (!keys[k].log)
				gs.check = 0;
		}
	}
	if (gs.on)
		platform_log("draw blocks: geometry: each thread's own ranges of the dynamic vertices and triangles while blocks "
			"are out, no lock%s%s", gs.check ? ", checked" : "", gs.plant ? ", PLANTED MISS (shared ranges)" : "");
}

int draw_geometry_slots_active(void)
{
	if (!gs.read)
		slots_read();
	return gs.on && (draw_mt_chunks_active() || draw_parts_out());
}

static inline struct key_ranges *key_get(void)
{
	int key;
#ifdef HALO_XENON
	unsigned int id;

	__asm__ volatile("mfspr %0, 1023" : "=r"(id));
	key = id < KEYS ? (int)id : 0;
#else
	key = job_sched_current_slot();
	if (key < 0 || key >= KEYS)
		key = 0;
#endif
	{
		struct key_ranges *k = &keys[key];
		unsigned long generation = __atomic_load_n(&gs.generation, __ATOMIC_ACQUIRE);

		/* (the first call of this thread in a new window: last window's ranges given up, its use kept as the need) */
		if (k->generation != generation)
		{
			struct range *all[TYPES + 3];
			int r, n = 0;

			for (r = 0; r < TYPES; r++)
				all[n++] = &k->vertices[r];
			all[n++] = &k->vertex_records, all[n++] = &k->triangles, all[n++] = &k->triangle_records;
			for (r = 0; r < n; r++)
			{
				if (all[r]->used)
					all[r]->last = all[r]->used;
				all[r]->used = 0;
				all[r]->next = all[r]->end = 0;
			}
			/* (join_check may look meanwhile: the log is empty before it is this window's) */
			k->log_count = 0;
			__atomic_store_n(&k->generation, generation, __ATOMIC_RELEASE);
		}
		return k;
	}
}

/* `need` from the range, refilled from the pool when short; NONE when the pool has no room */
static long range_take(struct key_ranges *k, struct range *range, long need, long (*take)(long, int), short type,
	int typed)
{
	long first;

	if (range->end - range->next >= need)
	{
		first = range->next;
		range->next += need;
	}
	else
	{
		long want = range->last - range->used, got;

		if (typed)
		{
			long share = rasterizer_dynamic_vertices_room(type) / (2 * KEYS);

			if (want > share)
				want = share;
		}
		if (want < need)
			want = need;
		got = typed ? rasterizer_dynamic_vertices_take(type, want, gs.plant) : take(want, gs.plant);
		if (got == NONE && want > need)
		{
			want = need;
			got = typed ? rasterizer_dynamic_vertices_take(type, want, gs.plant) : take(want, gs.plant);
			__atomic_add_fetch(&k->refill_short, 1, __ATOMIC_RELAXED);
		}
		if (got == NONE)
			return NONE;
		__atomic_add_fetch(&k->wasted, (unsigned long)(range->end - range->next), __ATOMIC_RELAXED);
		__atomic_add_fetch(&k->refills, 1, __ATOMIC_RELAXED);
		first = got;
		range->next = got + need;
		range->end = got + want;
	}
	range->used += need;
	return first;
}

static void log_handed(struct key_ranges *k, short kind, long first, long count, long record)
{
	if (gs.check && k->log && k->log_count < LOG_ENTRIES)
	{
		struct handed *entry = &k->log[k->log_count];

		/* (whole before it is counted: join_check may look while the drawing's parts still take ranges) */
		entry->kind = kind, entry->first = first, entry->count = count, entry->record = record;
		__atomic_store_n(&k->log_count, k->log_count + 1, __ATOMIC_RELEASE);
	}
}

long draw_geometry_slots_vertices_new(short type, long count)
{
	struct key_ranges *k;
	long record, first;

	if (count <= 0 || type < 0 || type >= TYPES)
		return NONE;
	k = key_get();
	__atomic_add_fetch(&k->calls, 1, __ATOMIC_RELAXED);
	record = range_take(k, &k->vertex_records, 1, rasterizer_dynamic_vertex_records_take, 0, 0);
	first = record == NONE ? NONE : range_take(k, &k->vertices[type], count, NULL, type, 1);
	if (first == NONE)
	{
		__atomic_add_fetch(&k->full[record == NONE ? FULL_VERTEX_RECORDS : FULL_VERTICES], 1, __ATOMIC_RELAXED);
		return NONE;
	}
	rasterizer_dynamic_vertices_place(record, type, first, count);
	log_handed(k, type, first, count, record);
	return record;
}

long draw_geometry_slots_triangles_new(long count)
{
	struct key_ranges *k;
	long record, first;

	if (count <= 0)
		return NONE;
	k = key_get();
	__atomic_add_fetch(&k->calls, 1, __ATOMIC_RELAXED);
	record = range_take(k, &k->triangle_records, 1, rasterizer_dynamic_triangle_records_take, 0, 0);
	first = record == NONE ? NONE : range_take(k, &k->triangles, count, rasterizer_dynamic_triangles_take, 0, 0);
	if (first == NONE)
	{
		__atomic_add_fetch(&k->full[record == NONE ? FULL_TRIANGLE_RECORDS : FULL_TRIANGLES], 1, __ATOMIC_RELAXED);
		return NONE;
	}
	rasterizer_dynamic_triangles_place(record, first, count);
	log_handed(k, TYPES, first, count, record);
	return record;
}

void draw_geometry_slots_window_begin(void)
{
	if (!gs.read)
		slots_read();
	if (gs.on)
		__atomic_add_fetch(&gs.generation, 1, __ATOMIC_RELEASE);
}

static void geometry_fault(const char *what, long a, long b)
{
	gs.faults++;
	if (gs.faults <= 20)
		platform_log("draw blocks: geometry: FAULT: %s (%ld, %ld)", what, a, b);
}

static int handed_order(const void *x, const void *y)
{
	const struct handed *a = x, *b = y;

	if (a->kind != b->kind)
		return a->kind < b->kind ? -1 : 1;
	return a->first < b->first ? -1 : a->first > b->first;
}

static int record_order(const void *x, const void *y)
{
	const struct handed *a = x, *b = y;
	int a_kind = a->kind == TYPES, b_kind = b->kind == TYPES;

	if (a_kind != b_kind)
		return a_kind < b_kind ? -1 : 1;
	return a->record < b->record ? -1 : a->record > b->record;
}

/* (bit 0x100) every range handed out this window by any thread: no two overlap, no record given twice */
static void join_check(void)
{
	static struct handed *all;
	long count = 0, i;
	int key;

	if (!all)
		all = malloc(sizeof(struct handed) * LOG_ENTRIES * KEYS);
	if (!all)
		return;
	for (key = 0; key < KEYS; key++)
	{
		long here;

		if (__atomic_load_n(&keys[key].generation, __ATOMIC_ACQUIRE) != gs.generation)
			continue;
		here = __atomic_load_n(&keys[key].log_count, __ATOMIC_ACQUIRE);
		memcpy(all + count, keys[key].log, sizeof(struct handed) * (size_t)here);
		count += here;
	}
	qsort(all, (size_t)count, sizeof(struct handed), handed_order);
	for (i = 1; i < count; i++)
		if (all[i].kind == all[i - 1].kind && all[i].first < all[i - 1].first + all[i - 1].count)
			geometry_fault("two threads were given overlapping ranges (kind, first)", all[i].kind, all[i].first);
	qsort(all, (size_t)count, sizeof(struct handed), record_order);
	for (i = 1; i < count; i++)
		if ((all[i].kind == TYPES) == (all[i - 1].kind == TYPES) && all[i].record == all[i - 1].record)
			geometry_fault("a record was given twice (triangles?, record)", all[i].kind == TYPES, all[i].record);
}

void draw_geometry_slots_join(void)
{
	long vertices[TYPES], records, triangles, triangle_records;
	int type;

	if (!gs.on)
		return;
	gs.joins++;
	if (gs.check)
		join_check();
	rasterizer_dynamic_geometry_use(vertices, gs.limits, &records, &triangles, &triangle_records);
	if (records > gs.peak_records)
		gs.peak_records = records;
	if (triangles > gs.peak_triangles)
		gs.peak_triangles = triangles;
	if (triangle_records > gs.peak_triangle_records)
		gs.peak_triangle_records = triangle_records;
	for (type = 0; type < TYPES; type++)
		if (vertices[type] > gs.peak_vertices[type])
			gs.peak_vertices[type] = vertices[type];
}

void draw_geometry_slots_cache_write(const void *asker)
{
	gs.cache_writes++;
	if (gs.cache_writes <= 5)
		platform_log("draw blocks: geometry: FAULT: the texture cache changed by the game's thread while blocks read it "
			"without the lock (%lu), asked for by %p; particles' blocks out %d, parts out %d", gs.cache_writes, asker,
			draw_mt_chunks_active(), draw_parts_out());
}

void draw_geometry_slots_line(void)
{
	char text[240];
	unsigned long refills = 0, refill_short = 0, full[FULL_KINDS] = { 0 }, calls = 0, wasted = 0;
	int key, at = 0, type, kind;

	if (!gs.on)
		return;
	for (key = 0; key < KEYS; key++)
	{
		unsigned long r = __atomic_exchange_n(&keys[key].refills, 0, __ATOMIC_RELAXED);
		unsigned long c = __atomic_exchange_n(&keys[key].calls, 0, __ATOMIC_RELAXED);

		refills += r, calls += c;
		refill_short += __atomic_exchange_n(&keys[key].refill_short, 0, __ATOMIC_RELAXED);
		for (kind = 0; kind < FULL_KINDS; kind++)
			full[kind] += __atomic_exchange_n(&keys[key].full[kind], 0, __ATOMIC_RELAXED);
		wasted += __atomic_exchange_n(&keys[key].wasted, 0, __ATOMIC_RELAXED);
		if (c)
			at += snprintf(text + at, sizeof(text) - (size_t)at, " %d:%lu/%lu", key, c, r);
		if (at >= (int)sizeof(text))
			break;
	}
	/* (what cannot be must stand in the line's first piece: a line is cut at some 250 characters) */
	platform_log("draw blocks: geometry: pool full %lu (vertex records %lu, vertices %lu, triangle records %lu, triangles %lu), faults %lu, "
		"cache writes beside %lu", full[0] + full[1] + full[2] + full[3], full[FULL_VERTEX_RECORDS], full[FULL_VERTICES],
		full[FULL_TRIANGLE_RECORDS], full[FULL_TRIANGLES], gs.faults, gs.cache_writes);
	platform_log("draw blocks: geometry: %lu joins; calls %lu, refills %lu (by thread, calls/refills:%s); refills cut to "
		"the need %lu, items left unused %lu", gs.joins, calls, refills, at ? text : " none", refill_short, wasted);
	at = 0;
	for (type = 0; type < TYPES && at < (int)sizeof(text); type++)
		if (gs.peak_vertices[type])
			at += snprintf(text + at, sizeof(text) - (size_t)at, " type %d %ld/%ld;", type, gs.peak_vertices[type],
				gs.limits[type]);
	platform_log("draw blocks: geometry: peak use at a join: vertex records %ld/%d, triangles %ld/%d, triangle records "
		"%ld/%d, vertices%s", gs.peak_records, RASTERIZER_MAXIMUM_DYNAMIC_VERTEX_BUFFERS, gs.peak_triangles,
		RASTERIZER_MAXIMUM_DYNAMIC_TRIANGLES, gs.peak_triangle_records, RASTERIZER_MAXIMUM_DYNAMIC_TRIANGLE_BUFFERS,
		at ? text : " none");
	gs.joins = 0;
	gs.peak_records = gs.peak_triangles = gs.peak_triangle_records = 0;
	memset(gs.peak_vertices, 0, sizeof(gs.peak_vertices));
}
