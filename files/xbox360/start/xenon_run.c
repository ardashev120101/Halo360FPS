/*
XENON_RUN.C

Halo 360 FPS, the Xbox 360 build: what goes on round the game on this console, whichever back lies under it (xbox360/layer.h): the
settings a run begins with, the turn a waiting thread gives to the network and the controllers, the host of the drawing
layer's work, the game's clock and sound stopped while the console's own menu is open, the end, and the status lines of a
test. The start itself, the next program and the power are a back's: its `main` calls xenon_run_settings, xenon_run_prepare
and xenon_run_game (xenon_run.h).

Until 2026-12-25 all of it was one file with libxenon's start, xenon_main.c.
*/

#include <pthread.h>
#include <sched.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "xbox360/layer.h"
#include "xbox360/network/xenon_internet.h"
#include "xenon_run.h"
#include "xbox360/graphics/xenon_split_draw.h"
#include "xbox360/crash/xenon_stopped.h"
#include "xbox360/system/xenon_waits.h"

void xenon_input_poll(void);               /* xenon_input.c */
extern volatile int xenon_sound_muted;     /* game/source/platform/sound/dsound_sdl.c: silence handed over, the mix left where it is */
/* xenon_memory.c */
unsigned long xenon_memory_heap_bytes(void);
void xenon_memory_totals(const char *when);
int halo_main(int argc, char **argv);      /* source/shell/shell_xbox.c's main, renamed when the program is linked */
/* xenon_threads.c */
extern void (*xenon_wait_hook)(void);
extern const char *volatile xenon_where[6];
extern void *volatile xenon_where_caller[6];
extern void *volatile xenon_main_callers[6][6];
extern unsigned long xenon_threads_started;
static volatile unsigned long polls;     /* how often the first thread has looked at the network */

static unsigned int hardware_thread(void)
{
	unsigned int id;

	__asm__ volatile("mfspr %0, 1023" : "=r"(id));
	return id;
}

static volatile int exit_asked;   /* exit's code + 1, from a thread other than the first */
char *error_get(void);   /* the game's last messages: source/cseries/errors.c */

/* called often by the game's loop (xenon_sdl.c's event poll): the network,
and the next build if the Mac has sent one. Only from the first hardware
thread: the network stack expects one thread. */
void xenon_poll(void)
{
	static int inside;
	static unsigned long last;
	unsigned long now;

	/* At most every two milliseconds: the game's waits call this in a tight
	loop (xenon_threads.c's spin), and each look at the network costs far
	more than the wait's own check (15 ms of a 296 ms frame in the first
	profile with drawing, 2026-11-30). The time base's low word, 49,875 ticks
	a millisecond. */
	__asm__ volatile("mftbl %0" : "=r"(now));
	if (now - last < 2 * 49875ul)
		return;
	last = now;
	/* (not from inside itself: taking a build prints, and printing may wait) */
	if (hardware_thread() == 0 && !inside)
	{
		/* (another thread called exit and waits in a stoppable loop: the quit is this thread's, __wrap_exit) */
		if (exit_asked)
		{
			int code = exit_asked - 1;

			exit_asked = 0;
			__wrap_exit(code);
		}
		inside = 1;
		polls++;
		xenon_back_turn();
		xenon_internet_turn();
		xenon_input_poll();   /* (the controller: xenon_input.c) */
		inside = 0;
	}
}

/* Offered by every thread that waits for a condition (xenon_threads.c): what the back has to do in spare time, and the game's own log's
file, debug.txt (source/cseries/errors.c) */
void xenon_log_work(unsigned int thread)
{
	xenon_back_spare_work(thread);
	if (thread == 5)
	{
		extern void xenon_debug_file_work(void);

		/* (from its first turn on lines are kept for this writer, so it has to go on: not when the thread only comes to ask the television) */
			xenon_debug_file_work();
	}
}

/* (HALO_XENON_PLACE) the host of T1's work: it only waits, and xenon_threads.c's waits on its hardware
thread do the work (xenon_d3d_idle_work), and the screen's refresh wait with it */
extern int xenon_place_on(void);
extern int xenon_split_t1_on(void);
extern void xenon_thread_next(const char *role);
int xenon_default_hook_thread(void)
{
	return xenon_split_t1_on() ? 4 : 3;
}
static void *t1_host(void *unused)
{
	(void)unused;
	/* (HALO_XENON_WAIT adaptive or predict: the wait stays at low priority and does the batches as they come,
	xenon_waits.c) */
	if (xenon_wait_mode != XENON_WAIT_SPIN)
	{
		static const volatile uint32_t never;

		for (;;)
			xenon_wait_word(XW_IDLE_WORK, &never, 0, 0);
	}
	for (;;)
		sched_yield();
	return NULL;
}

/* the game quitting. Every call of exit in the program comes here instead (the link wraps it): the C library's own would
leave the console with nothing to run. Here the last lines stay on the screen, and in our builds the console takes the next build */
void __wrap_exit(int code)
{
	/* (not the first hardware thread, e.g. an assertion in the game's drawing on thread 2: the quit is
	left to the game's thread, whose waits see it (xenon_poll), and this thread waits where
	xenon_threads_stop can end it: review 1, finding 7) */
	if (hardware_thread() != 0)
	{
		exit_asked = code + 1;
		for (;;)
			sched_yield();
	}
	xenon_back_logs_end();
	printf("halo: the game quit with code %d; heap used %lu KB. Waiting for the next build.\n", code,
		xenon_memory_heap_bytes() >> 10);
	xenon_stopped_by_quit(code, error_get());
	xenon_back_quit(code);
	for (;;)
		xenon_poll();
}

/* ---------- the console's own menu (Halo 360 FPS, 2026-12-06): the Xbox button's

Called by the game's thread at the start of each frame it hands over
(xenon_d3d.inl), a point between two frames where the game holds nothing. While
the menu is open the game's clock is stopped (game_time_set_paused, as the
game's own pause screen does) and its sound is paused (sound_pause), and the
console's sound thread hands over silence instead of mixing (xenon_sound_muted
in dsound_sdl.c: without new pieces libxenon would play its ring of old ones
round and round). The game still draws its frames, unchanged, with the menu
over them. Whatever the menu stopped is started again when it closes, and only
that: a pause the game had made itself is left as it was.
Nothing is stopped in a match with other consoles, which goes on behind the menu
as behind the game's own pause menu. Until 2026-12-26 the host's menu stopped
the match for him alone: on the others' screens his player and his bots ran on
by themselves; and a guest came out of his menu seconds behind everybody. */
typedef unsigned char halo_boolean;   /* (the game's boolean: source/cseries/cseries.h) */
halo_boolean game_time_get_paused(void);
void game_time_set_paused(halo_boolean paused);
void sound_pause(halo_boolean paused);
halo_boolean sound_is_active(void);
halo_boolean installed_home_trouble(const char *words);   /* game/source/levels/installed_maps.c */
halo_boolean ui_widgets_hold_game_time(void);   /* source/interface/ui_widget.c */
halo_boolean network_game_is_with_others(void);   /* source/networking/network_game_globals.c */

void xenon_menu_frame(void)
{
	static int stopped_clock, stopped_sound, paused_sound;
	const char *trouble;
	int open = xenon_menu_open, stops = open && !network_game_is_with_others();

	if (stops && !stopped_sound)
	{
		/* (the clock: only if the game had not stopped it itself, in its own pause menu; the sound likewise, for the two always stop
		together there (ui_widget.c, pause_game_time). Until 2026-12-23 it was asked for the sound manager alone, and the level was
		heard behind the campaign's pause menu once this menu had been opened and closed over it) */
		stopped_clock = !game_time_get_paused();
		if (stopped_clock)
			game_time_set_paused(1);
		/* (not before the sound manager is up: sound_pause calls its platform's functions) */
		paused_sound = stopped_clock && sound_is_active();
		if (paused_sound)
			sound_pause(1);
		stopped_sound = 1;
		xenon_sound_muted = 1;
		printf("halo: menu: the game is stopped (clock %s; sound %s and silenced)\n",
			stopped_clock ? "stopped" : "was already stopped by the game", paused_sound ? "paused" : "not active, or already paused by the game");
	}
	/* (a dialog of the game's that closed by itself behind this menu, a pulled-out controller's that was put back in say, has started both again) */
	if (stops && stopped_sound && !game_time_get_paused())
	{
		stopped_clock = 1;
		game_time_set_paused(1);
		paused_sound = sound_is_active();
		if (paused_sound)
			sound_pause(1);
	}
	if (!stops && stopped_sound)
	{
		/* (a dialog of the game's that opened behind this menu, a controller pulled out say, holds both until it is read, and lets them go itself) */
		int held = ui_widgets_hold_game_time();

		if (stopped_clock && !held)
			game_time_set_paused(0);
		if (paused_sound && !held)
			sound_pause(0);
		xenon_sound_muted = 0;
		stopped_clock = stopped_sound = 0;
		printf("halo: menu: the game goes on\n");
	}
	/* (told once the message is on the screen: another one may be there first. Not behind this menu: in a match it goes away by itself) */
	if (!open && hardware_thread() == 0 && (trouble = xenon_files_trouble()) != NULL && installed_home_trouble(trouble))
		xenon_files_trouble_told();
	/* (what was chosen only on the game's thread: it may poll the network, stop the threads and run the next
	program. With HALO_XENON_SPLIT_DRAW the present is on hardware thread 2 and xenon_split_draw_run
	calls this again on the game's thread: review 1, finding 1) */
	if (xenon_menu_quit && hardware_thread() == 0)
	{
		int action = xenon_menu_quit;

		xenon_menu_quit = 0;
		xenon_back_menu_act(action);
	}
}

/* ---------- the settings */

static const char *const settings[][2] = {
	{ "HALO_DATA_ROOT", "." },   
	{ "HALO_SAVE_ROOT", "./saves" },   /* (the data drive: a map unpacked is up to 262 MB) */
	{ "HALO_CONFIG_FILE", "ram:/config.toml" }, /* (the settings file: not on the read-only drive) */
	{ "HOME", "ram:/home" },
	{ "HALO_NULL_RENDERER", "1" },
	/* (what our drives have in halo/play/xenon.txt, but for HALO_UNLOCK_ALL_LEVELS: there every level is open, for trying; here each opens when the one before is won, as on the Xbox) */
	{ "HALO_XENON_DRAW", "1" },
	{ "HALO_XENON_NATIVE_TEXTURES", "1" },
	{ "HALO_XENON_SHORT_SHADERS", "1" },
	/* (play over the internet: off. Its lists' addresses are in files on the Halo drive, else OpenCE's own; no address is asked for that shows a
	router's outside, for a guest needs none; and of the two lists the brokers' alone, the other needs HTTPS) */
	{ "HALO_NET_ONLINE", "false" },
	{ "HALO_NET_BROKERS_FILE", "./brokers.txt" },
	{ "HALO_NET_MASTERS_FILE", "./masters.txt" },
	{ "HALO_NET_STUN", "" },
	{ "HALO_NET_LISTINGS", "brokers" },
	{ "HALO_UPDATE_AUTO", "false" },
	{ "HALO_DISCORD_APPLICATION", "" },
	/* (The sound's 3D filter, its reverberation and the Xbox's own resampler are on, as on a PC, since 2026-12-22: worked out in blocks by the
	vector unit they cost less than the plain sound did, dsound_mix_blocks.inl. They were off here from 2026-11-30 on, when mixing 10 ms of
	sound with them took longer than 10 ms. HALO_HRTF=false, HALO_REVERB=false and HALO_AUDIO_RESAMPLER=linear take them away.) */
	/* The frame's work on all six hardware threads, the phases built in (Halo 360 FPS 2026-12-21: built in,
	not left as switches): the tick's objects and the actors' thinks as blocks of the frame's
	scheduler, its six loops waiting on a word; the drawing's reads, blocks and parts on them too; the drawing's index
	ranges and the culling by vectors. A drive's xenon.txt line NAME= still takes one away. */
	{ "HALO_XENON_TICK_MT", "2" },
	{ "HALO_XENON_TICK_MT_UNSAFE", "1" },
	{ "HALO_XENON_TICK_SCHED", "1" },
	{ "HALO_XENON_TICK_AI", "3" },
	{ "HALO_XENON_SCHED_WAIT", "word" },
	{ "HALO_XENON_SCHED_LOOPS", "6" },
	{ "HALO_XENON_SCHED_STACK_KB", "512" },
	{ "HALO_XENON_DRAW_READS", "0x3fffe" },
	{ "HALO_XENON_DRAW_BLOCKS", "0x1e" },
	{ "HALO_XENON_DRAWFAST", "31" },
	{ "HALO_XENON_CULL", "2" },
};

void xenon_run_settings(void)
{
	unsigned int index;

	for (index = 0; index < sizeof(settings) / sizeof(settings[0]); index++)
		setenv(settings[index][0], settings[index][1], 1);
}

/* ---------- the last steps before the game, and the game */

void xenon_run_prepare(void)
{
	xenon_wait_hook = xenon_poll;
	/* (the thread that hands frames to the GPU from its waits, if any: xenon_threads.c, xbox360/graphics/xgpu.c) */
	{
		extern int xenon_idle_work_thread;
		const char *setting = getenv("HALO_XENON_EMIT_THREAD");

		if (setting && atoi(setting) >= 1 && atoi(setting) <= 5)
			xenon_idle_work_thread = atoi(setting);
		/* (T1, temporary: replaced by the multithreaded game loop) the game's draw calls done by hardware thread 3 unless HALO_XENON_HOOK_THREAD says
		otherwise (0: done at once, on the game's thread; on by default since 2026-12-05) */
		setting = getenv("HALO_XENON_HOOK_THREAD");
		if ((setting ? atoi(setting) : xenon_default_hook_thread()) >= 1 && (setting ? atoi(setting) : xenon_default_hook_thread()) <= 5)
			xenon_idle_work_thread = setting ? atoi(setting) : xenon_default_hook_thread();
		/* (HALO_XENON_PLACE: a thread of its own hosts T1's work, done from its waits; before, it was
		whichever of the game's threads the hardware thread had) */
		if (xenon_place_on() && xenon_idle_work_thread >= 1)
		{
			pthread_t host;

			xenon_thread_next("t1");
			if (pthread_create(&host, NULL, t1_host, NULL) == 0)
				pthread_detach(host);
		}
	}
	/* (an experiment: how long a waiting thread naps at low priority in each turn of its wait; xenon_threads.c) */
	{
		extern int xenon_spin_turns;
		const char *setting = getenv("HALO_XENON_SPIN");

		if (setting && atoi(setting) > 0)
		{
			xenon_spin_turns = atoi(setting);
			printf("xenon: a waiting thread naps %d turns at low priority (HALO_XENON_SPIN)\n", xenon_spin_turns);
		}
	}
}

int xenon_run_game(void)
{
	static char *arguments[] = { "halo", NULL };

	xenon_memory_totals("start of the game");
	return halo_main(1, arguments);
}
