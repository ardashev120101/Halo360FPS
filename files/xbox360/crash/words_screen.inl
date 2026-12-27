/* words_screen.inl: see words_screen.h. Included by the file of a program's own words, so that no program's build has to name it.

   The page stays. A thread has crashed, the others go on for a moment, and the picture that was on its way comes onto the screen after the page.
   Until 2026-12-25 the page was drawn once: the published game's first planted crash showed it for a sixtieth of a second, then its menu, standing.
   So words_screen_look goes on looking: another place on the display, or other pixels in this one, and the page is drawn again.

   Its own drawing, and not libxenon's console: that one takes the screen's place from the display's registers without a look at what it got, puts
   whatever any thread prints over the page, and writes the whole picture back to memory after each letter. The letters are libxenon's. */
#include <stddef.h>
#include <stdint.h>
#include <ppc/cache.h>
#include <ppc/timebase.h>
#include <xenos/xenos.h>
#include "words_screen.h"

/* What a program inside the Xbox's own system says otherwise (xbox360/crash/words.c): where the display's registers are, where the processor sees a picture at the chip's address `base`, and what to do before a look at them
   when nothing may be on the display yet, or somebody else's picture */
#ifndef WORDS_DISPLAY
#define WORDS_DISPLAY 0xec806100ULL
#define WORDS_SEEN(base) ((base) | 0x80000000u)
#define WORDS_PICTURE_OURS(display)
#define WORDS_DISPLAY_ON() do { if (!xenos_is_initialized()) xenos_init(VIDEO_MODE_AUTO); } while (0)
#endif

#define PAGE_LETTERS 0xffffff00u
#define PAGE_LOOKS_MS 20          /* a look costs a third of a millisecond, and whoever calls may have other work in between */
#define PAGE_SAMPLES_APART 1056   /* pixels: a thousandth of a picture, each time further along a line */

extern const unsigned char fontdata_8x16[];   /* (libxenon's console.c) */
/* the loading picture's thread, in the programs that have it */
extern void bootring_crashed(void) __attribute__((weak));

static struct
{
	const char *head, *words, *small;   /* head NULL: no page */
	uint32_t background;
	uint32_t *pixels;                    /* where the page was drawn, NULL: nowhere yet */
	int width, height;
	uint32_t sum;                        /* page_sum as it was then */
	uint64_t looked;
} page;

/* where the display takes its picture from; 0 when its registers cannot be believed just now: some reads come back all ones while a game runs
   (xbox360/graphics/xgpu_display.inl, display_read), and what is written to such a place is somebody else's */
static int page_place(uint32_t **pixels, int *width, int *height)
{
	volatile uint32_t *display = (volatile uint32_t *)WORDS_DISPLAY;
	uint32_t base, across, down;
	int read;

	WORDS_PICTURE_OURS(display);
	base = display[4], across = display[13], down = display[14];
	for (read = 0; read < 2; read++)
		if (display[4] != base || display[13] != across || display[14] != down)
			return 0;
	if (base >= 0x20000000u || (base & 0xfff) || across < 320 || across > 1920 || down < 240 || down > 1080)
		return 0;
	*pixels = (uint32_t *)WORDS_SEEN(base);
	*width = (int)across;
	*height = (int)down;
	return 1;
}

/* (in memory a picture is whole tiles of 32 by 32) */
static uint32_t page_pixels(void)
{
	return (uint32_t)((page.width + 31) & ~31) * (uint32_t)((page.height + 31) & ~31);
}

/* a few of the picture's pixels as they are in memory, not in this thread's cache: the graphics chip writes past it */
static uint32_t page_sum(void)
{
	uint32_t count = page_pixels(), index, sum = 0;

	for (index = 0; index < count; index += PAGE_SAMPLES_APART)
		__asm__ volatile("dcbf 0,%0" : : "r"(page.pixels + index));
	__asm__ volatile("sync" : : : "memory");
	for (index = 0; index < count; index += PAGE_SAMPLES_APART)
		sum = (sum << 1 | sum >> 31) ^ page.pixels[index];
	return sum;
}

static void page_letter(int x, int y, int size, unsigned char letter)
{
	int tiles_width = (page.width + 31) & ~31, across, down;

	for (down = 0; down < 16 * size; down++)
		for (across = 0; across < 8 * size; across++)
			if (fontdata_8x16[letter * 16 + down / size] >> (7 - across / size) & 1)
			{
				int h = x + across, v = y + down;

				/* (the pixel's place: libxenon's console.c, console_pset32) */
				page.pixels[((v >> 5) * 32 * tiles_width + ((h >> 5) << 10) + (h & 3) + ((v & 1) << 2) + ((h & 31) >> 2 << 3) +
					((v & 31) >> 1 << 6)) ^ ((v & 8) << 2)] = PAGE_LETTERS;
			}
}

/* a text from the line y on, each letter 8 by 16 pixels times size, broken between words where the page ends: the line after it */
static int page_text(const char *text, int y, int size)
{
	int margin = page.width / 16, room = (page.width - 2 * margin) / (8 * size), column = 0;

	while (text && *text)
	{
		int length = 0;

		while ((unsigned char)text[length] > ' ')
			length++;
		if (column && column + length > room)
		{
			column = 0;
			y += 16 * size;
		}
		for (; length; length--, text++, column++)
			if (column < room && y + 16 * size <= page.height)
				page_letter(margin + column * 8 * size, y, size, (unsigned char)*text);
		if (*text == '\n')
		{
			column = 0;
			y += 16 * size;
		}
		else
			column++;
		if (*text)
			text++;
	}
	return y + 16 * size;
}

static void page_draw(void)
{
	int size = page.height >= 1080 ? 3 : page.height >= 720 ? 2 : 1, y;
	uint32_t count = page_pixels(), index;

	for (index = 0; index < count; index++)
		page.pixels[index] = page.background;
	y = page_text(page.head, page.height / 10, 2 * size) + 8 * size;
	y = page_text(page.words, y, size) + 8 * size;
	page_text(page.small, y, size > 1 ? size / 2 : 1);
	memdcbst(page.pixels, (int)(count * sizeof(uint32_t)));
	page.sum = page_sum();
}

void words_screen_look(void)
{
	uint32_t *pixels;
	int width, height;

	if (!page.head || (page.looked && tb_diff_msec(mftb(), page.looked) < PAGE_LOOKS_MS))
		return;
	page.looked = mftb();
	if (!page_place(&pixels, &width, &height))
		return;
	if (pixels == page.pixels && width == page.width && height == page.height && page_sum() == page.sum)
		return;
	page.pixels = pixels;
	page.width = width;
	page.height = height;
	page_draw();
}

void words_screen_say(unsigned int background, const char *head, const char *words, const char *small)
{
	uint64_t began = mftb();
	uint32_t *pixels;
	int width, height;

	if (bootring_crashed)
		bootring_crashed();
	/* (the display is on, whether this program has set its mode or took it as the launcher left it: setting it again would turn the television's
	   signal off and on. Only a program that comes before both sets it here) */
	while (!page_place(&pixels, &width, &height) && tb_diff_msec(mftb(), began) < 500)
		;
	if (!page_place(&pixels, &width, &height))
		WORDS_DISPLAY_ON();
	page.background = background;
	page.words = words;
	page.small = small;
	page.pixels = NULL;
	page.looked = 0;
	page.head = head;
	words_screen_look();
}
