/*
XENON_DELAY.C: see xenon_delay.h.

In the log every ten seconds: "xenon: delay: ...". Needs the two screen buffers
(the default); HALO_XENON_LAG=1 takes the display's call for itself, and then
there is no line.
*/
#include <stdio.h>
#include <string.h>

#include "xenon_delay.h"
#include "xbox360/graphics/xenon_split_draw.h"
#include "xbox360/graphics/xenon_split_draw_asm.h"

#define TICKS_A_MILLISECOND 49875ul
enum { BUCKETS = 256 };   /* of a millisecond; the last holds all longer ones */

/* xbox360/graphics/xgpu.c; stage 3: the display has taken the last finished picture, at xenon_screen_taken_at (with the
early flip, HALO_XENON_FLIP_OWN, that can be before the present that says so) */
extern void (*xenon_lag_frame)(int stage);
extern volatile unsigned int xenon_screen_taken_at;
#include "libraries/xenon-controllers/src/pads.h"   /* (pads_fresh_at, the last look at the bus; 0 none yet: Halo 360 FPS xenon-controllers) */

static struct delay_stamp game, handed;   /* the game's thread's; `handed` is read by the drawing's while its job runs */

/* the drawing layer's thread's */
static struct
{
	struct delay_stamp presented, shown_next;
	unsigned long last_us;
	unsigned long line_at, frames, sum_us, longest_us;
	unsigned short bucket[BUCKETS];
	unsigned short age_bucket[BUCKETS];   /* the state's age at the read, of the same frames */
} shown;

/* ---------- the game's thread */

void xenon_delay_read(void)
{
	unsigned long polled_at = pads_fresh_at();

	game.read_at = ticks_now();
	game.state_age = polled_at ? game.read_at - polled_at : 0;
	game.steps = 0;
}

void xenon_delay_step(void)
{
	game.steps++;
}

void xenon_delay_hand_over(void)
{
	handed = game;
}

struct delay_stamp xenon_delay_of_frame(void)
{
	struct delay_stamp *const its = hardware_thread() == 0 ? &game : &handed, stamp = *its;

	/* (a step counts with the first picture after it. Those of the loading screen between two maps come without a look at the controller: they had
	the last step's stamp, and counted with its age, up to seven seconds) */
	its->steps = 0;
	return stamp;
}

/* ---------- the drawing layer's thread */

static unsigned int bucket_at(const unsigned short *buckets, unsigned long count)
{
	unsigned long seen = 0;
	unsigned int bucket;

	for (bucket = 0; bucket < BUCKETS - 1; bucket++)
	{
		seen += buckets[bucket];
		if (seen > count)
			break;
	}
	return bucket;
}

static void report(unsigned long now)
{
	if (shown.line_at && shown.frames)
		printf("xenon: delay: controller's read to the picture on the screen, %lu frames with a step: median %u ms, mean %lu us, "
			"95th %u ms, longest %lu us; the state read was older by, since the bus's last poll: median %u ms, 95th %u ms\n",
			shown.frames, bucket_at(shown.bucket, shown.frames / 2), shown.sum_us / shown.frames,
			bucket_at(shown.bucket, shown.frames * 95 / 100), shown.longest_us, bucket_at(shown.age_bucket, shown.frames / 2),
			bucket_at(shown.age_bucket, shown.frames * 95 / 100));
	shown.frames = shown.sum_us = shown.longest_us = 0;
	memset(shown.bucket, 0, sizeof(shown.bucket));
	memset(shown.age_bucket, 0, sizeof(shown.age_bucket));
	shown.line_at = now;
}

static void display_took_picture(int stage)
{
	unsigned long now = xenon_screen_taken_at ? xenon_screen_taken_at : ticks_now(), us, age_ms;
	const struct delay_stamp *stamp = &shown.shown_next;

	if (stage != 3 || !stamp->steps)
		return;
	us = (now - stamp->read_at) * 20 / 997;
	age_ms = stamp->state_age / TICKS_A_MILLISECOND;
	shown.age_bucket[age_ms < BUCKETS - 1 ? age_ms : BUCKETS - 1]++;
	shown.last_us = us;
	shown.frames++;
	shown.sum_us += us;
	if (us > shown.longest_us)
		shown.longest_us = us;
	shown.bucket[us / 1000 < BUCKETS - 1 ? us / 1000 : BUCKETS - 1]++;
}

void xenon_delay_present(struct delay_stamp stamp)
{
	unsigned long now = ticks_now();

	if (!xenon_lag_frame)
		xenon_lag_frame = display_took_picture;
	shown.last_us = 0;
	shown.shown_next = shown.presented;
	shown.presented = stamp;
	if (now - shown.line_at >= 10000 * TICKS_A_MILLISECOND)
		report(now);
}

unsigned long xenon_delay_last(void)
{
	return shown.last_us;
}
