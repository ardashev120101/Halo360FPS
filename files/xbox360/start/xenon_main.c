/*
XENON_MAIN.C (xsdk)

Halo 360 FPS, the Xbox 360 build inside the Xbox's own system, which Aurora starts. The start, the end and
what goes on beside the game. All that is asked of the system goes through the doors of xbox360/door.h, whose other side makes a thread on hardware thread 0 and calls xenon_ours_begins on it.
*/
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "xbox360/layer.h"
#include "xenon_run.h"
#include "xbox360/door.h"

/* xenon_memory.c */
void xenon_memory_initialize(void);
void xenon_memory_log_start(void);
void xenon_memory_totals(const char *when);
unsigned long xenon_memory_heap_bytes(void);
char const *halo_version_long(void);
void xenon_floor_begins(void);   /* xenon_floor.c */
int xenon_floor_beside(void);    /* the levels lie beside the program, and not in a drive's folder "halo" */
/* xbox360/crash/words.c: a button is pressed on a page of words; and the page after a crash */
int words_way_out(void);
void words_crash_page(void);
void words_crash_turn(void);
void xenon_record_begins(void);  

/* ---------- before anything else of ours runs */

/* the first thread's own variables, by register 2 (xenon_threads.c, "thread-local storage"); on libxenon the program's own start does it */
extern char xenon_tls_begin[], xenon_tls_end[];
static char first_own[96 * 1024] __attribute__((aligned(128)));

/* what runs before `main` in every C program (.init_array: the link gathers ours by themselves, for the system's side must not call them) */
extern void (*const ours_init_begin[])(void), (*const ours_init_end[])(void);

static void say(const char *line)
{
	door_say(line, (uint32_t)strlen(line));
}

int wire_begin(void);
__attribute__((noinline)) static void ours(void)
{
	void (*const *each)(void);
	int result;

	xenon_memory_initialize();
	for (each = ours_init_begin; each < ours_init_end; each++)
		(*each)();
	printf("halo for the Xbox 360, inside its own system\n");
	printf("halo: version %s\n", halo_version_long());
#ifdef HALO_NAMED   /* (a try's name: here, and not in the version's words, for which the whole game would be merged again) */
#define WORDS_OF(name) #name
#define NAMED(name) WORDS_OF(name)
	printf("halo: this one is %s\n", NAMED(HALO_NAMED));
#endif
	words_crash_page();
	xenon_floor_begins();
	wire_begin();   /* (nobody waits for it: the console's address takes the system its time) */
	/* (five of the game's functions by the vector unit, game/source/speed/vec_switch.h. Here and not among the settings that both backs share, for all of their tests ran inside the Xbox's own system) */
	setenv("HALO_XENON_VEC", "all", 1);
	xenon_run_settings();
	xenon_memory_log_start();
	xenon_run_prepare();
	printf("halo: starting the game\n");
	result = xenon_run_game();
	xenon_memory_totals("end of the game");
	printf("halo: the game returned %d; heap used %lu KB\n", result, xenon_memory_heap_bytes() >> 10);
	xenon_back_quit(result);
}

void xenon_ours_begins(void *unused)
{
	char line[200];

	(void)unused;
	if ((size_t)(xenon_tls_end - xenon_tls_begin) > sizeof(first_own))
	{
		say("halo: a thread's own variables have no room");
		door_leave(1);
	}
	memcpy(first_own, xenon_tls_begin, (size_t)(xenon_tls_end - xenon_tls_begin));
	__asm__ volatile("mr 2, %0" : : "r"(first_own + 0x7000));
	if (door_memory(XENON_PIECE_AT, XENON_PIECE_BYTES) != (void *)(XENON_WINDOW + XENON_PIECE_AT))
	{
		struct door_memory left;

		door_memory_left(&left, 1);
		snprintf(line, sizeof(line), "halo: no memory: %lu MB at %08lx are not to be had; free %lu MB, the largest piece %lu MB at %08lx", XENON_PIECE_BYTES >> 20, XENON_PIECE_AT, (unsigned long)left.free_kb >> 10,
			(unsigned long)left.piece_mb, (unsigned long)left.piece_at);
		say(line);
		door_leave(1);
	}
	ours();
}

/* ---------- layer.h, "the start and the end" */

void network_poll(void);   /* xbox360/network/wire.c */
volatile int xenon_menu_open;
static unsigned long clock_now(void)   /* (49,875 a millisecond) */
{
	unsigned long low;

	__asm__ volatile("mftb %0" : "=r"(low));
	return low;
}

/* The Xbox's Guide, its questions, a controller that has gone: while a page of the system's is on the screen the game stops as it does under our own menu on the other back (xenon_run.c, xenon_menu_frame) and hears no
controller. The drawing goes on, for the page lies over it (xbox360/guide/over_xsdk.inl) */
static void guide_looked_at(void)
{
	static unsigned long looked;
	const unsigned long now = clock_now();

	if (now - looked < 10 * 49875ul)
		return;
	looked = now;
	xenon_menu_open = (int)door_guide();
}

/* the television's shape, for the game's screen (game/source/platform/graphics/d3d8_gl.c, screen_mode_choose, which asks at every picture: the Xbox once) */
int xenon_television_wide(void)
{
	static int wide = -1;

	if (wide < 0)
	{
		wide = door_wide() != 0;
		printf("xenon: the television is %s\n", wide ? "a wide one" : "a 4:3 one");
	}
	return wide;
}

#define planted(thread) (void)(thread)

#define network_told() (void)0

void xenon_back_turn(void)
{
	planted(0);
	words_crash_turn();
	network_poll();
	network_told();
	guide_looked_at();
	if (words_way_out())
		xenon_back_quit(1);
}
void xenon_back_spare_work(unsigned int thread) { planted(thread); }
void xenon_back_logs_end(void)
{
}
void xenon_back_quit(int code)
{
	xenon_back_logs_end();
	fflush(stdout);
	door_leave((uint32_t)code);
}
unsigned long xenon_sound_silent(void);   /* xenon_sound.c */
void xenon_back_status(void)
{
	door_by_hand_so_far();
	printf("xenon: sound: the Xbox's side asked for %lu pieces that were not there, since the start\n", xenon_sound_silent());
}
void xenon_back_log_numbers(unsigned int numbers[4]) { memset(numbers, 0, 4 * sizeof(numbers[0])); }
int xenon_screen_wants_work(void) { return 0; }
void xenon_ring_stop(void) { }

/* (the page of words is xbox360/crash/words.c. When a button is pressed on it the program ends: the console goes on) */
const char *xenon_back_words(int which)
{
	const int beside = xenon_floor_beside();

	switch (which)
	{
	case XENON_WORDS_NO_LEVELS: return "The level files are missing: there is no ui.map in the folder maps beside Halo's default.xex.";
	case XENON_WORDS_LEVEL_AGAIN: return beside ? "Copy it into the folder maps beside Halo's default.xex again." : "Copy it into the folder halo/maps of the Halo drive again.";
	default: return "Press A to leave Halo. Then it can be started again.";
	}
}

/* ---------- the Xbox's Guide */

volatile int xenon_menu_quit;   /* (nothing is chosen there that is ours to do: the system ends the program itself) */
void xenon_back_menu_act(int action) { (void)action; }
struct controller_data_s;
/* (no menu of ours stands between: the library's state as it is. While a page of the system's is open the system says that nothing is held. Until 2026-12-26 this answered 0, and no controller did anything: the
tests' scripts press inside the game, and nobody had had one in his hand) */
int get_controller_data(struct controller_data_s *state, int place);   /* libraries/xenon-controllers/usb/pad_state.c */
int xenon_system_pad(struct controller_data_s *state, int place) { return get_controller_data(state, place); }

/* ---------- the processor: six of the system's threads, each tied to one hardware thread, carry ours (xenon_threads.c, hardware_loop) */

enum { CARRIER_STACK = 256 * 1024 };
static volatile uint32_t carrier_busy[6];
static void (*volatile carrier_task[6])(void);

static void carries(void *data)
{
	const uint32_t hardware = (uint32_t)data;

	carrier_task[hardware]();
	__atomic_store_n(&carrier_busy[hardware], 0, __ATOMIC_RELEASE);
}

void xenon_thread_startup(void) { }

int xenon_run_thread_task(int hardware, void *stack, void *task)
{
	uint32_t refused;

	(void)stack;   /* (the system's own) */
	if (__atomic_load_n(&carrier_busy[hardware], __ATOMIC_ACQUIRE))
		return 1;
	carrier_task[hardware] = (void (*)(void))task;
	__atomic_store_n(&carrier_busy[hardware], 1, __ATOMIC_RELEASE);
	refused = door_thread((uint32_t)hardware, carries, (void *)(uintptr_t)hardware, CARRIER_STACK);
	if (refused)
	{
		printf("xenon: FAULT: the system gives no thread on hardware thread %d: %08lx\n", hardware, (unsigned long)refused);
		door_leave(1);
	}
	return 0;
}

void data_breakpoint(void *address, int on_read, int on_write) { (void)address, (void)on_read, (void)on_write; }
unsigned long data_breakpoint_left(void) { return 0; }   /* (the register is not a program's to look at in here: the first thread that did stopped the console, 2026-12-25) */
