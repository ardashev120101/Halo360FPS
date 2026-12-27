/*
XENON_LOADING.C (xsdk)

Halo 360 FPS: from Aurora's A to the main menu Halo's own loading screen is seen here too (2026-12-26: started from a slow USB stick the game left the screen black for twenty seconds, and whoever sees nothing for so long takes
his Xbox for stuck).

The loading screen itself, its light and how it goes over the picture, is the other back's file as it is, taken in below. There the launcher's ring is on the screen first and its hardware thread goes on with the light. Here nothing of ours stands before the game: the screen is ours once the drawing layer has taken the display (xbox360/graphics/chip_xsdk.inl, which calls xenon_loading_begins), and from then
on hardware thread 2 paints into the first of its two buffers, the one that is shown.

The drawing layer knows whoever paints there by the ring's names (xbox360/graphics/xgpu_ring.inl), which are below: it draws into the other buffer unseen until the game has something
to show, has us dim, waits until we are black, and the game fades in. Once we are black the game's own threads have hardware thread 2 (xenon_threads_lend).
*/
#include "xenon_loading_start.c"

#include "xbox360/layer.h"
#include "menus/loading_picture.h"
#include "xbox360/door.h"

/* xbox360/system/xenon_threads.c, xenon_split_draw.c */
void xenon_threads_lend(unsigned int hardware, int lent);
void xenon_threads_go_on(void);
int xenon_place_on(void);
int xenon_split_draw_wanted(void);

enum
{
	PAINTER = 2,                             /* the hardware thread: nothing of the game's runs there before its first picture */
	PICTURES_A_SECOND = 60,
	MOST_PICTURES = 180 * PICTURES_A_SECOND, /* no start takes so long: its last picture stays then, and the game's own come over it */
	LOOKS_APART = 2000                       /* between two looks at the clock: 32,000 cycles, ten millionths of a second */
};

static struct bootring_screen screen;
static void (*next_picture)(unsigned int light);
static volatile int turning, asked_to_stop, faded;
static volatile unsigned int fade_began, fade_milliseconds;     /* 0: it does not dim */

/* ---------- waiting, on any hardware thread: the system's drivers may want it */

static void a_moment(void)
{
	int turn;

	for (turn = 0; turn < LOOKS_APART; turn++)
		__asm__ volatile("or 31,31,31");
	door_turn();
}

/* ---------- on hardware thread 2 */

static unsigned int light_now(void)
{
	const unsigned int past = (unsigned int)((float)(ticks() - fade_began) / TICKS_A_MS);

	return !fade_milliseconds ? BRIGHT : past >= fade_milliseconds ? 0 : BRIGHT - past * BRIGHT / fade_milliseconds;
}

static void paints(void)
{
	unsigned int pictures;

	for (pictures = 0; !asked_to_stop && pictures < MOST_PICTURES; pictures++)
	{
		const unsigned int began = ticks(), light = light_now();

		next_picture(light);
		if (!light)
		{
			/* (it is over: a thread of the game's behind it may be what the next picture waits for. In a start straight into Keyes both stood still for good, halo_x165a, 2026-12-26) */
			__sync_synchronize();
			faded = 1;
			break;
		}
		while (ticks() - began < (unsigned int)(TICKS_A_MS * 1000.0f) / PICTURES_A_SECOND && !asked_to_stop)
			a_moment();
	}
	__sync_synchronize();
	turning = 0;
	xenon_threads_go_on();
}

/* ---------- the ring's names, for the drawing layer and the loading screen */

const struct bootring_screen *bootring_on(void) { return screen.words ? &screen : NULL; }

/* (no ring that dims first) */
void bootring_follow(unsigned int milliseconds, void (*next)(unsigned int light))
{
	(void)milliseconds;
	next_picture = next;
	turning = 1;
	__sync_synchronize();
	xenon_threads_lend(PAINTER, 1);
	if (xenon_run_thread_task(PAINTER, NULL, paints))
	{
		xenon_threads_lend(PAINTER, 0);
		turning = 0;
	}
}

int bootring_turning(void) { return turning; }

void bootring_fade_out(unsigned int milliseconds)
{
	fade_began = ticks();
	__sync_synchronize();
	fade_milliseconds = milliseconds ? milliseconds : 1;
}

int bootring_faded(void) { return faded; }

/* It has stopped when this comes back, and its memory is free again: by whoever stops it, for hardware thread 2 has none of the game's own threads on it until then, and only those may let memory go */
int bootring_stop(void)
{
	asked_to_stop = 1;
	while (turning)
		a_moment();
	if (next_picture)
	{
		next_picture = NULL;
		xenon_loading_start_over();
		xenon_loading_start_say();
	}
	screen.words = NULL;
	return 0;
}

/* ---------- on the game's thread */

/* the greys of our own picture, for whoever has none of the disc's on his drive (as in a level's loading: game/source/menus/loading_picture.c) */
static unsigned char *greys_ours(void)
{
	unsigned char *const file = malloc(LOADING_PICTURE_FILE_BYTES), *const greys = malloc(TEXELS);
	int row, x;

	if (file && greys)
	{
		loading_picture_ours(file);
		for (row = 0; row < LOADING_LIGHT_HIGH; row++)
			for (x = 0; x < LOADING_LIGHT_WIDE; x++)
				greys[row * LOADING_LIGHT_WIDE + x] = file[HEADER + ((LOADING_LIGHT_HIGH - 1 - row) * LOADING_LIGHT_WIDE + x) * TEXEL];
	}
	free(file);
	return greys;
}

static int is_there(const char *path)
{
	const int file = open(path, O_RDONLY);

	if (file >= 0)
		close(file);
	return file >= 0;
}

/* The display takes its picture from here now: the drawing layer's first buffer, black */
void xenon_loading_begins(uint32_t *words, int width, int height, int pitch)
{
	unsigned char *greys;

	/* (settings of a test's that give hardware thread 2 to somebody at once) */
	if (!xenon_place_on() || xenon_split_draw_wanted())
		return;
	screen = (struct bootring_screen){ words, width, height, pitch };
	greys = is_there(PICTURE) ? greys_read() : NULL;
	if (!greys)
		greys = greys_ours();
	if (greys && loading_light_prepare(greys, words, width, height, pitch) == 0)
	{
		follows = 1;
		bootring_follow(0, picture);
	}
	free(greys);
	printf("xenon: loading screen: %s, %dx%d, on hardware thread %d until the game draws\n", turning ? "it goes" : "NOT there: black", width, height, PAINTER);
}
