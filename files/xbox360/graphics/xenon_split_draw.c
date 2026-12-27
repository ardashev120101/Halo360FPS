/*
XENON_SPLIT_DRAW.C

Halo 360 FPS, coarse split piece 5: the game's drawing code on hardware thread 2
(role "draw"; D below), handed over a job at a time by the game's thread
(hardware thread 0; G), which waits for each. HALO_XENON_SPLIT_DRAW, off unless
set, needs HALO_XENON_PLACE (thread 2 kept free):
  1  the frame's drawing, the menus' drawing and the present are done by D
  2  and D has its own of what the step and the drawing share outside the
     game's state (halo_draw_side, game/source/drawing/render_interpolation.c), and
     the menus have a lock
Settings 3 (the drawing on its own copy of the game state) and 4 (G going on
beside the drawing: the overlap) were removed on 2026-12-16: the overlap could
not be made to add no controller delay and bought no frames on Wizard. They are refused and run as 0.

One job at a time, one word for its state: 0 none, 1 handed over, 2 being done.
G stores 1; D takes 1 to 2, does the job, stores 0. Both waits are
sched_yield's nap (low priority, xenon_threads.c), and G's polls the network and
the controller as its other waits do (xenon_wait_hook).
*/
#include <pthread.h>
#include <sched.h>
#include <stdio.h>
#include <stdlib.h>

#include "xbox360/layer.h"   /* (xenon_menu_quit) */
#include "xbox360/controllers/xenon_delay.h"
#include "xenon_split_draw.h"
#include "xenon_split_draw_asm.h"

#define TICKS_A_MILLISECOND 49875ul   /* of the time base */
#define REFRESH_TICKS (TICKS_A_MILLISECOND * 1000 / 60)

extern int xenon_place_on(void);                  /* xenon_threads.c */
extern void xenon_thread_next(const char *role);
void xenon_menu_frame(void);                      /* xenon_run.c */

volatile unsigned int xenon_draw_writer;

static struct
{
	int on;                      /* -1 not asked yet */
	int state __attribute__((aligned(128)));
	int game_still;              /* G is in a wait for the job */
	/* what D needs of G's, written before state is 1 */
	void (*job)(void) __attribute__((aligned(128)));
	struct processor_modes modes;
	/* D's, read by G with no job running */
	unsigned long job_ticks __attribute__((aligned(128)));   /* how long the last job took */
	unsigned long jobs_done;     /* since the start (G's) */
} split_draw = { .on = -1 };

/* G's counts since the last ten-second line; ticks of the time base */
static struct
{
	unsigned long line_at;
	unsigned long jobs, job_ticks, job_longest, job_over_refresh;
	unsigned long waits, wait_ticks, wait_longest;
} counted;

static pthread_mutex_t ui_lock;

static unsigned long microseconds(unsigned long ticks)
{
	return ticks * 20 / 997;
}

/* (measurement build: in the record of the game's frame it happened in) */
static void note_in_frame(int which, unsigned long ticks)
{
	/* (this folder is compiled the same for every build: the function is there in the measurement build only) */
	extern void xenon_parts_note(int which, long value) __attribute__((weak));

	if (xenon_parts_note)
		xenon_parts_note(which, (long)microseconds(ticks));
}

static int job_pending(void)
{
	return __atomic_load_n(&split_draw.state, __ATOMIC_SEQ_CST) != 0;
}

/* ---------- questions */

int xenon_on_draw_thread(void)
{
	return split_draw.on >= 2 && hardware_thread() == 2;
}

/* ---------- the menus' lock, recursive (a loading screen is drawn from inside the menus' work) */

void xenon_ui_lock(void)
{
	if (split_draw.on >= 2)
		pthread_mutex_lock(&ui_lock);
}

void xenon_ui_unlock(void)
{
	if (split_draw.on >= 2)
		pthread_mutex_unlock(&ui_lock);
}

/* ---------- D */

static void *draw_thread(void *unused)
{
	(void)unused;
	for (;;)
	{
		int handed = 1;
		unsigned long began;

		if (!__atomic_compare_exchange_n(&split_draw.state, &handed, 2, 0, __ATOMIC_SEQ_CST, __ATOMIC_SEQ_CST))
		{
			sched_yield();
			continue;
		}
		began = ticks_now();
		/* (G's rounding and exception modes, should the game have changed them; they do not come back from a job,
		and nothing in the game changes them today: _controlfp has no caller) */
		modes_set(&split_draw.modes);
		split_draw.job();
		split_draw.job_ticks = ticks_now() - began;
		xenon_draw_writer = 0;
		__atomic_store_n(&split_draw.state, 0, __ATOMIC_SEQ_CST);
	}
	return NULL;
}

/* ---------- on and off */

static int draw_thread_start(void)
{
	pthread_attr_t attributes;
	pthread_t thread;
	int made;

	/* (the game's drawing code is deep: the game's own thread has the program's whole stack) */
	pthread_attr_init(&attributes);
	pthread_attr_setstacksize(&attributes, 4 * 1024 * 1024);
	xenon_thread_next("draw");
	made = pthread_create(&thread, &attributes, draw_thread, NULL) == 0;
	if (made)
		pthread_detach(thread);
	pthread_attr_destroy(&attributes);
	return made;
}

/* 1 or 2 when HALO_XENON_SPLIT_DRAW asks for the drawing thread on hardware thread 2 (and HALO_XENON_PLACE allows
it), else 0; nothing started, nothing logged (it is also asked before the game draws) */
int xenon_split_draw_wanted(void)
{
	const char *setting = getenv("HALO_XENON_SPLIT_DRAW");

	return setting && setting[0] >= '1' && setting[0] <= '2' && xenon_place_on() ? setting[0] - '0' : 0;
}

int xenon_split_draw_on(void)
{
	static const char *const says[3] = {
		"by the game's thread",
		"on hardware thread 2, the game's thread waiting for it",
		"on hardware thread 2, with its own statics, the game's thread waiting for it" };

	if (split_draw.on < 0)
	{
		const char *setting = getenv("HALO_XENON_SPLIT_DRAW");
		int wanted = xenon_split_draw_wanted();

		split_draw.on = 0;
		if (setting && (setting[0] == '3' || setting[0] == '4'))
			printf("xenon: HALO_XENON_SPLIT_DRAW=%s is gone (the drawing's copy of the state and the overlap were removed "
				"2026-12-16): the drawing stays on the game's thread\n", setting);
		if (wanted)
		{
			pthread_mutexattr_t recursive;

			pthread_mutexattr_init(&recursive);
			pthread_mutexattr_settype(&recursive, PTHREAD_MUTEX_RECURSIVE);
			pthread_mutex_init(&ui_lock, &recursive);
			if (!draw_thread_start())
				wanted = 0;
			{
				extern int halo_draw_side_apart;   /* (game/source/drawing/render_interpolation.c) */

				halo_draw_side_apart = wanted >= 2;
			}
			split_draw.on = wanted;
		}
		printf("xenon: the game's drawing code is run %s (HALO_XENON_SPLIT_DRAW=%s)\n", says[split_draw.on],
			setting ? setting : "unset");
	}
	return split_draw.on;
}

/* ---------- G */

static void report(unsigned long now)
{
	if (counted.line_at && counted.jobs)
		printf("xenon: split draw: %lu jobs on hardware thread 2, %lu us each, longest %lu us, %lu longer than a refresh; "
			"the game's thread waited %lu times, %lu us each, longest %lu us\n", counted.jobs,
			microseconds(counted.job_ticks / counted.jobs), microseconds(counted.job_longest), counted.job_over_refresh,
			counted.waits, counted.waits ? microseconds(counted.wait_ticks / counted.waits) : 0,
			microseconds(counted.wait_longest));
	counted = (__typeof__(counted)){ .line_at = now };
}

/* until the job is over */
/* ---------- a call D asks G to make while G waits for D's job (Halo 360 FPS draw-reads: a texture's first use, which
the drawing only reads, loaded by G: xbox_texture_cache.c). One call at a time (D's only); its own word: 0 none, 1
asked, 2 being made by G. D withdraws one G has not taken within CALL_LIMIT_MS (1 -> 0); one G took it waits for. */
#define CALL_LIMIT_MS 2000
static struct
{
	int state __attribute__((aligned(128)));
	void (*call)(void *);
	void *argument;
	unsigned long calls, withdrawn;
} game_call;

/* G, in its wait for the job: a call D asked for, made */
static void game_call_serve(void)
{
	int asked = 1;

	if (__atomic_load_n(&game_call.state, __ATOMIC_SEQ_CST) != 1 ||
		!__atomic_compare_exchange_n(&game_call.state, &asked, 2, 0, __ATOMIC_SEQ_CST, __ATOMIC_SEQ_CST))
		return;
	/* (G writes calls down for the call's time, D waiting: a texture load's check of the textures in use is then
	the writer's, xenon_d3d_resource_busy, and does not wait for the frame D is drawing) */
	{
		unsigned int writer = xenon_draw_writer;

		xenon_draw_writer = 0;
		game_call.call(game_call.argument);
		xenon_draw_writer = writer;
	}
	game_call.calls++;
	__atomic_store_n(&game_call.state, 0, __ATOMIC_SEQ_CST);
}

int xenon_split_draw_call_game(void (*call)(void *), void *argument)
{
	unsigned long began = ticks_now();
	int asked = 1;

	/* (only D inside a job: G is then in wait_for_job until the job is over) */
	if (split_draw.on <= 0 || hardware_thread() != 2 || __atomic_load_n(&split_draw.state, __ATOMIC_SEQ_CST) != 2)
		return 0;
	game_call.call = call;
	game_call.argument = argument;
	__atomic_store_n(&game_call.state, 1, __ATOMIC_SEQ_CST);
	while (__atomic_load_n(&game_call.state, __ATOMIC_SEQ_CST) != 0)
	{
		if (ticks_now() - began > CALL_LIMIT_MS * TICKS_A_MILLISECOND &&
			__atomic_compare_exchange_n(&game_call.state, &asked, 0, 0, __ATOMIC_SEQ_CST, __ATOMIC_SEQ_CST))
		{
			game_call.withdrawn++;
			printf("xenon: split draw: a call to the game's thread not taken in %d ms: withdrawn (%lu so far)\n",
				CALL_LIMIT_MS, game_call.withdrawn);
			return 0;
		}
		asked = 1;
		sched_yield();
	}
	return 1;
}

static void wait_for_job(void)
{
	unsigned long before = ticks_now(), waited;

	__atomic_store_n(&split_draw.game_still, 1, __ATOMIC_SEQ_CST);
	while (job_pending())
	{
		game_call_serve();
		sched_yield();
	}
	__atomic_store_n(&split_draw.game_still, 0, __ATOMIC_SEQ_CST);
	waited = ticks_now() - before;
	note_in_frame(3, waited);
	counted.waits++;
	counted.wait_ticks += waited;
	if (waited > counted.wait_longest)
		counted.wait_longest = waited;
}

/* once a job, when it is over */
static void job_over(void)
{
	unsigned long now = ticks_now();

	split_draw.jobs_done++;
	note_in_frame(2, split_draw.job_ticks);
	counted.jobs++;
	counted.job_ticks += split_draw.job_ticks;
	if (split_draw.job_ticks > counted.job_longest)
		counted.job_longest = split_draw.job_ticks;
	if (split_draw.job_ticks > REFRESH_TICKS)
		counted.job_over_refresh++;
	if (now - counted.line_at >= 10000 * TICKS_A_MILLISECOND)
		report(now);
}

void xenon_frame_begins(void)
{
	/* (no drawing thread: the present gate, xenon_present_gate.h) */
	if (split_draw.on <= 0)
		xenon_present_gate_read();
	xenon_delay_read();
}

int xenon_split_draw_run(void (*job)(void))
{
	if (hardware_thread() != 0 || !xenon_split_draw_on())
		return 0;
	xenon_delay_hand_over();
	split_draw.job = job;
	modes_read(&split_draw.modes);
	xenon_draw_writer = 2;
	__atomic_store_n(&split_draw.state, 1, __ATOMIC_SEQ_CST);
	wait_for_job();
	job_over();
	/* (a quit to the launcher chosen in the frame just presented: this thread's to do) */
	if (xenon_menu_quit)
		xenon_menu_frame();
	return 1;
}

void xenon_split_draw_status(void)
{
	if (split_draw.on > 0)
		printf("halo: status: split draw: %lu drawing jobs done; the one now: %d (0 none, 1 handed over, 2 being done); the "
			"game's thread %s\n", split_draw.jobs_done, __atomic_load_n(&split_draw.state, __ATOMIC_SEQ_CST),
			split_draw.game_still ? "waits for it" : "does not wait for it");
}
