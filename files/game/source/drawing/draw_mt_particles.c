/*
DRAW_MT_PARTICLES.C

Halo 360 FPS (2026-12-16, stage S2; since 2026-12-19 for draw-blocks' particle
chunks only, HALO_XENON_DRAW_BLOCKS bit 0x4): the questions the particles pass's shared pieces ask, so that the pass's
chunks can run as blocks beside the game's thread's other passes. What the pass shares with those passes, found by the
pass audit, and how each is kept apart:
  - the transparent queue: each chunk's groups are staged in its slot (rasterizer_transparent_geometry.c) and added
    after the game's thread's own at the join, in the order made: the order a single thread gives;
  - the directors' perspective and facing (director.c writes a cache in the director when asked): answered in a chunk
    from director_helper_hand_over, filled on the game's thread before the blocks by the same functions;
  - the view-model projection (view_fov.c): it changes the cameras every pass reads, so a frame with a particle
    attached to the first-person weapon while the projection would apply runs the pass on the game's thread; in a
    chunk the projection's depth is counted apart and nothing applied;
  - the texture cache and the dynamic vertices and triangles: with bit 0x8 each thread's own ranges and the drawn
    lookups' lists (draw_geometry_slots.c); else (and for a texture that is not the cache's: the letters') the lock below, taken
    by any thread only while others may be drawing, the chunks or the parts of the picture (draw_parts.h);
    a chunk never loads a texture (a texture not there is asked for with loading at the join, xbox_texture_cache.c);
  - particles whose owner is gone: deleted at the join (render_particles), in the order found;
  - the local random numbers: the weather and systems chunks draw from their own copy of the local seed, which is
    moved on at the join by as many numbers as they drew (random_math.c).
(The single job on draw-mt's helper thread, HALO_XENON_DRAW_MT_PARTICLES, went with the helper, 2026-12-19.)
*/

#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <time.h>

void platform_log(char const *format, ...);   /* (the game's log: a whole line at once, the console's and the Mac's) */

#include "draw_mt_particles.h"
#include "draw_mt_particle_chunks.h"
#include "draw_parts.h"
#include "scheduler/job_sched.h"
#include "scheduler/wait_near.h"

#ifdef HALO_XENON
#include "xbox360/graphics/xenon_split_draw_asm.h"
/* the time base's lower half, 49.875 MHz (it wraps every 86 s: only differences are used) */
static unsigned long now_ticks(void) { return ticks_now(); }
static unsigned long ticks_to_us(unsigned long ticks) { return (unsigned long)((unsigned long long)ticks * 1000ull / 49875ull); }
#else
#include <sched.h>
#ifndef CLOCK_MONOTONIC
#define CLOCK_MONOTONIC 1   /* (the x86 reference build compiles with __STRICT_ANSI__, which hides it; Linux's value) */
#endif
static unsigned long now_ticks(void)
{
	struct timespec t;

	clock_gettime(CLOCK_MONOTONIC, &t);
	return (unsigned long)t.tv_sec * 1000000ul + (unsigned long)t.tv_nsec / 1000ul;
}
static unsigned long ticks_to_us(unsigned long ticks) { return ticks; }
#endif

int draw_mt_particles_on_helper(void)
{
	return draw_mt_chunks_current() != NULL;
}

/* the shared pieces' lock: a word with its owner and a depth, taken with one compare-and-swap; nestable.
A waiter waits in place (wait_near.h).
It is taken only while more than one thread may be drawing (shared_by_several), and that may change between a thread's taking it and
its giving it back: the game's thread joins the chunks while a part of the picture is being recorded. So whoever gives back asks
whether the lock is his, never whether others are still out. Until 2026-12-23 he asked that: a part (the HUD, whose letters ask for
their texture here) kept the lock when the chunks were joined under it, and the next one to ask for it waited for ever, with the
game's thread waiting for him (halo_dd103a: a match of four players after a second, Two Betrayals after half a minute) */
static struct
{
	unsigned long owner;     /* 0 free, else the owner's thread (pthread_self) */
	long depth;              /* the owner's */
	void *volatile taken_at; /* who asked for it (draw_mt_shared_enter's caller) */
} __attribute__((aligned(128))) shared;

/* (the Mac's pass audit, sets it: accesses both made under the lock are kept apart) */
void (*draw_mt_shared_lock_hook)(int take);

/* the lock's contended takes and the time waited, by the scheduler's slot of who waited (0: the game's thread), written
by that thread only, read by the game's thread for its line */
static struct
{
	unsigned long contended, wait_ticks;
	unsigned char room[128 - 2 * sizeof(unsigned long)];
} __attribute__((aligned(128))) lock_counts[SCHED_SLOTS];

#define WAITED_LONG_US 2000000ul   /* (it is held for microseconds: whoever waits this long says who has it) */

static void shared_lock(int take)
{
	unsigned long me = (unsigned long)(uintptr_t)pthread_self();

	if (take)
	{
		if (__atomic_load_n(&shared.owner, __ATOMIC_ACQUIRE) == me)
			shared.depth++;
		else
		{
			unsigned long expected = 0;

			if (!__atomic_compare_exchange_n(&shared.owner, &expected, me, 0, __ATOMIC_ACQUIRE, __ATOMIC_RELAXED))
			{
				unsigned long began = now_ticks(), near_since = 0;
				int slot = job_sched_current_slot(), who = slot > 0 && slot < SCHED_SLOTS ? slot : 0, said = 0;

				do
				{
					/* (2026-12-17: a nap alone never gave a turn: a waiter sharing its hardware thread with the loader
					could wait forever while the lock's holder waited for a load only the loader can do. wait_near gives one in the end) */
					wait_near(&near_since);
					if (!said && ticks_to_us(now_ticks() - began) > WAITED_LONG_US)
					{
						said = 1;
						platform_log("draw: FAULT: the drawing's shared lock is thread %08lx's, %ld deep, taken at %p; thread %08lx has "
							"waited for it for two seconds", shared.owner, shared.depth, shared.taken_at, me);
					}
					expected = 0;
				} while (!__atomic_compare_exchange_n(&shared.owner, &expected, me, 0, __ATOMIC_ACQUIRE,
					__ATOMIC_RELAXED));
				__atomic_add_fetch(&lock_counts[who].contended, 1, __ATOMIC_RELAXED);
				__atomic_add_fetch(&lock_counts[who].wait_ticks, now_ticks() - began, __ATOMIC_RELAXED);
			}
			shared.depth = 1;
		}
		if (draw_mt_shared_lock_hook)
			draw_mt_shared_lock_hook(1);
	}
	else
	{
		if (draw_mt_shared_lock_hook)
			draw_mt_shared_lock_hook(0);
		if (--shared.depth == 0)
			__atomic_store_n(&shared.owner, 0, __ATOMIC_RELEASE);
	}
}

static int shared_by_several(void) { return draw_mt_chunks_active() || draw_parts_out(); }
static int shared_is_mine(void)
{
	return __atomic_load_n(&shared.owner, __ATOMIC_RELAXED) == (unsigned long)(uintptr_t)pthread_self();
}

void draw_mt_shared_enter(void)
{
	/* (whoever has it counts every use inside, or the inner one's end would give it back for the outer one) */
	if (shared_by_several() || shared_is_mine())
	{
		shared_lock(1);
		if (shared.depth == 1)
			shared.taken_at = __builtin_return_address(0);
	}
}

void draw_mt_shared_leave(void)
{
	if (shared_is_mine())
		shared_lock(0);
}

void draw_mt_shared_lock_line(void)
{
	char text[240];
	int at = 0, who;

	for (who = 0; who < SCHED_SLOTS; who++)
	{
		unsigned long contended = __atomic_exchange_n(&lock_counts[who].contended, 0, __ATOMIC_RELAXED);
		unsigned long waited = __atomic_exchange_n(&lock_counts[who].wait_ticks, 0, __ATOMIC_RELAXED);

		if (contended)
			at += snprintf(text + at, sizeof(text) - (size_t)at, " %d: %lu waited, %lu us;", who, contended,
				ticks_to_us(waited));
	}
	if (at)
		platform_log("jobs: lock waits since the last line (0 the game's thread):%s", text);
}

void draw_mt_particles_note_d3d_call(void)
{
	struct particle_chunk *chunk = draw_mt_chunks_current();

	if (chunk)
		draw_mt_chunks_note_d3d_call(chunk);
}

int draw_mt_particles_defer_delete(long particle_index)
{
	struct particle_chunk *chunk = draw_mt_chunks_current();

	return chunk ? draw_mt_chunks_defer_delete(chunk, particle_index) : 0;
}
