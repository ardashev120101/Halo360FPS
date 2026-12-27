/*
XENON_HUDWORK.C

Halo 360 FPS, the Xbox 360 build: the thread that makes the HUD's pictures nobody knew ahead. Who does what, and
in which orders: xenon_hudwork.h.
*/

#include "xenon_hudwork.h"

#include "libraries/zlib/zlib_prefixed.h"

#include <pthread.h>
#include <stdlib.h>
#include <string.h>

void platform_log(char const *format, ...);
void xenon_thread_next(const char *role);          /* xenon_threads.c */
void xenon_thread_yield(void);
extern volatile int xenon_threads_stopping;

/* the PNGs and the sums (game/source/platform/graphics/hud_hires.c): the caller frees what they return */
unsigned long *hud_hires_override_pixels(long asset, unsigned long *width, unsigned long *height);
unsigned long *hud_hires_button_pixels(long asset, unsigned long *width, unsigned long *height);
unsigned long *hud_hires_upscale_argb(const unsigned long *argb, unsigned long width, unsigned long height, long kind);

/* the form the GPU keeps such a picture in, and rows of it written so (xbox360/graphics/xgpu.h) */
void xenon_gpu_hud_form(const unsigned long *top, unsigned int width, unsigned int height, int meters, struct xenon_gpu_hud_form *form);
unsigned long xenon_gpu_hud_encode(const struct xenon_gpu_hud_form *form, const unsigned long *words, unsigned int width,
	unsigned int rows, void *out);

enum { _free, _asked, _making, _done };
#define SLOTS 8

static struct
{
	int state;               /* atomic: whose the rest is (xenon_hudwork.h) */
	int dropped;             /* the layer's: nobody wants the result */
	struct xenon_hudwork job;
} slots[SLOTS];
static int running;          /* atomic: 1 from the game's thread's start of the maker to the maker's last act */

/* ---------- the pictures */

/* a picture of 32-bit ARGB words and each level below it, half the size (each texel the rounded mean
of the four above it, the box filter glGenerateMipmap uses on the Mac), down to one texel: levels[0]
is the picture itself, the others are the caller's to free. Their number; fewer if memory runs out */
unsigned int xenon_mip_chain(unsigned long *argb, unsigned long width, unsigned long height,
	unsigned long *levels[13])
{
	unsigned int count = 1;

	levels[0] = argb;
	while (count < 13 && (width > 1 || height > 1))
	{
		unsigned long half_width = width > 1 ? width / 2 : 1, half_height = height > 1 ? height / 2 : 1;
		unsigned long *above = levels[count - 1], *below = malloc(half_width * half_height * 4), x, y;

		if (!below)
			break;
		for (y = 0; y < half_height; y++)
			for (x = 0; x < half_width; x++)
			{
				unsigned long x1 = width > 1 ? x * 2 + 1 : x * 2, y1 = height > 1 ? y * 2 + 1 : y * 2, word = 0;
				unsigned long a = above[y * 2 * width + x * 2], b = above[y * 2 * width + x1];
				unsigned long c = above[y1 * width + x * 2], d = above[y1 * width + x1];
				int shift;

				for (shift = 0; shift < 32; shift += 8)
					word |= ((((a >> shift) & 0xff) + ((b >> shift) & 0xff) + ((c >> shift) & 0xff) +
						((d >> shift) & 0xff) + 2) / 4) << shift;
				below[y * half_width + x] = word;
			}
		levels[count++] = below;
		width = half_width;
		height = half_height;
	}
	return count;
}

/* the levels the console keeps of a redraw or a sheet made larger, one after another: from the first that is at most
twice the bitmap's size down, as xenon_d3d.inl with its default settings (the meters: from the second, its red taken
from one texel of the level above, not averaged). Frees argb. */
static unsigned long *levels_kept(unsigned long *argb, struct xenon_hudwork *job)
{
	unsigned long *levels[13], *words, at = 0, total = 0, x, y;
	unsigned int count = xenon_mip_chain(argb, job->width, job->height, levels), skip = 0, level;

	if (job->meters && count > 1)
	{
		skip = 1;
		for (y = 0; y < job->height / 2; y++)
			for (x = 0; x < job->width / 2; x++)
			{
				unsigned long *below = &levels[1][y * (job->width / 2) + x];

				*below = (*below & 0xFF00FFFFUL) | (argb[y * 2 * job->width + x * 2] & 0x00FF0000UL);
			}
	}
	else if (!job->meters)
		while (skip + 1 < count && ((job->width >> skip) > job->bitmap_width * 2 || (job->height >> skip) > job->bitmap_height * 2))
			skip++;
#define SIDE(side, level) ((side) >> (level) ? (side) >> (level) : 1)
	for (level = skip; level < count; level++)
		total += SIDE(job->width, level) * SIDE(job->height, level);
	words = malloc(total * sizeof(*words));
	for (level = 0; level < count; level++)
	{
		unsigned long texels = SIDE(job->width, level) * SIDE(job->height, level);

		if (words && level >= skip)
		{
			memcpy(words + at, levels[level], texels * sizeof(*words));
			at += texels;
		}
		free(levels[level]);
	}
	job->width = SIDE(job->width, skip);
	job->height = SIDE(job->height, skip);
	job->levels = count - skip;
#undef SIDE
	return words;
}

#define SIDE(side, level) ((side) >> (level) ? (side) >> (level) : 1)
unsigned long xenon_hud_level_bytes(const struct xenon_gpu_hud_form *form, unsigned long width, unsigned long height, unsigned int level)
{
	unsigned long b = form->block_texels;

	return ((SIDE(width, level) + b - 1) / b) * ((SIDE(height, level) + b - 1) / b) * form->block_bytes;
}

static const struct xenon_gpu_hud_form as_words = { .block_texels = 1, .block_bytes = 4 };

static unsigned long bytes_of(const struct xenon_hudwork *job)
{
	unsigned long bytes = 0;
	unsigned int level;

	for (level = 0; level < job->levels; level++)
		bytes += xenon_hud_level_bytes(&job->form, job->width, job->height, level);
	return bytes;
}

/* the levels from 32-bit words into the form the GPU keeps such a picture in, as those that lie finished in the program have it: a
quarter or an eighth of the bytes. Without memory for it they stay words: the same to see. Sixteen rows at a time, the loader's turn
between them (this hardware thread is its own too) */
static void levels_in_form(struct xenon_hudwork *job)
{
	const unsigned long *words = job->made;
	unsigned char *made;
	unsigned long at = 0, row;
	unsigned int level;

	job->form = as_words;
	job->bytes = bytes_of(job);
	if (!words)
		return;
	xenon_gpu_hud_form(words, (unsigned int)job->width, (unsigned int)job->height, job->meters, &job->form);
	if (!job->form.format || !(made = malloc(bytes_of(job))))
	{
		job->form = as_words;
		return;
	}
	for (level = 0; level < job->levels; level++)
	{
		unsigned long width = SIDE(job->width, level), height = SIDE(job->height, level);

		for (row = 0; row < height; row += 16)
		{
			xenon_thread_yield();
			at += xenon_gpu_hud_encode(&job->form, words + row * width, (unsigned int)width,
				(unsigned int)(height - row < 16 ? height - row : 16), made + at);
		}
		words += width * height;
	}
	free(job->made);
	job->made = made;
	job->bytes = at;
}
#undef SIDE

/* one known ahead: 64 KB at a time, a millisecond, the loader's turn between them */
static void unpack(struct xenon_hudwork *job)
{
	unsigned char *made = malloc(job->bytes);
	int result = Z_MEM_ERROR;
	z_stream stream;

	memset(&stream, 0, sizeof(stream));
	stream.next_in = (Bytef *)job->packed;
	stream.avail_in = (uInt)job->packed_bytes;
	if (made && (result = inflateInit(&stream)) == Z_OK)
	{
		while (result == Z_OK)
		{
			unsigned long left = job->bytes - stream.total_out;

			xenon_thread_yield();
			stream.next_out = made + stream.total_out;
			stream.avail_out = (uInt)(left < 65536 ? left : 65536);
			result = inflate(&stream, Z_NO_FLUSH);
		}
		if (stream.total_out != job->bytes)
			result = Z_DATA_ERROR;
		inflateEnd(&stream);
	}
	if (result != Z_STREAM_END)
	{
		free(made);
		made = NULL;
	}
	job->made = made;
}

static void make(struct xenon_hudwork *job)
{
	unsigned long *argb = NULL;

	if (job->what == XENON_HUDWORK_PACKED)
	{
		unpack(job);
		return;
	}
	job->made = NULL;
	job->form = as_words;
	job->bytes = 0;
	switch (job->what)
	{
	case XENON_HUDWORK_SHEET:
		argb = hud_hires_upscale_argb(job->pixels, job->bitmap_width, job->bitmap_height, job->kind);
		job->width = job->bitmap_width * 4;
		job->height = job->bitmap_height * 4;
		free(job->pixels);
		job->pixels = NULL;
		break;
	case XENON_HUDWORK_REDRAW:
		argb = hud_hires_override_pixels(job->asset, &job->width, &job->height);
		break;
	case XENON_HUDWORK_BUTTON:
		/* (one level, as it is) */
		job->made = hud_hires_button_pixels(job->asset, &job->width, &job->height);
		job->levels = 1;
		job->bytes = bytes_of(job);
		return;
	}
	if (argb)
	{
		job->made = levels_kept(argb, job);
		levels_in_form(job);
	}
}

/* ---------- the maker */

static void *maker_main(void *unused)
{
	int slot, found;

	(void)unused;
	do
	{
		found = 0;
		for (slot = 0; slot < SLOTS && !xenon_threads_stopping; slot++)
		{
			int expected = _asked;

			if (!__atomic_compare_exchange_n(&slots[slot].state, &expected, _making, 0, __ATOMIC_ACQUIRE, __ATOMIC_RELAXED))
				continue;
			make(&slots[slot].job);
			__atomic_store_n(&slots[slot].state, _done, __ATOMIC_RELEASE);
			found = 1;
		}
	}
	while (found);
	__atomic_store_n(&running, 0, __ATOMIC_RELEASE);
	return NULL;
}

void xenon_hudwork_start(void)
{
	static int refused;
	pthread_attr_t attributes;
	pthread_t thread;
	int slot;

	if (__atomic_load_n(&running, __ATOMIC_ACQUIRE))
		return;
	for (slot = 0; slot < SLOTS && __atomic_load_n(&slots[slot].state, __ATOMIC_ACQUIRE) != _asked; slot++)
		;
	if (slot == SLOTS || xenon_threads_stopping)
		return;
	/* (refused once: tried again every 300 frames) */
	if (refused && refused-- > 0)
		return;
	running = 1;
	pthread_attr_init(&attributes);
	pthread_attr_setdetachstate(&attributes, PTHREAD_CREATE_DETACHED);
	xenon_thread_next("hud decode");
	if (pthread_create(&thread, &attributes, maker_main, NULL))
	{
		__atomic_store_n(&running, 0, __ATOMIC_RELEASE);
		refused = 300;
		platform_log("xenon: hud kept: the thread that makes unknown pictures could not be started");
	}
	pthread_attr_destroy(&attributes);
}

/* ---------- the layer's side */

/* a dropped job whose result has come: let go */
static void sweep(void)
{
	int slot;

	for (slot = 0; slot < SLOTS; slot++)
		if (slots[slot].dropped && __atomic_load_n(&slots[slot].state, __ATOMIC_ACQUIRE) == _done)
		{
			free(slots[slot].job.made);
			slots[slot].dropped = 0;
			__atomic_store_n(&slots[slot].state, _free, __ATOMIC_RELEASE);
		}
}

int xenon_hudwork_ask(const struct xenon_hudwork *job)
{
	int slot;

	sweep();
	for (slot = 0; slot < SLOTS; slot++)
		if (__atomic_load_n(&slots[slot].state, __ATOMIC_ACQUIRE) == _free)
		{
			slots[slot].job = *job;
			slots[slot].dropped = 0;
			__atomic_store_n(&slots[slot].state, _asked, __ATOMIC_RELEASE);
			return slot;
		}
	return -1;
}

int xenon_hudwork_take(int slot, struct xenon_hudwork *done)
{
	if (__atomic_load_n(&slots[slot].state, __ATOMIC_ACQUIRE) != _done)
		return 0;
	*done = slots[slot].job;
	__atomic_store_n(&slots[slot].state, _free, __ATOMIC_RELEASE);
	return 1;
}

void xenon_hudwork_drop(int slot)
{
	int expected = _asked;

	if (__atomic_compare_exchange_n(&slots[slot].state, &expected, _making, 0, __ATOMIC_ACQUIRE, __ATOMIC_RELAXED))
	{
		/* (taken back before the maker came to it) */
		free(slots[slot].job.pixels);
		__atomic_store_n(&slots[slot].state, _free, __ATOMIC_RELEASE);
		return;
	}
	slots[slot].dropped = 1;
	sweep();
}
