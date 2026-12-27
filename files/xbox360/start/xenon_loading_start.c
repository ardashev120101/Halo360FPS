/*
XENON_LOADING_START.C

Halo 360 FPS: from Play to the main menu Halo's own loading screen is seen (2026-12-22, a player: "everywhere we use the ring,
let's use this loading screen instead (in the game). leave launcher alone").

The launcher leaves its ring on the screen, and the game keeps it turning. The loading screen's picture is on
the drive (./maps/loading.tga, from the disc), which can be read about ten seconds after
the game began: its network and its USB start first. From then on the ring dims, and its hardware thread paints the loading
screen (xenon_loading_light.c) until the game draws. The drawing layer has the ring dim then (xbox360/graphics/xgpu_ring.inl), and so it does this.

The light goes across as in a level's loading (source/interface/progress_bar.c, progress_bar_render), by the clock: nothing
says how far the start is. What is left of a start by then has taken 12 to 15 seconds (16 filmed ones), and one way takes
SWEEP_SECONDS, so the light is still on the picture when the game comes; a longer start sees it go across again.
A level's loading begins and ends in the dark, the light outside the picture for a twelfth of the time at each end. Here that
would be a black screen after the ring, so the light begins on the picture's left part (from its edge, 0.08, it took two
thirds of a second to be seen: filmed), and starts again as soon as it has gone out at the right.
*/

#include <fcntl.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>

#include "xenon_loading_light.h"
#include "xenon_loading_start.h"

/* the launcher's loading ring, in the game's build of it */
struct bootring_screen
{
	uint32_t *words;
	int width, height;
	int pitch;
};
const struct bootring_screen *bootring_on(void);
void bootring_follow(unsigned int milliseconds, void (*next)(unsigned int light));

#define PICTURE "./maps/loading.tga"
#define RING_DIMS_MS 250
#define SWEEP_SECONDS 20
#define SWEEP_FROM 0.13f                  /* the light's middle a little inside the left edge */
#define SWEEP_TO 0.88f                    /* and where the picture has nothing more for it, near the right one */
#define BRIGHT 4096                       /* the light as it is made: bootring_follow */
#define TICKS_A_MS 49875.0f               /* the time base: 49.875 MHz */

enum { HEADER = 18, TEXEL = 3, TEXELS = LOADING_LIGHT_WIDE * LOADING_LIGHT_HIGH, PICTURE_BYTES = HEADER + TEXELS * TEXEL };

/* written by the ring's hardware thread, read once it is over */
static struct
{
	unsigned int began, pictures, longest, sum;   /* the time base's low word; ticks */
	float across, wobble;                         /* progress_bar_render's last_t and wobble_phase */
	unsigned int sweeps, light;
} shown;
static int follows, over, said;

static unsigned int ticks(void)
{
	unsigned int low;

	__asm__ volatile("mftbl %0" : "=r"(low));
	return low;
}

/* ---------- on the ring's hardware thread, sixty times a second */

static void picture(unsigned int light)
{
	const unsigned int now = ticks(), before = shown.pictures ? shown.light : BRIGHT;
	unsigned int took;

	if (!shown.pictures)
	{
		shown.began = now;
		shown.across = SWEEP_FROM;
	}
	shown.light = light;
	if (!light && !before)
		return;                            /* (black already) */
	if (light < BRIGHT)
		/* (the game draws: no more light, and what is there goes with the ring's own fading) */
		loading_light_picture(0.0f, before ? (float)light / (float)before : 0.0f);
	else
	{
		const float sweeps = (float)(now - shown.began) / (TICKS_A_MS * 1000.0f * SWEEP_SECONDS);

		if ((unsigned int)sweeps != shown.sweeps)
		{
			/* (it has gone out; it begins again as it did at first, and does not go back through the picture) */
			shown.sweeps = (unsigned int)sweeps;
			shown.across = SWEEP_FROM;
			shown.wobble = 0.0f;
		}
		shown.wobble += 0.01f;
		shown.across += (sinf(shown.wobble) * 0.05f + SWEEP_FROM + (sweeps - (float)shown.sweeps) * (SWEEP_TO - SWEEP_FROM) - shown.across) * 0.2f;
		loading_light_picture(shown.across, shown.across < 0.9f ? 0.9f : 0.9f - (shown.across - 0.9f) * 9.0f);
	}
	took = ticks() - now;
	shown.sum += took;
	if (took > shown.longest)
		shown.longest = took;
	shown.pictures++;
}

/* ---------- on the game's thread */

/* the picture's greys, the top row first. The file is as the disc has it: 320 by 240, 24 bits a texel, its three colours the
same grey, the lowest row first. In one read: this drive takes as long for a few bytes as for all of them */
static unsigned char *greys_read(void)
{
	unsigned char *const file = malloc(PICTURE_BYTES), *const greys = malloc(TEXELS);
	const int drive = file && greys ? open(PICTURE, O_RDONLY) : -1;
	const int whole = drive >= 0 && read(drive, file, PICTURE_BYTES) == PICTURE_BYTES;
	const int known = whole && !file[0] && !file[1] && file[2] == 2 && (file[12] | file[13] << 8) == LOADING_LIGHT_WIDE &&
		(file[14] | file[15] << 8) == LOADING_LIGHT_HIGH && file[16] == TEXEL * 8 && !(file[17] & 0x20);
	int row, x;

	if (drive >= 0)
		close(drive);
	for (row = 0; known && row < LOADING_LIGHT_HIGH; row++)
		for (x = 0; x < LOADING_LIGHT_WIDE; x++)
			greys[row * LOADING_LIGHT_WIDE + x] = file[HEADER + ((LOADING_LIGHT_HIGH - 1 - row) * LOADING_LIGHT_WIDE + x) * TEXEL];
	free(file);
	if (known)
		return greys;
	printf("xenon: loading screen: %s: the ring stays\n", drive < 0 ? "no " PICTURE ", or no memory for it" :
		whole ? PICTURE " is not the picture it knows" : PICTURE " could not be read");
	free(greys);
	return NULL;
}

void xenon_loading_start(void)
{
	const struct bootring_screen *screen = bootring_on();
	const unsigned int from = ticks();
	unsigned char *greys = screen && !follows ? greys_read() : NULL;
	unsigned int read_at;

	if (!greys)
		return;
	read_at = ticks();
	if (loading_light_prepare(greys, screen->words, screen->width, screen->height, screen->pitch) != 0)
		printf("xenon: loading screen: no memory for it, or a screen of %dx%d: the ring stays\n", screen->width, screen->height);
	else
	{
		follows = 1;
		bootring_follow(RING_DIMS_MS, picture);
		printf("xenon: loading screen: it follows the ring, %dx%d; its picture read in %.1f ms, made ready in %.1f ms\n",
			screen->width, screen->height, (read_at - from) / (double)TICKS_A_MS, (ticks() - read_at) / (double)TICKS_A_MS);
	}
	free(greys);
}

void xenon_loading_start_over(void)
{
	loading_light_free();
	over = 1;
}

void xenon_loading_start_say(void)
{
	if (!follows || !over || said)
		return;
	said = 1;
	printf("xenon: loading screen: %u pictures from the ring to the game, %.1f ms each, the longest %.1f ms; %u whole sweeps\n",
		shown.pictures, shown.sum / (double)TICKS_A_MS / (shown.pictures ? shown.pictures : 1), shown.longest / (double)TICKS_A_MS, shown.sweeps);
}
