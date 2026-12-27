/*
DRAW_PARTS.C

Halo 360 FPS (2026-12-21): draw_parts.h, on the console. The parts of the window being drawn, handed out as blocks of the
frame's graph in groups: what comes first in the picture, those that fill the transparent queue, which the game's thread
waits for in the middle of the window, and the others. The recording itself (a list for each part, the console's writer for each thread) is
xbox360/graphics/xenon_d3d_direct.inl's.
*/
#ifdef HALO_XENON
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "draw_parts.h"
#include "draw_reads.h"
#include "draw_recorder.h"
#include "scheduler/job_sched.h"

void platform_log(char const *format, ...);
void draw_mt_chunks_wait(void);         /* draw_mt_particle_chunks.c: the particles' blocks done, if they are out */
extern void *memalign(size_t alignment, size_t bytes);

/* ---------- xbox360/graphics/xenon_d3d_direct.inl */

struct xenon_part;
struct xenon_gpu_part { int hiz_live; };
int xenon_d3d_recorder_ready(int slot);
int xenon_d3d_room_for_parts(void);
struct xenon_part *xenon_d3d_part_new(void);
void xenon_d3d_part_place(struct xenon_part *part);
void xenon_d3d_part_empty(struct xenon_part *part);
void xenon_d3d_part_begin(struct xenon_part *part, int slot);
void xenon_d3d_part_state(struct xenon_gpu_part *state);
void xenon_d3d_part_end(int slot, const struct xenon_gpu_part *before);
void xenon_d3d_part_done(struct xenon_part *part);
void xenon_d3d_list_written(void);
/* (every draw made both ways and compared: the tests' alone) */
#define xenon_d3d_checking_draws() 0
#define xenon_d3d_part_check(stretch, begins, first) ((void)0)

/* ---------- the drawing code's own state, file by file (draw_recorder.h) */

typedef void (*recorder_copy)(struct draw_recorder_copy *copy);
void d3d8_recorder_copy(struct draw_recorder_copy *copy);
void mcc_environment_recorder_copy(struct draw_recorder_copy *copy);
void halo_common_recorder_copy(struct draw_recorder_copy *copy);
void rasterizer_recorder_copy(struct draw_recorder_copy *copy);
void rasterizer_xbox_recorder_copy(struct draw_recorder_copy *copy);
void rasterizer_models_recorder_copy(struct draw_recorder_copy *copy);
void rasterizer_decals_recorder_copy(struct draw_recorder_copy *copy);
void rasterizer_shadows_recorder_copy(struct draw_recorder_copy *copy);
void rasterizer_environment_recorder_copy(struct draw_recorder_copy *copy);
void rasterizer_vertex_shaders_recorder_copy(struct draw_recorder_copy *copy);
void rasterizer_transparent_geometry_recorder_copy(struct draw_recorder_copy *copy);
static const recorder_copy owners[] = {
	d3d8_recorder_copy, mcc_environment_recorder_copy, halo_common_recorder_copy, rasterizer_recorder_copy,
	rasterizer_xbox_recorder_copy, rasterizer_models_recorder_copy, rasterizer_decals_recorder_copy,
	rasterizer_shadows_recorder_copy, rasterizer_environment_recorder_copy, rasterizer_vertex_shaders_recorder_copy,
	rasterizer_transparent_geometry_recorder_copy };

/* (what the owners name, all together: 11 KB, said in the line at the first parts) */
#define STATE_BYTES 16384ul

/* ---------- the window's parts */

#define PARTS 120
#define SCHED_KIND 12                 /* the parts' measured cost in the scheduler's lines */
/* (beside: DRAW_PARTS_BESIDE; first: DRAW_PARTS_FIRST; later: made after the others were handed out, draw_parts_hand_out) */
enum { GROUP_BESIDE, GROUP_FIRST, GROUP_QUEUE, GROUP_OTHERS, GROUP_LATER, GROUPS };

struct part
{
	draw_part_proc proc;
	long first, count;
	int kind, group;
	unsigned long cost_ns;
	struct xenon_part *list;            /* NULL: there was none left; recorded in its place */
	unsigned long ran_ns;               /* (its thread's, read once it is done) */
	int missed;                         /* a texture was not there (draw_parts_may_load): recorded again at the window's end */
};

static const char *const kind_names[NUMBER_OF_DRAW_PART_KINDS] = { "sky", "weapon in hand", "objects", "lightmaps", "flares' tests", "shadows",
	"lights", "decals light", "decals alpha tested", "structure", "decals primary", "decals secondary", "lights specular",
	"structure specular", "structure transparent", "fog", "transparent", "flares", "HUD" };
/* (the check mode: the game's thread's own drawing after a kind's parts) */
static const char *const after_names[NUMBER_OF_DRAW_PART_KINDS] = { "after sky", "after the weapon in hand",
	"after objects", "after lightmaps", "after the flares' tests",
	"after shadows", "after lights", "after decals light", "after decals alpha tested", "after structure", "after decals primary",
	"after decals secondary", "after lights specular", "after structure specular", "after structure transparent",
	"after fog (water, detail objects)", "after transparent (the fog screen)", "after the flares (the sun's glow, a scope's mask)",
	"after the HUD (the window's rest)" };

static struct
{
	int ready;                          /* 0 not asked, 1 every thread can record, -1 not */
	int active;                         /* from draw_parts_begin to draw_parts_end */
	int used;                           /* the last window was drawn in parts (draw_parts_used) */
	int in_order;                       /* (the check mode) the parts are recorded where they are placed, by the game's thread */
	volatile int out;                   /* handed out, not all done yet */
	struct part parts[PARTS];
	int count, groups_out;              /* the groups before this one are handed out */
	unsigned long kinds;                /* those that have parts, a bit each */
	struct sched_block blocks[GROUPS][PARTS];
	int block_count[GROUPS], sched_group[GROUPS];
	unsigned char *start, *own;         /* the state every part begins with; the game's thread's while it records a part */
	unsigned char *outside;             /* and while it draws one that has no list where it stands: in that it may record another, below */
	int without_place;                  /* parts with a list that have no place in the picture yet */
	/* the last window's: each kind's time in all; a part's own overhead, a running mean */
	unsigned long kind_ns[NUMBER_OF_DRAW_PART_KINDS];
	unsigned long overhead_ns;
	/* since the last line */
	struct
	{
		unsigned long windows, in_place, parts, kind_parts[NUMBER_OF_DRAW_PART_KINDS], by_caller, wait_ns[GROUPS], no_list, again;
		unsigned long long kind_ns[NUMBER_OF_DRAW_PART_KINDS];
	} counts;
	unsigned long line_at;
} dp;

static __thread int recording_part;     /* this thread records a part: 1 the game's thread, 2 another */
static __thread struct part *part_now;  /* and which */
static int recording_again;             /* (the game's thread, every part done) one is recorded a second time */
static struct part *part_in_place;      /* (the game's thread) this one had no list and is drawn where it stands */
static int placed;                      /* (the game's thread) the kinds before this one have their place in the window */

int draw_parts_out(void) { return dp.out; }
int draw_part_now(void) { return recording_part != 0; }
int draw_part_beside(void) { return recording_part == 2; }
int draw_part_again(void) { return recording_again && recording_part; }
int draw_part_missed(void) { return recording_part && !recording_again && part_now && part_now->missed; }

unsigned long draw_parts_order(void)
{
	struct part const *const part = recording_part ? part_now : part_in_place;

	return part ? (unsigned long)(part->kind + 1) << 8 | (unsigned long)(part - dp.parts) : (unsigned long)placed << 8 | 255ul;
}

int draw_parts_may_load(void)
{
	if (recording_part && !recording_again && !dp.in_order)
	{
		part_now->missed = 1;
		return 0;
	}
	if (!recording_part)
		draw_parts_finish();
	draw_mt_chunks_wait();
	return 1;
}
unsigned long draw_parts_kind_ns(int kind) { return dp.kind_ns[kind]; }

unsigned long draw_parts_now_ns(void)
{
	unsigned int now;

	__asm__ volatile("mftbl %0" : "=r"(now));
	/* (a tick of the time base is 20.05 ns: 49,875,000 a second; differences are taken over less than a second) */
	return (unsigned long)(((unsigned long long)now * 20531ull) >> 10);
}

/* (the time base's lower half goes round every 86 seconds: a stretch across that is counted as none) */
static unsigned long since(unsigned long began)
{
	const unsigned long ns = draw_parts_now_ns() - began;

	return ns < 1000000000ul ? ns : 0;
}

static void state_copy(unsigned char *room, int load)
{
	struct draw_recorder_copy copy = { room, STATE_BYTES, load, 0 };
	unsigned int index;

	for (index = 0; index < sizeof(owners) / sizeof(owners[0]); index++)
		owners[index](&copy);
	if (copy.short_of_room)
	{
		static int said;

		if (!said++)
			platform_log("draw parts: FAULT: %lu bytes are too few for the drawing's state", STATE_BYTES);
	}
}

/* ---------- recording one, on whichever thread */

static void part_record(struct part *part, int slot)
{
	const unsigned long began = draw_parts_now_ns();
	unsigned long from, ran, whole;
	struct xenon_gpu_part before = { 0 };

	if (!slot)
	{
		state_copy(dp.own, 0);
		xenon_d3d_part_state(&before);
	}
	recording_part = slot ? 2 : 1;
	part_now = part;
	xenon_d3d_part_begin(part->list, slot);
	state_copy(dp.start, 1);
	draw_reads_drawing(1);
	xenon_d3d_pass(kind_names[part->kind]);
	if (dp.in_order)
		xenon_d3d_part_check(kind_names[part->kind], 1, 0);
	from = draw_parts_now_ns();
	part->proc(part->first, part->count);
	ran = since(from);
	if (dp.in_order)
		xenon_d3d_part_check(NULL, 0, 0);
	draw_reads_drawing(0);
	xenon_d3d_part_end(slot, &before);
	/* (the GPU may have it while the others are still being recorded: xenon_list_gate.h. Not one that will be recorded
	again, draw_parts_end) */
	if (!part->missed)
		xenon_d3d_part_done(part->list);
	recording_part = 0;
	if (!slot)
		state_copy(dp.own, 1);
	part->ran_ns = ran;
	/* (each thread's last overhead weighs an eighth: lost now and then to another's at the same moment, which is as good) */
	whole = since(began);
	if (whole >= ran)
		dp.overhead_ns += (whole - ran) / 8 - dp.overhead_ns / 8;
	if (!slot)
		dp.counts.by_caller++;
}

static void part_block(struct sched_block *block, struct sched_thread *self)
{
	part_record(block->data, job_sched_slot(self));
}

/* (a block hangs, job_sched_on_hang) which part it is */
static void part_hang_line(const struct sched_block *block, int slot)
{
	if (block && block->proc == part_block)
	{
		const struct part *part = block->data;

		platform_log("draw parts: thread %d records the window's part %d of %d: %s, %ld items from %ld on", slot, (int)(part - dp.parts) + 1,
			dp.count, kind_names[part->kind], part->count, part->first);
	}
}

/* ---------- the game's thread */

static int parts_ready(void)
{
	int slot;

	if (!dp.start)
		dp.start = memalign(128, STATE_BYTES);
	if (!dp.own)
		dp.own = memalign(128, STATE_BYTES);
	if (!dp.outside)
		dp.outside = memalign(128, STATE_BYTES);
	if (!dp.start || !dp.own || !dp.outside)
		return 0;
	for (slot = 0; slot < job_sched_made(); slot++)
		if (!xenon_d3d_recorder_ready(slot))
			return 0;
	return 1;
}

int draw_parts_used(void) { return dp.used; }

int draw_parts_begin(void)
{
	const int check = xenon_d3d_checking_draws();

	dp.used = 0;
	if (dp.active || recording_part || (!check && (job_sched_made() < 2 || !job_sched_frame_is_open())))
		return 0;
	if (!dp.ready)
	{
		struct draw_recorder_copy copy;
		unsigned int index;

		dp.ready = parts_ready() ? 1 : -1;
		job_sched_on_hang(part_hang_line);
		memset(&copy, 0, sizeof(copy));
		copy.at = dp.start;
		copy.left = STATE_BYTES;
		if (dp.ready > 0)
			for (index = 0; index < sizeof(owners) / sizeof(owners[0]); index++)
				owners[index](&copy);
		platform_log("draw parts: %s; each begins with %lu bytes of the drawing's state%s", dp.ready > 0 ?
			"the drawing passes are recorded by several threads" : "NOT: no memory", STATE_BYTES - copy.left,
			check ? "; recorded in their order by the game's thread, and checked (HALO_XENON_DIRECT_CHECK=1)" : "");
	}
	if (dp.ready < 0)
		return 0;
	if (!check && !xenon_d3d_room_for_parts())
	{
		dp.counts.in_place++;
		return 0;
	}
	state_copy(dp.start, 0);
	dp.active = dp.used = 1;
	placed = 0;
	dp.in_order = check;
	dp.count = dp.groups_out = dp.without_place = 0;
	dp.kinds = 0;
	memset(dp.sched_group, 0, sizeof(dp.sched_group));
	return 1;
}

void draw_part_add(int kind, draw_part_proc proc, long first, long count, unsigned long cost_ns)
{
	struct part *part;

	dp.kinds |= 1ul << kind;
	if (dp.count == PARTS)
	{
		/* (no more places: joined to the last one of its kind when it goes on from there, else a fault) */
		part = &dp.parts[PARTS - 1];
		if (part->kind == kind && part->proc == proc && part->first + part->count == first)
			part->count += count;
		else
			platform_log("draw parts: FAULT: more than %d parts, %s items %ld to %ld are not drawn", PARTS, kind_names[kind], first,
				first + count - 1);
		return;
	}
	part = &dp.parts[dp.count++];
	part->proc = proc;
	part->first = first;
	part->count = count;
	part->kind = kind;
	part->group = dp.groups_out >= GROUP_LATER ? GROUP_LATER : DRAW_PARTS_BESIDE >> kind & 1 ? GROUP_BESIDE :
		DRAW_PARTS_FIRST >> kind & 1 ? GROUP_FIRST : DRAW_PARTS_QUEUE >> kind & 1 ? GROUP_QUEUE : GROUP_OTHERS;
	part->cost_ns = cost_ns;
	part->ran_ns = 0;
	part->missed = 0;
	part->list = xenon_d3d_part_new();
	if (part->list)
		dp.without_place++;
	else
		dp.counts.no_list++;
}

/* how long a part should be: long enough that what it costs besides its own work is a twentieth of it, and at least an
eighth of each thread's share of all the parts, so that a kind is not cut finer than helps. (Until a part's own cost has
been measured, it is taken for 10 us: 16 to 23 were measured on the console, 2026-12-21) */
unsigned int draw_parts_target_ns(void)
{
	unsigned long all = 0, target = (dp.overhead_ns ? dp.overhead_ns : 10000ul) * SCHED_OVERHEAD_SHARE;
	int kind, made = job_sched_made();

	for (kind = 0; kind < NUMBER_OF_DRAW_PART_KINDS; kind++)
		all += dp.kind_ns[kind];
	if (made > 1 && target < all / (unsigned long)(made * 8))
		target = all / (unsigned long)(made * 8);
	return (unsigned int)target;
}

void draw_parts_cut(int kind, draw_part_proc proc, const unsigned int *cost_ns, int count)
{
	static struct sched_range ranges[PARTS];
	/* (places are kept for a part of every kind; past the room the rest of the items is one part, job_sched_cut) */
	const int left = PARTS - NUMBER_OF_DRAW_PART_KINDS - dp.count, most = left < 1 ? 1 : left > PARTS / 3 ? PARTS / 3 : left;
	int made, index;

	dp.kinds |= 1ul << kind;
	made = job_sched_cut(cost_ns, count, draw_parts_target_ns(), ranges, most);
	for (index = 0; index < made; index++)
		draw_part_add(kind, proc, ranges[index].first, ranges[index].count, ranges[index].cost_ns);
}

/* the parts of the groups from..to - 1, made since those were last handed out */
static void groups_hand_out(int from, int to)
{
	int index, group;

	memset(&dp.block_count[from], 0, sizeof(dp.block_count[0]) * (size_t)(to - from));
	for (index = 0; index < dp.count; index++)
	{
		struct part *part = &dp.parts[index];
		struct sched_block *block;

		if (!part->list || part->group < from || part->group >= to)
			continue;
		block = &dp.blocks[part->group][dp.block_count[part->group]++];
		memset(block, 0, sizeof(*block));
		block->proc = part_block;
		block->data = part;
		block->first = (int)part->first;
		block->count = (int)part->count;
		block->kind = SCHED_KIND;
		block->cost_ns = (unsigned int)part->cost_ns;
	}
	dp.out = 1;
	for (group = from; group < to; group++)
	{
		struct sched_graph graph = { dp.blocks[group], dp.block_count[group] };

		if (!graph.count)
			continue;
		job_sched_priorities(&graph);
		dp.sched_group[group] = job_sched_frame_add(&graph, -1);
		if (!dp.sched_group[group])
			job_sched_frame_inline(&graph);   /* (no room in the frame's graph: recorded here, in order) */
	}
}

void draw_parts_hand_out_beside(void)
{
	if (!dp.in_order)
		groups_hand_out(GROUP_BESIDE, GROUP_BESIDE + 1);
	dp.groups_out = GROUP_FIRST;
}

void draw_parts_hand_out_first(void)
{
	if (dp.in_order)
		xenon_d3d_part_check("the game's thread at the parts' beginning", 1, 1);
	else
		groups_hand_out(GROUP_FIRST, GROUP_FIRST + 1);
	dp.groups_out = GROUP_QUEUE;
}

void draw_parts_hand_out(void)
{
	/* (the next lot: the transparent queue's, the others, and then the window's later parts, draw_parts.h) */
	const int from = dp.groups_out >= GROUP_LATER ? GROUP_LATER : dp.groups_out;

	if (!dp.in_order)
		groups_hand_out(from, from + 1);
	dp.groups_out = from + 1;
}

int draw_parts_place(int kind)
{
	int index;

	if (!dp.active || !(dp.kinds >> kind & 1))
		return 0;
	if (dp.in_order)
		xenon_d3d_part_check(NULL, 0, 0);
	for (index = 0; index < dp.count; index++)
	{
		struct part *part = &dp.parts[index];

		if (part->kind != kind)
			continue;
		if (part->list)
		{
			if (dp.in_order)
				part_record(part, 0);
			xenon_d3d_part_place(part->list);
			dp.without_place--;
		}
		else
		{
			/* (no list for it: into the frame's own, here, from the same state. The state outside it has a room of its own: when the part
			asks for a texture that is not there, this thread waits for the others (draw_parts_may_load) and may record one of them
			meanwhile, whose own end would put back the state from the middle of this one: the rest of the window was then drawn with
			it. Found by a review, 2026-12-23) */
			const unsigned long began = draw_parts_now_ns();

			state_copy(dp.outside, 0);
			state_copy(dp.start, 1);
			part_in_place = part;
			part->proc(part->first, part->count);
			part_in_place = NULL;
			state_copy(dp.outside, 1);
			part->ran_ns = since(began);
		}
	}
	placed = kind + 1;
	if (dp.in_order)
		xenon_d3d_part_check(after_names[kind], 1, 0);
	return 1;
}

void draw_parts_show(void)
{
	if (dp.active)
		xenon_d3d_list_written();
}

static void group_wait(int group)
{
	const unsigned long began = draw_parts_now_ns();

	if (!dp.sched_group[group])
		return;
	/* (what this thread has drawn so far, and the parts' places, can go to the GPU meanwhile) */
	xenon_d3d_list_written();
	/* (each try says a FAULT line when no block of the frame was done for two seconds. The frame cannot go on without its
	parts: what they write is about to be handed to the GPU) */
	while (!job_sched_frame_wait(dp.sched_group[group], 0))
		;
	dp.sched_group[group] = 0;
	dp.counts.wait_ns[group] += since(began);
}

void draw_parts_wait(unsigned long kinds)
{
	if (!dp.active)
		return;
	if (kinds & DRAW_PARTS_BESIDE)
		group_wait(GROUP_BESIDE);
	if (kinds & (DRAW_PARTS_FIRST | DRAW_PARTS_QUEUE))
		group_wait(GROUP_FIRST);
	if (kinds & DRAW_PARTS_QUEUE)
		group_wait(GROUP_QUEUE);
	if (kinds & ~(DRAW_PARTS_QUEUE | DRAW_PARTS_BESIDE))
	{
		group_wait(GROUP_OTHERS);
		group_wait(GROUP_LATER);
	}
}

int draw_parts_without_place(void) { return dp.active && dp.without_place > 0; }

int draw_parts_finish(void)
{
	if (recording_part)
		return 0;
	draw_parts_wait(~0ul);
	dp.out = 0;
	return 1;
}

void draw_parts_end(void)
{
	unsigned long kind_ns[NUMBER_OF_DRAW_PART_KINDS] = { 0 };
	int index;

	if (!dp.active)
		return;
	if (dp.in_order)
		xenon_d3d_part_check(NULL, 0, 0);
	draw_parts_finish();
	/* (those that found a texture missing: the same commands again into the same place of the frame, and now it is loaded) */
	recording_again = 1;
	for (index = 0; index < dp.count; index++)
		if (dp.parts[index].missed && dp.parts[index].list)
		{
			xenon_d3d_part_empty(dp.parts[index].list);
			dp.parts[index].missed = 0;
			part_record(&dp.parts[index], 0);
			dp.counts.again++;
		}
	recording_again = 0;
	for (index = 0; index < dp.count; index++)
	{
		kind_ns[dp.parts[index].kind] += dp.parts[index].ran_ns;
		dp.counts.kind_parts[dp.parts[index].kind]++;
	}
	for (index = 0; index < NUMBER_OF_DRAW_PART_KINDS; index++)
	{
		if (dp.kinds >> index & 1)
			dp.kind_ns[index] = kind_ns[index];
		dp.counts.kind_ns[index] += kind_ns[index];
	}
	dp.counts.windows++;
	dp.counts.parts += (unsigned long)dp.count;
	dp.active = 0;
}

void draw_parts_line(void)
{
	const unsigned long now = (unsigned long)time(NULL);
	char text[240];
	int kind, at = 0, lines = 0;
	double windows;

	if (!dp.line_at)
		dp.line_at = now;
	if (now - dp.line_at < 10 || !dp.counts.windows)
		return;
	windows = (double)dp.counts.windows;
	platform_log("draw parts: %lu windows, %lu more drawn in order for want of room; %.1f parts each, %.1f by the game's thread, "
		"%.1f us besides its work each; the game's thread waited %.0f us for the queue's, %.0f us for the others and %.0f us for those beside "
		"the window (the HUD); %lu had no list, %lu recorded again for a texture",
		dp.counts.windows, dp.counts.in_place, dp.counts.parts / windows, dp.counts.by_caller / windows, dp.overhead_ns / 1000.0,
		(dp.counts.wait_ns[GROUP_FIRST] + dp.counts.wait_ns[GROUP_QUEUE]) / windows / 1000.0, (dp.counts.wait_ns[GROUP_OTHERS] + dp.counts.wait_ns[GROUP_LATER]) / windows / 1000.0,
		dp.counts.wait_ns[GROUP_BESIDE] / windows / 1000.0, dp.counts.no_list,
		dp.counts.again);
	for (kind = 0; kind < NUMBER_OF_DRAW_PART_KINDS; kind++)
	{
		if (dp.counts.kind_parts[kind])
			at += snprintf(text + at, sizeof(text) - (size_t)at, "%s%s %.0f/%.1f", at ? ", " : "", kind_names[kind],
				(double)dp.counts.kind_ns[kind] / windows / 1000.0, dp.counts.kind_parts[kind] / windows);
		if (at > 150 || (at && kind == NUMBER_OF_DRAW_PART_KINDS - 1))
		{
			platform_log("draw parts: us/parts a window%s: %s", lines++ ? ", more" : "", text);
			at = 0;
		}
	}
	memset(&dp.counts, 0, sizeof(dp.counts));
	dp.line_at = now;
}
#endif
