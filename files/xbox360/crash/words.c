/* words.c (2026-12-25): a page of words in the place of the picture (xbox360/crash/words_screen.h), inside the Xbox's own system: when Halo cannot begin or cannot go on, and after a crash of the game that everybody has. The same
   page as in the other version, whose code it is. Different here: the chip's registers and a picture's place, a display that may not be ours yet or shows a page of the system's, and that a button leads out, back to who
   started Halo: the console goes on, so nobody has to hold its power button. */
#include <malloc.h>
#include <stdint.h>
#include <string.h>
#include "xbox360/door.h"

#ifndef XGPU_SCREENS                       /* (the game's xbox360/places.h) */
#error "where the screen's two buffers lie"
#endif
enum { SCREENS_BYTES = 0x800000, PICTURE_AT = 4, RING_LOG2 = 12, RING_BYTES = 8 << RING_LOG2, ZONE_BYTES = 0x10000, READ_BLOCK = 6 };
extern void xenon_thread_yield(void), xenon_thread_nap(void);
int chip_ours;   /* 1: the chip has been given to us, and the display shows a screen buffer of ours (set here, or by xbox360/graphics/chip_xsdk.inl when the drawing begins) */

/* before the drawing has begun: the chip out of the system's hands, with a ring that nobody writes to and the first screen buffer, black. (xbox360/graphics/chip_xsdk.inl does it for the drawing) */
static void display_on(void)
{
	static struct door_chip chip;
	static struct door_work work;
	static int asked;
	volatile uint32_t *const black = (volatile uint32_t *)(XGPU_WINDOW + XGPU_SCREENS);
	unsigned char *room;
	uint32_t i;

	if (asked)
		return;
	asked = 1;
	room = memalign(RING_BYTES * 2, RING_BYTES * 2 + ZONE_BYTES);
	if (!room)
		return;
	memset(room, 0, RING_BYTES * 2 + ZONE_BYTES);
	for (i = 0; i < SCREENS_BYTES / 4; i++)
		black[i] = 0x000000FFu;
	chip = (struct door_chip){ .ring = (uint32_t)(uintptr_t)room - XGPU_WINDOW, .ring_log2 = RING_LOG2, .read_at = (uint32_t)(uintptr_t)room + RING_BYTES * 2 - XGPU_WINDOW, .read_block = READ_BLOCK, .screen = XGPU_SCREENS,
		.narrow = 1 };
	work = (struct door_work){ .kind = DOOR_CHIP, .with = &chip };
	door_give(&work);
	while (!work.done)
		xenon_thread_yield(), xenon_thread_nap();
	chip_ours = work.result >= 0;
}

/* 0: the display is the system's still, and nothing of it is touched. A page of the system's is on it: our first buffer in its place, in its own size */
static int picture_ours(volatile uint32_t *display)
{
	const uint32_t now = display[PICTURE_AT];

	if (!chip_ours)
		return 0;
	if (now < XGPU_SCREENS || now >= XGPU_SCREENS + SCREENS_BYTES)
	{
		door_size(0);
		display[PICTURE_AT] = XGPU_SCREENS;
	}
	return 1;
}

#define WORDS_DISPLAY 0x7FC86100u
#define WORDS_SEEN(base) ((base) + XGPU_WINDOW)
#define WORDS_PICTURE_OURS(display) do { if (!picture_ours(display)) return 0; } while (0)
#define WORDS_DISPLAY_ON() display_on()
#include <console/font_8x16.h>
#include "words_screen.inl"

/* ---------- the way out: A, B or START, once whatever was held when the page came has been let go; on the Xbox's media remote, too, whose presses come one by one: those from before the page do not count */

static int way_out(void)
{
	enum { START = 0x0010, A = 0x1000, B = 0x2000 };
	static int free_hands, asked_before;
	struct door_pad pads[4];
	uint32_t held = 0, key;
	int i;

	while ((key = door_key()) != 0)
		if (asked_before && (key == DOOR_KEY_A || key == DOOR_KEY_B || key == DOOR_KEY_START))
			return 1;
	asked_before = 1;

	door_pads(pads);
	for (i = 0; i < 4; i++)
		held |= pads[i].there ? pads[i].buttons & (START | A | B) : 0;
	if (!held)
		free_hands = 1;
	return held && free_hands;
}

/* xbox360/crash/xenon_stopped.c, in every turn of its wait */
int words_way_out(void) { return page.head && way_out(); }

/* ---------- a crash (xbox360/crash/fault.c), told on the thread that made it, which will do nothing else any more. When that is another than the game's first, the game goes on until somebody waits for that thread's work: its
   pictures would come over the page, and it would hear the same A. So the first thread shows the page from its next turn on and does nothing else any more, either. When it has not come in five seconds, it waits for the crashed
   one's work, no picture comes any more, and the crashed one shows the page itself. (The other version does it so, too) */

static const char *volatile report_waiting;
static volatile int report_taken;

const char *halo_version_long(void);   /* (the game's game/source/support/halo_version.c) */

static void stays(const char *report)
{
	static char small[1400];
	int i;

	for (i = 0; i < 4; i++)
		door_rumble((uint32_t)i, 0, 0);
	/* (put together by hand: the crashed thread has none of its own variables, and the C library's printing wants them) */
	strncpy(small, halo_version_long(), 300);
	strcat(small, "\n\n");
	strncat(small, report, sizeof(small) - 310);
	words_screen_say(0x30180c00u, "Halo has stopped",
		"Press A to leave Halo. Then it can be started again.\n\n"
		"If you want to help: take a picture of this screen and send it with a word about what you were doing.", small);
	while (!way_out())
	{
		words_screen_look();
		door_rest(5);
	}
}

static void crashed(void *told)
{
	const struct door_crash *const crash = told;
	int i;

	if (!crash->first)
	{
		report_waiting = crash->report;
		for (i = 0; i < 1000 && !report_taken; i++)
			door_rest(5);
		while (report_taken)
			door_rest(1000);
	}
	stays(crash->report);
}

/* the game's first thread, in each of its turns (xbox360/start/xenon_main.c). (No word more to the log: the crashed thread may hold its lock) */
void words_crash_turn(void)
{
	if (!report_waiting)
		return;
	report_taken = 1;
	stays(report_waiting);
	door_leave(1);
}

void words_crash_page(void) { door_crash_page(crashed); }
