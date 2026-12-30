/*
DRAW_MT_PARTICLE_CHUNKS.C

Halo 360 FPS draw-blocks (2026-12-16 as the job system's first user; since 2026-12-19 blocks of the frame's graph only,
HALO_XENON_DRAW_BLOCKS bit 0x4, draw_blocks.h): render_window's particles pass (weather, particles, particle systems,
contrails) in chunks, one fixed graph a window made on the game's thread at the hand-over (job_sched.h's
job_sched_frame_*; nothing is added from inside a block):
  - "weather", then "particle systems": the pass's only users of the local random numbers, in that order, as a single
    thread draws them (render_particles and the contrails draw none);
  - the "particle groups" chunks (PARTICLE_CHUNKS, after "particle gather"), beside one another and those two.
    build_sprite drops a sprite over half the screen once 11 were counted before it in the window: each of these blocks
    counts from the window's start, and those one count would have dropped are taken back at the join
    (draw_big_sprites.h, since 2026-12-21; until then all of them were a chain, 3.5 to 4.3 ms of a picture in c40's
    fight, and the game's thread stood 1.2 to 2.5 of them);
  - "particle gather": render_particles_gather into the shared list (visible particles, sorted, grouped), then cuts
    the groups into the chunks' ranges by what they cost (cut_even.h); a chunk left empty runs and makes nothing. What the
    groups write to their shaders is written at the join, in the groups' order (render_particles_shaders). A group dearer than
    a chunk's share is cut itself, and its pieces are made one set again at the join (sprite_set_pieces.h, 2026-12-25). Until 2026-12-22
    each wrote it itself, so groups of one definition were never parted: in Keyes' fights two of the four chunks were empty
    and the picture waited 2 to 4 ms for the longest; and the gather, 1.5 ms before any chunk could begin, lit the new
    particles one by one, which the chunks do now;
  - "contrails": the contrails cut by their points at the hand-over, each chunk a range of the data array, beside the
    chain and each other (no sprites, no random numbers).
The pass's order is kept by the staging slots: each chunk's transparent groups are staged in its slot
(rasterizer_transparent_geometry.c) and added at the join slot by slot: weather, particles' chunks in order, systems,
contrails' chunks in order, the order a single thread makes them in. Particle deletes and the sprite counters are per
chunk and joined in the same order. The texture cache and the dynamic vertices and triangles: with bit 0x8 each
thread's own ranges and the drawn lookups' lists (draw_geometry_slots.c); without it the shared pieces' lock
(draw_mt_particles.c's draw_mt_shared_enter).

Handed over in two (2026-12-22): the weather, the systems after it and the contrails at the window's beginning, as soon as its
camera stands (the cameras copied then: draw_view.h): they read nothing that the window makes, and the weather is one long
block (Two Betrayals' snow, 3.3 ms), at which the game's thread stood when it began last; the gather and the particle groups
when the particles are where they belong (render_window_start_particles). So the blocks run beside render_window's passes from
the weapon in the player's hands to game_engine_post_rasterize_objects; the pass audit found what they share with those passes and
draw_mt_particles.c's paths keep each apart. Run in place instead (counted):
the profiler on, a first-person particle while the view-model projection would apply, blocks that came too late for their
join (until their frame is closed: draw_mt_chunks_frame_end).

Checks every frame (counted, named in the line): the cameras' copy against the real ones where the pass stands; every
chunk run once; a chunk other than weather+systems drawing a local random number; a Direct3D call from a chunk. With bit 0x100 the joined groups' hash every 25th tick, and the pass run in its
place logs the same.
(The job system's backend, HALO_XENON_JOBS*, its weather in parts and its diagnostics went with it, 2026-12-19.)
*/
#include "draw_reads.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

void platform_log(char const *format, ...);

#include "cseries/cseries.h"
#include "cseries/profile.h"
#include "camera/director.h"
#include "effects/contrails.h"
#include "effects/particles.h"
#include "effects/particle_systems.h"
#include "effects/weather_particle_systems.h"
#include "game/game.h"
#include "render/render.h"
#include "render/render_particles.h"
#include "draw_mt_particles.h"
#include "draw_mt_particle_chunks.h"
#include "draw_view.h"
#include "scheduler/job_sched.h"
#include "draw_blocks.h"
#include "draw_geometry_slots.h"
#include "draw_big_sprites.h"
#include "scheduler/cut_even.h"
#include "sprite_set_pieces.h"
#include "speed/fast_copy.h"
#include "view_fov.h"
#include "halo_port_capacity.h"

#undef render
#undef global_window_parameters

#define JOIN_LIMIT_MS 500
#define PARTICLE_CHUNKS 6           /* (a hardware thread each; the staging's slots: 16, all of them together) */
#define CONTRAIL_CHUNKS 4
#define MINIMUM_CHUNK_PARTICLES 48
#define MINIMUM_PIECE_PARTICLES 96
#define MINIMUM_CHUNK_POINTS 96
#define CHUNK_DELETES 256
#define LOCAL_NUMBERS_LIMIT 1000000

typedef char particle_chunks_pieces_assert[PARTICLE_CHUNKS <= SPRITE_SET_MOST_PIECES ? 1 : -1];

enum
{
	WEATHER_SLOT = 0,
	FIRST_PARTICLES_SLOT = 1,
	SYSTEMS_SLOT = FIRST_PARTICLES_SLOT + PARTICLE_CHUNKS,
	FIRST_CONTRAILS_SLOT = SYSTEMS_SLOT + 1,
	SLOTS = FIRST_CONTRAILS_SLOT + CONTRAIL_CHUNKS
};

enum { _chunk_weather, _chunk_gather, _chunk_particles, _chunk_systems, _chunk_contrails, NUMBER_OF_CHUNK_KINDS };

/* a chunk's own state: one 128-byte-aligned block each (the job writes it, the game's thread reads it at the join) */
struct particle_chunk
{
	int kind, slot, runs;
	struct cut_end first, end;      /* particles: from where one chunk ends up to where this one does */
	struct sprite_set_piece pieces[2], *piece;   /* those of its groups that are not whole, and the one it is at */
	int piece_count;
	long first_index, end_index;    /* contrails (absolute indices; end NONE: to the end) */
	long deletes[CHUNK_DELETES];
	long delete_count;
	unsigned long delete_overflow, d3d_calls, stray_randoms;
	float coverage;
	struct big_sprites big_sprites;
	unsigned long stray_seed;
} __attribute__((aligned(128)));

/* rasterizer_transparent_geometry.c */
struct transparent_geometry_group *rasterizer_transparent_geometry_staged_group(int slot);
boolean rasterizer_transparent_geometry_staging_ready(void);
unsigned long rasterizer_transparent_geometry_hash(long first, long end);
long rasterizer_transparent_geometry_count(void);
long rasterizer_transparent_geometry_staged_join(int slots, boolean keep, long *dropped);
void rasterizer_transparent_geometry_use(long *most, unsigned long *left_out);
struct transparent_geometry_group *rasterizer_transparent_geometry_staged_last(int slot, long *count);
/* rasterizer_xbox_dynavobgeom.c, render_sprite.c */
void rasterizer_dynamic_unlit_geometry_recentre(struct transparent_geometry_group *group, real_point3d const *centroid);
void build_sprites_centre_to_world(real_point3d *centre);
/* xbox_texture_cache.c, director.c, random_math.c, render_particles.c, render_sprite.c */
long texture_cache_helper_misses_join(boolean keep, long *dropped);
void director_helper_hand_over(void);
void random_local_seed_helper_begin(void);
long random_local_seed_helper_end(long limit);
boolean local_player_is_first_person(short local_player_index);
void build_sprite_counters(float **coverage, short **big_sprites);

/* (chunks[]: the weather 0, the gather 1, the contrails' from 2, the particle groups' at SLOTS - PARTICLE_CHUNKS .. SLOTS
- 1, the systems' at SLOTS) */
#define CHUNK_BLOCKS (SLOTS + 1)
static struct particle_chunk chunks[CHUNK_BLOCKS];

static struct
{
	volatile int active;        /* blocks out (the shared pieces read it) */
	volatile int waited;        /* and all of them that are out done before their join (draw_mt_chunks_wait) */
	int pending, late;          /* late: the join did not wait for the blocks any longer; they may still run, until the frame's graph is closed */
	int chunk_count;
	float start_coverage;
	short start_big_sprites;
	/* the game's thread's counts since the last line */
	unsigned long hashed_graphs;
	/* (the window's two graphs and their groups in the frame's: what is handed over first, and the particles) */
	int sched, sched_group, particles_out, particles_group;
	int geometry_slots;   /* (bit 0x8: draw_geometry_slots.c) */
	short most_big_sprites;             /* in a window, since the last line; and those taken back at the joins */
	unsigned long big_sprites_taken_back;
	/* the window with the most to build since the last line: its cost, its dearest chunk's, its groups and the largest */
	struct { long cost, dearest; short groups, largest; } most;
	struct sched_block sched_blocks[CHUNK_BLOCKS], particles_blocks[PARTICLE_CHUNKS + 1];
	int sched_count;
	long in_place_before;
	unsigned long line_at, graphs, in_place, groups, pieces, deletes, texture_asks, faults, view_differ,
		jobs_by_kind[NUMBER_OF_CHUNK_KINDS], beside_big_sprites;
	long view_where;
} chunked;


/* ---------- the shared pieces' questions */

struct particle_chunk *draw_mt_chunks_current(void)
{
	struct sched_block *block;

	if (!chunked.active)
		return NULL;
	block = job_sched_current_block();
	if (!block || (struct particle_chunk *)block->data < chunks || (struct particle_chunk *)block->data >= chunks + CHUNK_BLOCKS)
		return NULL;
	return block->data;
}

/* (the blocks done but not joined yet, draw_mt_chunks_wait, read nothing any more) */
int draw_mt_chunks_active(void) { return chunked.active && !chunked.waited; }

/* both groups done (one that is not out counts as done; done in place, no group). 0: not in time */
static int groups_wait(void)
{
	if (chunked.sched_group && !job_sched_frame_wait(chunked.sched_group, JOIN_LIMIT_MS * 1000ul))
		return 0;
	return !chunked.particles_group || job_sched_frame_wait(chunked.particles_group, JOIN_LIMIT_MS * 1000ul);
}

/* (the game's thread, before it changes what the blocks read: a texture's load, draw_parts_may_load) every block handed out
is done; their join comes at its own place */
void draw_mt_chunks_wait(void)
{
	if (!chunked.pending || chunked.waited)
		return;
	/* (what is handed out after this reads again: particles_graph_make) */
	if (groups_wait())
		chunked.waited = 1;
}

int draw_mt_chunks_stage_slot(struct particle_chunk *chunk) { return chunk->slot; }

int draw_mt_chunks_defer_delete(struct particle_chunk *chunk, long particle_index)
{
	if (chunk->delete_count < CHUNK_DELETES)
		chunk->deletes[chunk->delete_count++] = particle_index;
	else
		chunk->delete_overflow++;   /* (its owner is gone: the next frame deletes it) */
	return 1;
}

unsigned long *draw_mt_chunks_random_seed(struct particle_chunk *chunk, unsigned long *helper_seed)
{
	if (chunk->kind == _chunk_weather || chunk->kind == _chunk_systems)
		return helper_seed;
	chunk->stray_randoms++;
	return &chunk->stray_seed;
}

float *draw_mt_chunks_sprite_coverage(struct particle_chunk *chunk) { return &chunk->coverage; }

void draw_mt_chunks_piece(struct sprite_set_piece *piece)
{
	struct particle_chunk *chunk = draw_mt_chunks_current();

	if (chunk)
		chunk->piece = piece;
}

struct sprite_set_piece *draw_mt_chunks_current_piece(struct particle_chunk *chunk) { return chunk->piece; }
struct big_sprites *draw_mt_chunks_big_sprites(struct particle_chunk *chunk) { return &chunk->big_sprites; }

long draw_mt_chunks_group_count(struct particle_chunk *chunk)
{
	long count;

	(void)rasterizer_transparent_geometry_staged_last(chunk->slot, &count);
	return count;
}

struct transparent_geometry_group *draw_mt_chunks_last_group(struct particle_chunk *chunk, long before)
{
	long count;
	struct transparent_geometry_group *group = rasterizer_transparent_geometry_staged_last(chunk->slot, &count);

	return count > before ? group : NULL;
}
void draw_mt_chunks_note_d3d_call(struct particle_chunk *chunk) { chunk->d3d_calls++; }

/* ---------- the chunks' work */

/* a job that makes sprites begins: it counts the big ones from the window's start on */
static void sprites_begin(struct particle_chunk *chunk)
{
	chunk->runs++;
	big_sprites_begin(&chunk->big_sprites, chunked.start_big_sprites);
}

static void weather_job(struct particle_chunk *chunk)
{
	sprites_begin(chunk);
	weather_particle_systems_render();
}

static void systems_job(struct particle_chunk *chunk)
{
	sprites_begin(chunk);
	particle_systems_render();
}

static void particle_groups_job(struct particle_chunk *chunk)
{
	sprites_begin(chunk);
	draw_reads_drawing(1); /* (draw-reads: a drawing job, game/source/drawing/draw_reads.h) */
	chunk->piece_count = render_particles_build(render_particles_list_shared(), &chunk->first, &chunk->end, chunk->pieces);
	draw_reads_drawing(0);
}


static struct particle_chunk *chunk_new(int kind, int slot)
{
	struct particle_chunk *chunk = &chunks[chunked.chunk_count++];

	memset(chunk, 0, sizeof(*chunk));
	chunk->kind = kind;
	chunk->slot = slot;
	chunked.jobs_by_kind[kind]++;
	return chunk;
}


/* the window with the most to build since the last line (the line's numbers) */
static void most_note(struct render_particles_list const *list, short group_count, int parts, const struct cut_end *ends)
{
	long const *costs = render_particles_group_costs(list);
	long cost = 0, dearest = 0, gone = 0;
	short group = 0, largest = 0;
	int k;

	for (k = 0; k < parts; k++)
	{
		/* (of its first group the parts before have `gone` already, of its last it has a piece) */
		long part = -gone;

		for (; group < ends[k].things; group++)
		{
			part += costs[group];
			if (render_particles_group_size(list, group) > largest)
				largest = render_particles_group_size(list, group);
		}
		gone = ends[k].within ? costs[group] * ends[k].within / render_particles_group_size(list, group) : 0;
		part += gone;
		cost += part;
		if (part > dearest)
			dearest = part;
	}
	if (cost > chunked.most.cost)
	{
		chunked.most.cost = cost;
		chunked.most.dearest = dearest;
		chunked.most.groups = group_count;
		chunked.most.largest = largest;
	}
}

/* a piece of a group is at least so dear: 96 particles are some 0.18 ms, and a piece costs a draw and its place in the join */
static long least_piece(void)
{
	return MINIMUM_PIECE_PARTICLES;
}

/* the list, then the groups cut into the particle chunks' ranges (their blocks were made at the hand-over, at the end of
chunks[]: only the ranges are set here) */
static void gather_job(struct particle_chunk *chunk)
{
	struct render_particles_list *list = render_particles_list_shared();
	struct cut_end ends[PARTICLE_CHUNKS];
	short group_count;
	int parts, k;

	chunk->runs++;
	group_count = render_particles_gather(list);
	parts = render_particles_cut(list, PARTICLE_CHUNKS, MINIMUM_CHUNK_PARTICLES, least_piece(), ends);
	for (k = 0; k < parts; k++)
	{
		struct particle_chunk *part = &chunks[SLOTS - PARTICLE_CHUNKS + k];

		if (k)
			part->first = ends[k - 1];
		part->end = ends[k];
	}
	most_note(list, group_count, parts, ends);
}

static void contrails_job(struct particle_chunk *chunk)
{
	chunk->runs++;
	render_contrails_normal_range(chunk->first_index, chunk->end_index);
}

/* ---------- the hand-over and the join (the game's thread) */

/* whether render_particles would build any particle with the first-person weapon's projection (as
draw_mt_particles.c asks) */
static int first_person_particles_present(void)
{
	short local_player_index = render.local_player_index;
	long particle_index;

	if (local_player_index == NONE || !local_player_is_first_person(local_player_index))
		return 0;
	for (particle_index = data_next_index(particle_data, NONE); particle_index != NONE;
		particle_index = data_next_index(particle_data, particle_index))
	{
		struct particle_datum *particle = particle_get(particle_index);

		if (particle->local_player_index == local_player_index &&
			(TEST_FLAG(particle->flags, _particle_datum_dont_draw_third_person_bit) ||
				TEST_FLAG(particle->flags, _particle_datum_attached_to_local_player_bit)))
		{
			return 1;
		}
	}
	return 0;
}

/* ---------- the chunks as blocks of the frame's graph (HALO_XENON_DRAW_BLOCKS bit 0x4) */

#define PARTICLES_KIND 10       /* (the scheduler's kinds: its measured time by kind; culling 9) */

#define CHUNK_BLOCK(name, run_job) \
	static void name(struct sched_block *block, struct sched_thread *self) \
	{ \
		(void)self; \
		draw_blocks_block_began(DRAW_BLOCKS_KIND_PARTICLES); \
		/* (bit 0x8: every chunk is drawing, so its texture lookups go to its slot's lists, without the lock) */ \
		if (chunked.geometry_slots) \
			draw_reads_drawing(1); \
		run_job(block->data); \
		if (chunked.geometry_slots) \
			draw_reads_drawing(0); \
	}
CHUNK_BLOCK(weather_block, weather_job)
CHUNK_BLOCK(gather_block, gather_job)
CHUNK_BLOCK(particle_groups_block, particle_groups_job)
CHUNK_BLOCK(systems_block, systems_job)
CHUNK_BLOCK(contrails_block, contrails_job)

/* a block of a graph of the window's (its number), after the block `after` (-1: none) */
static int sched_block_add(struct sched_block *blocks, void (*proc)(struct sched_block *, struct sched_thread *),
	struct particle_chunk *chunk, unsigned int cost_ns, int after)
{
	struct sched_block *block;
	int index = chunked.sched_count++;

	block = &blocks[index];
	memset(block, 0, sizeof(*block));
	block->proc = proc;
	block->data = chunk;
	block->kind = PARTICLES_KIND;
	block->cost_ns = cost_ns;
	if (after >= 0)
	{
		blocks[after].successors[blocks[after].successor_count++] = index;
		block->predecessors++;
	}
	return index;
}

/* a graph handed over: its group in the frame's; 0: there was no room, and it has been done here, in order */
static int graph_hand_over(struct sched_block *blocks)
{
	struct sched_graph graph = { blocks, chunked.sched_count };
	int group;

	job_sched_priorities(&graph);
	group = job_sched_frame_add(&graph, -1);
	if (!group)
		job_sched_frame_inline(&graph);
	return group;
}

/* the window's particles (the game's thread, when they are where they belong): the gather, then the groups */
static void particles_graph_make(void)
{
	int gather, k;

	chunked.sched_count = 0;
	gather = sched_block_add(chunked.particles_blocks, gather_block, &chunks[1], 100000, -1);
	for (k = 0; k < PARTICLE_CHUNKS; k++)
	{
		/* (the gather's chunks at the end of chunks[]) */
		struct particle_chunk *part = &chunks[SLOTS - PARTICLE_CHUNKS + k];

		part->kind = _chunk_particles;
		part->slot = FIRST_PARTICLES_SLOT + k;
		sched_block_add(chunked.particles_blocks, particle_groups_block, part, 300000, gather);
	}
	chunked.particles_out = 1;
	chunked.waited = 0;
	chunked.particles_group = graph_hand_over(chunked.particles_blocks);
}

/* the rest of the window's graph (the game's thread, at its beginning): see the file's comment */
static void sched_graph_make(void)
{
	int weather;

	chunked.sched_count = 0;
	weather = sched_block_add(chunked.sched_blocks, weather_block, chunk_new(_chunk_weather, WEATHER_SLOT), 500000, -1);
	/* (the gather's place, chunks[1]: handed over later) */
	chunk_new(_chunk_gather, FIRST_PARTICLES_SLOT);
	{
		struct particle_chunk *systems = &chunks[SLOTS];

		systems->kind = _chunk_systems;
		systems->slot = SYSTEMS_SLOT;
		sched_block_add(chunked.sched_blocks, systems_block, systems, 200000, weather);
	}
	/* (the contrails' chunks: cut by their points, blocks with no predecessor) */
	{
		long contrail_index, total = 0, since = 0, first = 0, wanted;
		int made = 0;

		for (contrail_index = data_next_index(contrail_data, NONE); contrail_index != NONE;
			contrail_index = data_next_index(contrail_data, contrail_index))
			total += render_contrails_normal_points(contrail_index);
		wanted = total / CONTRAIL_CHUNKS;
		if (wanted < MINIMUM_CHUNK_POINTS)
			wanted = MINIMUM_CHUNK_POINTS;
		for (contrail_index = data_next_index(contrail_data, NONE); contrail_index != NONE;
			contrail_index = data_next_index(contrail_data, contrail_index))
		{
			since += render_contrails_normal_points(contrail_index);
			if (since >= wanted && made < CONTRAIL_CHUNKS - 1)
			{
				struct particle_chunk *chunk = chunk_new(_chunk_contrails, FIRST_CONTRAILS_SLOT + made);

				chunk->first_index = first;
				chunk->end_index = (contrail_index & 0xFFFF) + 1;
				first = chunk->end_index;
				sched_block_add(chunked.sched_blocks, contrails_block, chunk, 300000, -1);
				made++;
				since = 0;
			}
		}
		if (since || !made)
		{
			struct particle_chunk *chunk = chunk_new(_chunk_contrails, FIRST_CONTRAILS_SLOT + made);

			chunk->first_index = first;
			chunk->end_index = NONE;
			sched_block_add(chunked.sched_blocks, contrails_block, chunk, 300000, -1);
		}
	}
	chunked.active = 1;
	chunked.waited = 0;
	chunked.pending = 1;
	chunked.particles_out = chunked.particles_group = 0;
	chunked.sched_group = graph_hand_over(chunked.sched_blocks);   /* (0: done here already; the join finds it so) */
}

void draw_mt_chunks_start_particles(void)
{
	if (chunked.pending && !chunked.particles_out)
		particles_graph_make();
}

int draw_mt_chunks_start(void)
{
	float *coverage;
	short *big_sprites;

	chunked.sched = draw_blocks_on(DRAW_BLOCKS_PARTICLES) && job_sched_frame_is_open();
	chunked.geometry_slots = chunked.sched && draw_blocks_on(DRAW_BLOCKS_GEOMETRY);
	if (chunked.pending || !chunked.sched || chunked.late)
		return 0;
	if (profile_global_enable ||
		(first_person_particles_present() && viewmodel_projection_would_apply()))
	{
		chunked.in_place++;
		return 0;
	}
	if (!rasterizer_transparent_geometry_staging_ready() || !render_particles_list_shared())
	{
		chunked.in_place++;
		return 0;
	}
	director_helper_hand_over();
	random_local_seed_helper_begin();
	draw_view_take(1);
	build_sprite_counters(&coverage, &big_sprites);
	chunked.start_coverage = *coverage;
	chunked.start_big_sprites = *big_sprites;
	chunked.chunk_count = 0;
	fast_clear(chunks, sizeof(chunks));
	sched_graph_make();
	return 1;
}

static void chunks_line(void)
{
	unsigned long now = (unsigned long)time(NULL);

	if (!chunked.line_at)
		chunked.line_at = now;
	if (now - chunked.line_at < 10)
		return;
	/* (two lines: the console's network log keeps 240 characters of a line) */
	platform_log("%s: particles: %lu graphs (weather %lu, gathers %lu, contrail chunks %lu); in place %lu; "
		"groups added %lu, deletes %lu, textures asked for %lu",
		"draw blocks", chunked.graphs, chunked.jobs_by_kind[_chunk_weather], chunked.jobs_by_kind[_chunk_gather],
		chunked.jobs_by_kind[_chunk_contrails], chunked.in_place, chunked.groups, chunked.deletes, chunked.texture_asks);
	{
		long most;
		unsigned long left_out;

		rasterizer_transparent_geometry_use(&most, &left_out);
		platform_log("draw blocks: see-through things: at the most %ld of %d in a picture, %lu left out for want of room", most,
			HALO_PORT_MAXIMUM_TRANSPARENT_GEOMETRY_GROUPS, left_out);
	}
	draw_mt_shared_lock_line();
	draw_geometry_slots_line();
	platform_log("draw blocks: particles checks: cameras' copy different %lu (first at %ld); big sprites counted beside %lu; "
		"faults %lu", chunked.view_differ, chunked.view_where, chunked.beside_big_sprites, chunked.faults);
	platform_log("draw blocks: particles: big sprites at the most %d in a window; %lu taken back at the joins; the most to "
		"build cost %ld (particles, an unlit one 8), the dearest chunk %ld; %d groups, the largest of %d; %lu pieces",
		(int)chunked.most_big_sprites, chunked.big_sprites_taken_back, chunked.most.cost, chunked.most.dearest,
		(int)chunked.most.groups, (int)chunked.most.largest, chunked.pieces);
	memset(&chunked.most, 0, sizeof(chunked.most));
	chunked.big_sprites_taken_back = 0;
	chunked.most_big_sprites = 0;
	chunked.line_at = now;
	chunked.graphs = chunked.in_place = chunked.groups = chunked.pieces = chunked.deletes = chunked.texture_asks = 0;
	memset(chunked.jobs_by_kind, 0, sizeof(chunked.jobs_by_kind));
}

static void chunk_fault(const char *what, unsigned long count)
{
	chunked.faults++;
	if (chunked.faults <= 20)
		platform_log("jobs: particles: FAULT: %s (%lu)", what, count);
}

/* render_window, around the pass run in its place: with the checks (bit 0x100), its groups hashed as the blocks' */
void draw_mt_chunks_in_place(int done)
{
	/* (the reference for the blocks' hashes, HALO_XENON_DRAW_BLOCKS 0x100) */
	if (!draw_blocks_on(DRAW_BLOCKS_CHECK))
		return;
	if (!done)
	{
		chunked.in_place_before = rasterizer_transparent_geometry_count();
		return;
	}
	if (game_time_get() % 25 == 0)
	{
		long added = rasterizer_transparent_geometry_count() - chunked.in_place_before;

		platform_log("jobs: particles: output tick %ld window %lu: %lu groups, hash %08lx", game_time_get(),
			++chunked.hashed_graphs, (unsigned long)added, rasterizer_transparent_geometry_hash(chunked.in_place_before, chunked.in_place_before + added));
	}
}

/* a set of sprites that lost some at the join: its place among the transparent ones */
static void sprite_set_recentre(struct big_sprite_set *set, struct big_sprite_point centre)
{
	real_point3d centroid;
	short index;

	centroid.x = centre.x;
	centroid.y = centre.y;
	centroid.z = centre.z;
	build_sprites_centre_to_world(&centroid);
	for (index = 0; index < set->group_count; index++)
		rasterizer_dynamic_unlit_geometry_recentre(set->groups[index], &centroid);
}

/* the big sprites past the window's eleventh, taken back from the blocks that kept them (before the staged groups are
joined); the window's count */
static short big_sprites_join(void)
{
	struct big_sprites *blocks[PARTICLE_CHUNKS + 2];
	int count = 0, index;
	long taken;
	short total;

	/* (in the pass's order: the weather, the particle groups, the systems) */
	for (index = 0; index < PARTICLE_CHUNKS + 2; index++)
	{
		struct particle_chunk *chunk = !index ? &chunks[0] : &chunks[SLOTS - PARTICLE_CHUNKS - 1 + index];

		if (chunk->runs)
			blocks[count++] = &chunk->big_sprites;
	}
	total = big_sprites_take_back(blocks, count, chunked.start_big_sprites, sprite_set_recentre, &taken);
	chunked.big_sprites_taken_back += (unsigned long)taken;
	if (total - chunked.start_big_sprites > chunked.most_big_sprites)
		chunked.most_big_sprites = (short)(total - chunked.start_big_sprites);
	return total;
}

/* the groups that several chunks built, each made one set again (sprite_set_pieces.h): after the big sprites are taken back, before
the staged groups are joined */
static void pieces_join(void)
{
	struct sprite_set_piece const *pieces[2 * PARTICLE_CHUNKS];
	int count = 0, index, k;

	for (index = SLOTS - PARTICLE_CHUNKS; index < SLOTS; index++)
		for (k = 0; k < chunks[index].piece_count; k++)
			pieces[count++] = &chunks[index].pieces[k];
	render_particles_pieces_join(render_particles_list_shared(), pieces, count);
	chunked.pieces += (unsigned long)count;
}

int draw_mt_chunks_join(void)
{
	long dropped = 0, where, differ;
	int index;
	float *coverage;
	short *big_sprites, big_total;

	if (!chunked.pending)
		return 0;
	draw_mt_chunks_start_particles();   /* (if nobody has yet) */
	chunked.pending = 0;
	differ = draw_view_compare(&where);
	if (differ)
	{
		if (!chunked.view_differ++)
			chunked.view_where = where;
		if (chunked.view_differ <= 5)
			platform_log("jobs: particles: %sthe cameras' copy differs from the real ones where the pass stands: %ld bytes, "
				"first at %ld", "FAULT: ", differ, where);
	}
	if (!groups_wait())
	{
		/* (late jobs may still run: the pieces' paths stay in force until the frame is closed, their output is never taken) */
		chunked.late = 1;
		rasterizer_transparent_geometry_staged_join(SLOTS, FALSE, &dropped);
		texture_cache_helper_misses_join(FALSE, &dropped);
		platform_log("jobs: particles: the jobs were not done in %d ms: this frame's particles are not drawn", JOIN_LIMIT_MS);
		return 1;
	}
	if (chunked.geometry_slots)
		draw_geometry_slots_join();   /* (before the blocks' window closes: its checks and counts) */
	chunked.active = 0;
	draw_view_take(0);
	if (random_local_seed_helper_end(LOCAL_NUMBERS_LIMIT) < 0)
		chunk_fault("the weather and systems drew too many local numbers to find", LOCAL_NUMBERS_LIMIT);
	big_total = big_sprites_join();
	pieces_join();
	render_particles_shaders(render_particles_list_shared());
	{
		long before = rasterizer_transparent_geometry_count(), added;

		added = rasterizer_transparent_geometry_staged_join(SLOTS, TRUE, &dropped);
		chunked.groups += (unsigned long)added;
		/* (check mode: the joined groups' hash every 50th graph, by graph number: runs with other threads or orders
		must log the same numbers) */
		if (draw_blocks_on(DRAW_BLOCKS_CHECK) && game_time_get() % 25 == 0)
			platform_log("jobs: particles: output tick %ld window %lu: %lu groups, hash %08lx", game_time_get(),
				++chunked.hashed_graphs, (unsigned long)added,
				rasterizer_transparent_geometry_hash(before, before + added));
	}
	chunked.texture_asks += (unsigned long)texture_cache_helper_misses_join(TRUE, &dropped);
	/* (the particles' deletes in the pass's order: chunk by chunk; the sprite counters summed) */
	build_sprite_counters(&coverage, &big_sprites);
	/* (big sprites the game's thread's passes beside the jobs counted: a single thread counts them before the pass's,
	the blocks began from the hand-over's count: none is expected) */
	chunked.beside_big_sprites += (unsigned long)(*big_sprites - chunked.start_big_sprites);
	for (index = 0; index < CHUNK_BLOCKS; index++)
	{
		struct particle_chunk *chunk = &chunks[index];
		long d;

		if (!chunk->runs)
			continue;
		for (d = 0; d < chunk->delete_count; d++)
			particle_delete(chunk->deletes[d]);
		chunked.deletes += (unsigned long)chunk->delete_count;
		*coverage += chunk->coverage;
	}
	*big_sprites = big_total + (*big_sprites - chunked.start_big_sprites);
	for (index = 0; index < CHUNK_BLOCKS; index++)
	{
		struct particle_chunk *chunk = &chunks[index];
		int made = index < chunked.chunk_count || (chunk->kind == _chunk_particles && (chunk->end.things || chunk->end.within)) || index == SLOTS;

		if (!made)
			continue;
		if (chunk->runs != 1)
			chunk_fault(chunk->runs ? "a chunk ran more than once" : "a chunk never ran", (unsigned long)index);
		if (chunk->stray_randoms)
			chunk_fault("a chunk other than the weather's and the systems' drew local random numbers", chunk->stray_randoms);
		if (chunk->d3d_calls)
			chunk_fault("a chunk made Direct3D calls", chunk->d3d_calls);
		if (chunk->delete_overflow)
			chunk_fault("a chunk's deletes past its room (done next frame)", chunk->delete_overflow);
	}
	chunked.graphs++;
	chunks_line();
	return 1;
}

/* (the game's thread, the frame's graph just closed) blocks that came too late for their join are done now, for a frame does not close over one that runs: what they
made goes, and the next picture's particles are blocks' work again. Until 2026-12-25 one such stall, of half a second, left them to this thread for good */
void draw_mt_chunks_frame_end(void)
{
	long dropped;

	if (!chunked.late)
		return;
	rasterizer_transparent_geometry_staged_join(SLOTS, FALSE, &dropped);
	texture_cache_helper_misses_join(FALSE, &dropped);
	draw_view_take(0);
	if (random_local_seed_helper_end(LOCAL_NUMBERS_LIMIT) < 0)
		chunk_fault("the weather and systems drew too many local numbers to find", LOCAL_NUMBERS_LIMIT);
	chunked.active = 0;
	chunked.late = 0;
}
