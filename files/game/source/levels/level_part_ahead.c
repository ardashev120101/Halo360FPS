/*
LEVEL_PART_AHEAD.C: see level_part_ahead.h.
*/

#include <pthread.h>
#include <sched.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>

#include "cseries.h"
#include "cache/cache_files.h"
#include "cutscene/cinematics.h"
#include "game/players.h"
#include "math/real_math.h"
#include "objects/objects.h"
#include "physics/bsp3d.h"
#include "physics/collision_bsp_definitions.h"
#include "scenario/scenario.h"
#include "scenario/scenario_definitions.h"
#include "sound/sound_manager.h"
#include "structures/structure_bsp_definitions.h"
#include "tag_files/tag_groups.h"
#include "speed/collision_tree.h"
#include "level_part_ahead.h"
#include "level_part_objects.h"
#include "level_part_script.h"
#include "speed/path_edges.h"
#include "state_copy.h"
#include "drawing/structure_culling.h"
#include "texture_ahead.h"
#include "xbox_endian.h"
#include "xbox_tag_walk.h"

void platform_log(char const *format, ...);
unsigned long system_milliseconds(void);
boolean tag_validate_structure_bsp_ahead(long tag_index, void *at, long size, void const *place, void (*breathe)(void));
#ifdef HALO_XENON
void xenon_thread_next(char const *role);
#endif

/* (what xbox_tag_walk.c moves by number is what the game's own structure says) */
typedef char level_part_material_vertices_assert[
	offsetof(struct structure_material, vertices) + offsetof(struct vertex_buffer, hardware_format) ==
		XBOX_WALK_MATERIAL_VERTICES ? 1 : -1];
typedef char level_part_material_lightmap_vertices_assert[
	offsetof(struct structure_material, lightmap_vertices) + offsetof(struct vertex_buffer, hardware_format) ==
		XBOX_WALK_MATERIAL_LIGHTMAP_VERTICES ? 1 : -1];
typedef char level_part_place_assert[offsetof(struct scenario_structure_bsp_reference, base_address) == XBOX_WALK_BSP_PLACE ? 1 : -1];

/* (players.c's own record of the scenario's block) */
struct level_part_switch_volume
{
	short trigger_volume_index, source_structure_bsp_index, destination_structure_bsp_index, cutscene_flag_index;
};

struct level_part_header { struct structure_bsp *structure; };   /* (the first word of what is read) */

#define PARTS 3                    /* prepared at once: 8.6 MB each at the most */
#define NEAREST 2                  /* the volumes' among them */
#define SECTOR 512
#define PIECE (128 * 1024)         /* read at once: 5 ms, after which the loader looks for what is wanted sooner */
#define PIECES 80
#define FRAMES_A_LOOK 15           /* how often what comes next is worked out anew */
#define KEPT_MS 5000               /* a part prepared stays this long though another is nearer now (may_go) */
#define THREAD_STACK (256 * 1024)

enum { PART_FREE, PART_READING, PART_WAITS, PART_PREPARED, PART_REFUSED };
static char const *const state_names[] = { "none", "being read", "read", "prepared", "refused" };

static struct level_part
{
	volatile int state;
	short index;                   /* the level's part */
	long tag_index, file_offset, file_size;
	void *place;                   /* where the game will have it */
	void *memory;                  /* the system's */
	void *room;                    /* where it is now, in `memory` */
	int pieces;
	short requests[PIECES];        /* the loader's numbers for them */
	boolean read_done[PIECES];     /* the loader's: TRUE, or its word for a read that failed */
	struct structure_culling_data *culling;
	struct path_edges_made edges;
	struct collision_tree_made tree;
	struct level_part_objects objects;
	unsigned long asked_ms, ready_ms;
	char const *refused_at;        /* the step it was refused at; NULL once that has been said */
} parts[PARTS];

/* the part the thread is at, or NULL; set by the game's thread, taken back by the thread when it is done */
static struct level_part *volatile work;
static pthread_t thread;
static int thread_made;            /* -1: it could not be */
static struct level_part *taken;   /* the part just put in its place: its tables are asked for next */
static int on = -1;
static unsigned long frames, taken_count, missed_count;   /* (frames: since the level began) */

/* the game's thread's words to the thread: it waits for the part at work, or wants the thread for another one */
static volatile int hurry, give_up;

/* the thread's, as it goes: the others of its hardware thread have their turns, twice a millisecond. By the clock and not by
the work done, as a turn given lasts as long as the other's nap (a turn at every call made a part take 12 s, halo_dd29) */
static void breathe(void)
{
#ifdef HALO_XENON
	static unsigned long given_at;
	unsigned long now;

	__asm__ volatile("mftbl %0" : "=r"(now));
	if (now - given_at < (hurry ? 8 : 1) * 24937UL)
		return;
	sched_yield();
	__asm__ volatile("mftbl %0" : "=r"(given_at));
#else
	sched_yield();
#endif
}

static void give_back_tables(struct level_part *part)
{
	structure_culling_give_back(part->culling);
	(free)(part->edges.memory);
	(free)(part->tree.memory);
	(free)(part->objects.memory);
	part->culling = NULL;
	memset(&part->edges, 0, sizeof(part->edges));
	memset(&part->tree, 0, sizeof(part->tree));
	memset(&part->objects, 0, sizeof(part->objects));
}

/* 0 while a piece is on its way, else 1, or -1 when one could not be read */
static int read_result(struct level_part const *part)
{
	int piece, result = 1;

	for (piece = 0; piece < part->pieces; piece++)
	{
		boolean done = *(volatile boolean const *)&part->read_done[piece];

		if (!done)
			return 0;
		if (done != TRUE)
			result = -1;
	}
	return result;
}

static int prepare(struct level_part *part)
{
	struct structure_bsp *structure;

	part->refused_at = "read";
	if (read_result(part) != 1)
		return 0;
	part->refused_at = "byte order";
	if (!xbox_endian_bsp_read_ahead(part->room, part->file_offset, part->file_size, part->place, breathe) || give_up)
		return 0;
	part->refused_at = "schema";
	if (!tag_validate_structure_bsp_ahead(part->tag_index, part->room, part->file_size, part->place, breathe) || give_up)
		return 0;
	structure = ((struct level_part_header *)part->room)->structure;
	part->refused_at = "size";
	if (!structure_bsp_port_verify(structure))
		return 0;
	part->culling = structure_culling_make_ahead(structure, breathe);
	part->refused_at = "tables";
	if (give_up)
		return 0;
	path_edges_make(structure, &part->edges, breathe);
	if (structure->collision_bsp.count > 0)
	{
		struct bsp3d const *tree = (struct bsp3d const *)TAG_BLOCK_GET_ELEMENT(&structure->collision_bsp, 0, struct collision_bsp);

		collision_tree_make(tree, &part->tree, breathe);
		level_part_objects_make(tree, &part->objects, breathe);
	}
	part->refused_at = "move";
	return xbox_endian_bsp_move(part->room, part->file_size, part->place, breathe);
}

static void *thread_main(void *unused)
{
	(void)unused;
	for (;;)
	{
		struct level_part *part = __atomic_load_n(&work, __ATOMIC_ACQUIRE);

		if (!part)
		{
			/* (a turn of a thread that waits: the others of its hardware thread go on) */
			struct timespec nap = { 0, 2000000 };

			nanosleep(&nap, NULL);
			continue;
		}
		if (prepare(part))
		{
			part->ready_ms = system_milliseconds();
			__atomic_store_n(&part->state, PART_PREPARED, __ATOMIC_RELEASE);
		}
		else
			__atomic_store_n(&part->state, PART_REFUSED, __ATOMIC_RELEASE);
		__atomic_store_n(&work, NULL, __ATOMIC_RELEASE);
	}
	return NULL;
}

static int thread_there(void)
{
	pthread_attr_t attributes;

	if (thread_made)
		return thread_made > 0;
#ifdef HALO_XENON
	xenon_thread_next("level part");
#endif
	pthread_attr_init(&attributes);
	pthread_attr_setstacksize(&attributes, THREAD_STACK);
	thread_made = pthread_create(&thread, &attributes, thread_main, NULL) ? -1 : 1;
	if (thread_made < 0)
		platform_log("level part ahead: no thread for it: parts are read when they are entered");
	return thread_made > 0;
}

/* the memory of the part in its place, and that of those before it, which pictures on their way to the screen may still be drawn
from: the graphics chip is three behind at the most */
#define LEAVING 4
#define LEAVES_AFTER 10            /* pictures */
static struct part_memory { void *memory; byte const *place, *room; unsigned long bytes; } in_use;
static struct { void *memory; unsigned long at; } leaving[LEAVING];
static unsigned long pictures;

static void in_use_leaves(void)
{
	int at;

	if (!in_use.memory)
		return;
	for (at = 0; at < LEAVING - 1 && leaving[at].memory; at++)
		;
	/* (there is a place: a part keeps its memory only where there is one, memory_stays) */
	leaving[at].memory = in_use.memory;
	leaving[at].at = pictures + LEAVES_AFTER;
	memset(&in_use, 0, sizeof(in_use));
}

/* whether the part about to be put to use can keep its memory: there must be a place for it to leave by later */
static int memory_stays(void)
{
	int at, places = 0;

	for (at = 0; at < LEAVING; at++)
		places += !leaving[at].memory;
	return places >= 2;
}

static void leaving_free(void)
{
	int at;

	pictures++;
	for (at = 0; at < LEAVING; at++)
		if (leaving[at].memory && (long)(pictures - leaving[at].at) >= 0)
		{
			(free)(leaving[at].memory);
			leaving[at].memory = NULL;
		}
}

void const *level_part_ahead_twin(void const *at, unsigned long bytes)
{
	byte const *place = at;

	if (!in_use.memory || place < in_use.place || place + bytes > in_use.place + in_use.bytes)
		return NULL;
	return in_use.room + (place - in_use.place);
}

static void part_free(struct level_part *part)
{
	give_back_tables(part);
	(free)(part->memory);
	part->memory = part->room = NULL;
	part->state = PART_FREE;
	part->index = NONE;
}

/* a wait of the game's thread. One of two seconds says what it is for, once: a play on the Mac stood still for good at d20's first step,
where part 1 is entered as soon as it is asked for, and nothing said where (2026-12-22) */
#define WAIT_TOLD_MS 2000
struct waiting { unsigned long since; boolean told; };

static void wait_told(struct waiting *waiting, char const *what, struct level_part const *part)
{
	int piece, unread = 0;
	struct level_part const *at_work = work;
	const unsigned long now = system_milliseconds();

	if (!waiting->since)
		waiting->since = now | 1;
	/* (with its sign: the wait may begin a millisecond from now. Until halo_dd93 that was four million seconds, and told) */
	if (waiting->told || (long)(now - waiting->since) < WAIT_TOLD_MS)
		return;
	waiting->told = TRUE;
	for (piece = 0; part && piece < part->pieces; piece++)
		unread += !*(volatile boolean const *)&part->read_done[piece];
	platform_log("level part ahead: STANDS STILL: two seconds so far for %s: part %d is %s, %d of its %d pieces not read, %ld reads of the "
		"loader's open; the thread is at part %d", what, part ? (int)part->index : -1, part ? state_names[part->state] : "none", unread,
		part ? part->pieces : 0, cache_file_reads_pending(), at_work ? (int)at_work->index : -1);
}

/* ... a moment of it: the sound goes on */
static void wait_a_moment(struct waiting *waiting, char const *what, struct level_part const *part)
{
	wait_told(waiting, what, part);
	if (system_milliseconds() - sound_render_time() > 33)
		sound_idle();
	sched_yield();
}

/* the game's thread waits for the preparing thread to be free: it finishes `wanted`, any other part it gives up */
static void thread_wait(struct level_part const *wanted)
{
	struct level_part *at_work = work;
	struct waiting waiting = { 0 };

	if (!at_work)
		return;
	hurry = 1;
	give_up = at_work != wanted;
	while (__atomic_load_n(&work, __ATOMIC_ACQUIRE))
		wait_a_moment(&waiting, give_up ? "the thread, which is to give up its part" : "the thread, which prepares the part", at_work);
	if (give_up && at_work->state == PART_REFUSED)
		part_free(at_work);
	hurry = give_up = 0;
}

/* and here for the part's pieces, which are read before anything else from now on */
static void reads_wait(struct level_part *part)
{
	struct waiting waiting = { 0 };
	int piece;

	for (piece = 0; piece < part->pieces; piece++)
		if (!*(volatile boolean *)&part->read_done[piece])
			cache_file_promote_read(part->requests[piece]);
	while (!read_result(part))
		wait_a_moment(&waiting, "the part's reads", part);
	part->state = PART_WAITS;
}

/* ---------- what comes next */

static real distance_to_volume(short volume_index, real_point3d const *point)
{
	struct scenario const *scenario = global_scenario_get();
	struct scenario_trigger_volume const *volume;
	real_point3d centre;

	if (volume_index < 0 || volume_index >= scenario->trigger_volumes.count)
		return 1.0e10f;
	volume = TAG_BLOCK_GET_ELEMENT(&scenario->trigger_volumes, volume_index, struct scenario_trigger_volume);
	if (volume->type == 0)
	{
		centre.x = (volume->bounds.x0 + volume->bounds.x1) * 0.5f;
		centre.y = (volume->bounds.y0 + volume->bounds.y1) * 0.5f;
		centre.z = (volume->bounds.z0 + volume->bounds.z1) * 0.5f;
	}
	else
	{
		real_vector3d left;

		cross_product3d(&volume->up, &volume->forward, &left);
		centre.x = volume->position.x + (volume->forward.i * volume->extents.i + left.i * volume->extents.j +
			volume->up.i * volume->extents.k) * 0.5f;
		centre.y = volume->position.y + (volume->forward.j * volume->extents.i + left.j * volume->extents.j +
			volume->up.j * volume->extents.k) * 0.5f;
		centre.z = volume->position.z + (volume->forward.k * volume->extents.i + left.k * volume->extents.j +
			volume->up.k * volume->extents.k) * 0.5f;
	}
	return distance_squared3d(&centre, point);
}

/* the parts the player can walk into from this one, the nearest first; how many */
static int volumes_parts(short current, short wanted[NEAREST])
{
	struct scenario const *scenario = global_scenario_get();
	real nearest[NEAREST];
	real_point3d const *point = NULL;
	long index;
	int count = 0;
	long player = local_player_get_player_index(0);
	boolean any = FALSE;

	if (player != NONE && player_get(player)->unit_index != NONE)
	{
		struct object_datum *unit = object_try_and_get(player_get(player)->unit_index);

		if (unit)
			point = &unit->object.bounding_sphere_center;
	}
	for (index = 0; index < scenario->bsp_switch_trigger_volumes.count; index++)
	{
		struct level_part_switch_volume const *volume =
			TAG_BLOCK_GET_ELEMENT(&scenario->bsp_switch_trigger_volumes, index, struct level_part_switch_volume);
		short to = volume->destination_structure_bsp_index;
		real distance;
		int at, was;

		if (volume->source_structure_bsp_index != current || to == current)
			continue;
		any = TRUE;
		distance = point ? distance_to_volume(volume->trigger_volume_index, point) : (real)index;
		/* (each part once, by its nearest volume) */
		for (was = 0; was < count && wanted[was] != to; was++)
			;
		if (was < count && nearest[was] <= distance)
			continue;
		if (was == count)
		{
			if (count == NEAREST && nearest[NEAREST - 1] <= distance)
				continue;
			was = count < NEAREST ? count++ : NEAREST - 1;
		}
		for (at = was; at > 0 && nearest[at - 1] > distance; at--)
			wanted[at] = wanted[at - 1], nearest[at] = nearest[at - 1];
		wanted[at] = to, nearest[at] = distance;
	}
	if (!any)
	{
		if (current + 1 < scenario->structure_bsp_references.count)
			wanted[count++] = current + 1;
		if (count < NEAREST && current > 0)
			wanted[count++] = current - 1;
	}
	return count;
}

/* the parts that can come after this one, the likeliest first; how many. In a film the script changes the part
(level_part_script.h) and the player walks nowhere; in play it is the nearest volume's first, then a script's: a film that is to
begin often changes it at once */
static int next_parts(short current, short wanted[PARTS])
{
	short lists[2][NEAREST];
	int counts[2], count = 0, at, turn;
	const int film = cinematic_in_progress() ? 1 : 0;

	counts[film] = volumes_parts(current, lists[film]);
	counts[!film] = level_part_script_next(current, lists[!film], NEAREST);
	/* (by turns; in a film both of the script's go first) */
	for (turn = 0; turn < 2 * NEAREST && count < PARTS; turn++)
	{
		const int list = film ? turn / NEAREST : turn % 2, place = film ? turn % NEAREST : turn / 2;

		if (place >= counts[list])
			continue;
		for (at = 0; at < count && wanted[at] != lists[list][place]; at++)
			;
		if (at == count)
			wanted[count++] = lists[list][place];
	}
	return count;
}

/* (the log says what is expected whenever the parts change, or the first of them: at a switch to a part nobody prepared it tells why) */
static void tell_expected(short current, short const *wanted, int count)
{
	static short told[PARTS], told_from = NONE;
	static int told_count;
	int at, other, same = told_from == current && told_count == count && (!count || told[0] == wanted[0]);

	for (at = 0; at < count && same; at++)
	{
		for (other = 0; other < count && told[other] != wanted[at]; other++)
			;
		same = other < count;
	}
	if (same)
		return;
	told_from = current;
	told_count = count;
	memcpy(told, wanted, count * sizeof(*told));
	platform_log("level part ahead: after part %d%s: %d parts expected, first %d, then %d, %d", (int)current,
		cinematic_in_progress() ? " in a film" : "", count, count > 0 ? (int)wanted[0] : -1, count > 1 ? (int)wanted[1] : -1,
		count > 2 ? (int)wanted[2] : -1);
}

/* ---------- the game's thread */

static int is_on(void)
{
	if (on < 0)
	{
		char const *setting = getenv("HALO_XENON_LEVEL_PART_AHEAD");

		on = !(setting && setting[0] == '0');
	}
	return on;
}

/* a part's place among those wanted, the first 0; `count`: it is not wanted */
static int wanted_place(short index, short const *wanted, int count)
{
	int place;

	for (place = 0; place < count && wanted[place] != index; place++)
		;
	return place;
}

/* may this part go for the one wanted at `place`? `its`: its own place among those wanted, `count`: it is not wanted. One that could
not be prepared may, and one prepared more than a moment ago: the order changes as the player turns, and each change would cost a part's
preparation. But the one wanted first waits for none that is not wanted any more. (Until 2026-12-25 it did, up to KEPT_MS and without a
word: the player who had crossed two parts in less stood still for 0.6 s at the next. The price, by a review's reckoning: where more than PARTS
can be wanted, as on the first bridge of Assault on the Control Room and Two Betrayals, two of them can throw each other out as he walks to and
fro there, 48 parts read in two minutes in the worst case in place of 18, beside the game; the one wanted first is missing for less time all
the same) */
static boolean may_go(struct level_part const *part, int its, int place, int count)
{
	if (part->state == PART_REFUSED)
		return TRUE;
	return part->state == PART_PREPARED && ((place == 0 && its == count) || system_milliseconds() - part->ready_ms > KEPT_MS);
}

/* there is no memory for the part wanted at `place`: of the prepared ones the least wanted gives its own back, one that is not
wanted at all or later than that part. FALSE: there is none */
static boolean least_wanted_gives_memory(short const *wanted, int count, int place)
{
	struct level_part *least = NULL;
	int at, its, most = place;

	for (at = 0; at < PARTS; at++)
	{
		its = wanted_place(parts[at].index, wanted, count);
		if (its > most && may_go(&parts[at], its, place, count))
			most = its, least = &parts[at];
	}
	if (!least)
		return FALSE;
	platform_log("level part ahead: no memory for part %d: part %d gives up its own%s", (int)wanted[place], (int)least->index,
		most == count ? " (not wanted any more)" : " (wanted later)");
	part_free(least);
	return TRUE;
}

/* the part wanted at `place` is asked of the loader, into `part`'s own memory. Without memory it stays free, and the part is asked
for again at the next look: until 2026-12-22 nothing said so, and nobody else gave way: d20's third part never had any, though
it was expected first, and 0.3 to 0.8 s were stood still when it was entered (halo_dd80) */
static void ask_for(short const *wanted, int count, int place, struct level_part *part)
{
	const short index = wanted[place];
	struct scenario_structure_bsp_reference const *reference = TAG_BLOCK_GET_ELEMENT(
		&global_scenario_get()->structure_bsp_references, index, struct scenario_structure_bsp_reference);
	long bytes = (reference->file_size + SECTOR - 1) & ~(SECTOR - 1), at;
	static short lacked = NONE;

	if (reference->file_size <= (long)sizeof(struct level_part_header) || bytes > (long)PIECE * PIECES)
		return;
	do
		part->memory = (malloc)(bytes + STATE_COPY_SLACK);
	while (!part->memory && least_wanted_gives_memory(wanted, count, place));
	if (!part->memory)
	{
		if (lacked != index)
			platform_log("level part ahead: NO ROOM: no memory for part %d (%ld KB), which is wanted: it is asked for again",
				(int)index, bytes >> 10);
		lacked = index;
		return;
	}
	lacked = NONE;
	/* (where the copy at the switch is the quickest) */
	part->room = state_copy_place(part->memory, reference->base_address);
	part->index = index;
	part->tag_index = reference->structure_bsp.index;
	part->file_offset = reference->file_offset;
	part->file_size = reference->file_size;
	part->place = reference->base_address;
	part->asked_ms = system_milliseconds();
	part->state = PART_READING;
	part->pieces = 0;
	cache_file_reads_ahead(_cache_read_ahead);
	for (at = 0; at < bytes; at += PIECE, part->pieces++)
		part->requests[part->pieces] = cache_file_read(NONE, part->file_offset + at, MIN(bytes - at, PIECE),
			(byte *)part->room + at, &part->read_done[part->pieces], FALSE);
	cache_file_reads_ahead(_cache_read_asked_for);
}

void level_part_ahead_frame(void)
{
	short current = global_structure_bsp_index_get(), wanted[PARTS];
	int count, want, at;

	leaving_free();
	if (!is_on() || current == NONE || !global_scenario_get() || !cache_file_reads_are_async() ||
		global_scenario_get()->structure_bsp_references.count < 2 || !thread_there())
		return;
	for (at = 0; at < PARTS; at++)
	{
		struct level_part *part = &parts[at];

		if (part->state == PART_READING && read_result(part))
			part->state = PART_WAITS;
		if (part->state == PART_REFUSED && part->refused_at)
		{
			platform_log("level part ahead: part %d cannot be prepared (%s): it will be read when it is entered", (int)part->index,
				part->refused_at);
			part->refused_at = NULL;
		}
		if (part->state == PART_WAITS && !work)
			__atomic_store_n(&work, part, __ATOMIC_RELEASE);
	}
	if (frames++ % FRAMES_A_LOOK)
		return;
	count = next_parts(current, wanted);
	tell_expected(current, wanted, count);
	for (want = 0; want < count; want++)
	{
		struct level_part *room = NULL;

		for (at = 0; at < PARTS && !(parts[at].state != PART_FREE && parts[at].index == wanted[want]); at++)
			;
		if (at < PARTS)
			continue;
		/* a free place, or one whose part is not wanted any more and that nobody is at work on */
		for (at = 0; at < PARTS && !room; at++)
			if (parts[at].state == PART_FREE)
				room = &parts[at];
		for (at = 0; at < PARTS && !room; at++)
			if (wanted_place(parts[at].index, wanted, count) == count && may_go(&parts[at], count, want, count))
				part_free(room = &parts[at]);
		if (room)
		{
			ask_for(wanted, count, want, room);
			if (room->state != PART_FREE)
				platform_log("level part ahead: part %d asked for, after part %d", (int)wanted[want], (int)current);
		}
		/* (one at a time) */
		break;
	}
}

int level_part_ahead_take(long tag_index, long file_offset, long file_size, void *place)
{
	struct level_part *part = NULL;
	int at;

	in_use_leaves();
	taken = NULL;
	/* (the level's first part is read before anything can be known of it) */
	if (!is_on() || !frames)
		return 0;
	for (at = 0; at < PARTS; at++)
		if (parts[at].state != PART_FREE && parts[at].file_offset == file_offset && parts[at].tag_index == tag_index &&
			parts[at].file_size == file_size && parts[at].place == place)
			part = &parts[at];
	/* (the thread's work and the game's own use the same marks: never both at once) */
	thread_wait(part);
	if (part && part->state == PART_READING)
		reads_wait(part);
	if (part && part->state == PART_WAITS)
	{
		__atomic_store_n(&work, part, __ATOMIC_RELEASE);
		thread_wait(part);
	}
	if (!part || part->state != PART_PREPARED)
	{
		missed_count++;
		platform_log("level part ahead: the part entered was not prepared (%lu of %lu so far); there are: part %d %s, part %d %s, "
			"part %d %s", missed_count, missed_count + taken_count, (int)parts[0].index, state_names[parts[0].state],
			(int)parts[1].index, state_names[parts[1].state], (int)parts[2].index, state_names[parts[2].state]);
		if (part)
			part_free(part);
		return 0;
	}
	taken = part;
	platform_log("level part ahead: part %d was ready %lu ms after it was asked for, %lu ms ago", (int)part->index,
		part->ready_ms - part->asked_ms, system_milliseconds() - part->ready_ms);
	taken_count++;
	state_copy(place, part->room, (unsigned long)file_size);
	if (memory_stays())
	{
		in_use.memory = part->memory;
		in_use.place = place;
		in_use.room = part->room;
		in_use.bytes = (unsigned long)file_size;
		part->memory = NULL;
	}
	return 1;
}

int level_part_ahead_tables(struct structure_bsp *structure)
{
	struct level_part *part = taken;

	/* (the scenery's answers are for the part entered now, or none are) */
	level_part_objects_use(part ? &part->objects : NULL);
	if (part)
		memset(&part->objects, 0, sizeof(part->objects));
	if (!part)
		return 0;
	taken = NULL;
	if (part->culling)
		structure_culling_use_ahead(part->culling, structure);
	else
		structure_culling_structure_bsp_loaded();
	part->culling = NULL;
	path_edges_use(&part->edges, structure);
	part->edges.memory = NULL;
	collision_tree_use(&part->tree, global_bsp3d_get());
	part->tree.memory = NULL;
	part_free(part);
	return 1;
}

void level_part_ahead_map_gone(void)
{
	int at;

	level_part_script_map_gone();
	in_use_leaves();
	if (on <= 0)
		return;
	thread_wait(NULL);
	for (at = 0; at < PARTS; at++)
	{
		/* (the loader still writes to its memory) */
		if (parts[at].state == PART_READING)
			reads_wait(&parts[at]);
		if (parts[at].state != PART_FREE)
			part_free(&parts[at]);
	}
	taken = NULL;
	level_part_objects_use(NULL);
	frames = 0;
}

