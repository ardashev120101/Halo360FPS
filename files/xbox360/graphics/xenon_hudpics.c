/*
XENON_HUDPICS.C

Halo 360 FPS, the Xbox 360 build: the high-res HUD's pictures kept finished. What for and how: xenon_hudpics.h; the
thread that makes the unknown ones: xenon_hudwork.h. */

#include "xenon_hudpics.h"
#include "xenon_hudwork.h"
#include "platform/graphics/hud_hires.h"

#include "libraries/zlib/zlib_prefixed.h"

#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void platform_log(char const *format, ...);

/* the console's GPU code (xbox360/graphics/xgpu.h) */
struct xenon_gpu_native_texture
{
	unsigned int kind, width, height, levels, faces;
	const void *data[6][13];
	unsigned int row_bytes[13];
	unsigned int format, endian, swizzle;
};
int xenon_gpu_texture_native(int handle, const struct xenon_gpu_native_texture *texture);
int xenon_gpu_texture(int handle, unsigned int width, unsigned int height, const unsigned long *argb);
void xenon_gpu_texture_free(int handle);

/* the maps' stock pictures, the buttons and as many again of other maps' */
#define PICTURES 224
/* what the pictures made by the other thread may take of the GPU's memory: 12 MB, a Custom Edition map's whole HUD */
#define MADE_HERE_MOST (12UL << 20)
/* a menu's picture of this size is unpacked beside the game, ahead: a frame that waited for it would be late */
#define LARGE_PICTURE (1UL << 20)

enum { _none, _ready, _coming, _failed };

struct picture
{
	int state;
	struct xenon_hudpic shown;        /* ready: the GPU's texture */
	/* what it is: a redraw or button (its number), or a sheet (asset -1) by its content */
	long asset;
	unsigned long width, height;      /* the bitmap's */
	unsigned long format, bytes, crc;
	long kind;
	int button;
	int wanted;                       /* of the loaded map */
	int slot;                         /* coming: its job (xenon_hudwork.h) */
	int ahead;                        /* a menu's large one, known ahead, unpacked by the other thread */
	unsigned long missed;             /* coming: when a draw first went without it (ticks; 0: none has) */
	unsigned long failed_at;          /* failed: when (ticks) */
	unsigned long gpu_bytes, made_here;
};

/* (all of the drawing layer's thread, but for next_map, done_with and soon) */
static struct picture pictures[PICTURES];
unsigned long xenon_hudpics_changes = 1;
unsigned long volatile xenon_hudpics_room;
static int turned_away;               /* a sheet found no room among those being made, since the last of them was taken */

/* the loaded map's redraws, from the game's thread to the layer's: the game's thread fills the half that is not the
newest, then counts serial up; the layer copies the newest and looks whether serial is still the same */
static struct { long assets[160]; long count; int stock_sheets, menu; } next_map[2];
static unsigned long map_serial, map_seen;
/* the layer's thread, by its frames' ends: without HALO_XENON_SPLIT_DRAW the game's own */
static pthread_t layer;
static int layer_known;
static void map_take(void);

/* the pictures nobody draws any more, and those soon to be drawn, a bit for each asset: set by the game's thread, taken by the layer's */
static unsigned long done_with[16], soon[16];
/* (the layer's own) the latter, taken at the last frame's end: asked for at this one's, when the frame has asked for all that it draws */
static unsigned long due[16];

/* (the layer's own) a menu's large pictures (hud_hires_finished) for the other thread, the next of them, and the one it has */
static long ahead[16], ahead_count, ahead_next;
static struct picture *ahead_now;

static unsigned long ticks_now(void)
{
	unsigned long now;

	__asm__ volatile("mftbl %0" : "=r"(now));
	return now;
}

void xenon_hudpics_map(const long *assets, long count, int stock_sheets, int menu)
{
	unsigned long serial = map_serial + 1;
	long most = (long)(sizeof(next_map[0].assets) / sizeof(next_map[0].assets[0]));

	if (count > most)
		count = most;
	if (count > 0)
		memcpy(next_map[serial & 1].assets, assets, count * sizeof(*assets));
	next_map[serial & 1].count = count;
	next_map[serial & 1].stock_sheets = stock_sheets;
	next_map[serial & 1].menu = menu;
	__atomic_store_n(&map_serial, serial, __ATOMIC_RELEASE);
	/* (taken at once where the layer's thread is this one: 76 ms for a level's eighty pictures. Left to the level's first picture, whichever thread records its display takes them, and
	when that is the helper beside the sound's mixer, hardware thread 3, the mixer stands still meanwhile and the sound runs dry: three starts of ten on 2026-12-24, when no picture came
	before a level's first tick any more. One without a display came first until then, and its end took them) */
	if (layer_known && pthread_equal(layer, pthread_self()))
		map_take();
}

/* ---------- one picture */

static unsigned char hires_flags(long asset)
{
	return (unsigned char)(1 | (asset >= 0 && hud_hires_override_coverage(asset) ? 2 : 0) |
		(asset >= 0 && hud_hires_override_point_threshold(asset) ? 4 : 0));
}

static void picture_free(struct picture *picture)
{
	if (picture->state == _coming)
		xenon_hudwork_drop(picture->slot);
	if (picture->state == _ready)
	{
		xenon_hudpics_gone(picture->shown.handle);
		xenon_gpu_texture_free(picture->shown.handle);
	}
	memset(picture, 0, sizeof(*picture));
}

static struct picture *picture_new(void)
{
	long index;

	for (index = 0; index < PICTURES; index++)
		if (pictures[index].state == _none)
		{
			memset(&pictures[index], 0, sizeof(pictures[index]));
			pictures[index].wanted = 1;
			return &pictures[index];
		}
	return NULL;
}

static struct picture *picture_find(long asset, int button, unsigned long width, unsigned long height, unsigned long format,
	unsigned long bytes, unsigned long crc, long kind)
{
	long index;

	for (index = 0; index < PICTURES; index++)
	{
		struct picture *picture = &pictures[index];

		if (picture->state != _none && picture->asset == asset && picture->button == button &&
			picture->width == width && picture->height == height && picture->format == format &&
			picture->bytes == bytes && picture->crc == crc && (asset >= 0 || picture->kind == kind))
			return picture;
	}
	return NULL;
}

/* the levels in one piece, given to the GPU; the number is the GPU's format, 0 for 32-bit ARGB words */
static int levels_to_gpu(const void *levels, unsigned long width, unsigned long height, unsigned int count, unsigned int format,
	unsigned int swizzle, unsigned int block_texels, unsigned int block_bytes)
{
	struct xenon_gpu_native_texture given;
	const unsigned char *at = levels;
	unsigned int level;

	memset(&given, 0, sizeof(given));
	given.kind = format ? 4 : 0;
	given.width = (unsigned int)width;
	given.height = (unsigned int)height;
	given.levels = count;
	given.faces = 1;
	given.format = format;
	given.swizzle = swizzle;
	for (level = 0; level < count; level++)
	{
		unsigned int across = width >> level ? (unsigned int)(width >> level) : 1, down = height >> level ? (unsigned int)(height >> level) : 1;

		given.data[0][level] = at;
		given.row_bytes[level] = (across + block_texels - 1) / block_texels * block_bytes;
		at += given.row_bytes[level] * ((down + block_texels - 1) / block_texels);
	}
	return xenon_gpu_texture_native(0, &given);
}

/* what a picture known ahead is found by */
static void picture_is(struct picture *picture, const struct hud_hires_finished *known, long kind)
{
	picture->asset = known->asset;
	picture->button = known->button;
	picture->width = known->button ? 0 : known->bitmap_width;
	picture->height = known->button ? 0 : known->bitmap_height;
	picture->format = known->bitmap_format;
	picture->bytes = known->bitmap_size;
	picture->crc = known->bitmap_crc;
	picture->kind = kind;
}

/* a picture known ahead, unpacked and given to the GPU; NULL: no room in the table */
static struct picture *picture_unpack(const struct hud_hires_finished *known, long kind)
{
	struct picture *picture = picture_new();
	unsigned char *levels;
	uLongf size = known->size;
	int handle = 0;

	if (!picture)
		return NULL;
	picture_is(picture, known, kind);
	levels = malloc(known->size);
	if (levels && uncompress(levels, &size, (const Bytef *)known->packed, known->packed_size) == Z_OK && size == known->size)
		handle = known->button && known->levels == 1 ? xenon_gpu_texture(0, known->width, known->height, (const unsigned long *)levels) :
			levels_to_gpu(levels, known->width, known->height, known->levels, known->format, known->swizzle,
				known->block_texels, known->block_bytes);
	free(levels);
	picture->state = handle ? _ready : _failed;
	picture->shown.handle = handle;
	picture->shown.width = (unsigned short)known->width;
	picture->shown.height = (unsigned short)known->height;
	picture->shown.hires = known->button ? 0 : hires_flags(known->asset);
	picture->gpu_bytes = known->size;
	return picture;
}

/* a picture asked of the other thread; NULL: no room in the table, or every slot taken */
static struct picture *picture_ask(const struct xenon_hudwork *job)
{
	struct picture *picture = picture_new();
	int slot = picture ? xenon_hudwork_ask(job) : -1;

	if (slot < 0)
		return NULL;
	picture->asset = job->what == XENON_HUDWORK_SHEET ? -1 : job->asset;
	picture->button = job->what == XENON_HUDWORK_BUTTON;
	picture->slot = slot;
	picture->state = _coming;
	return picture;
}

static int picture_answer(const struct picture *picture, struct xenon_hudpic *found)
{
	if (!picture || picture->state == _coming)
		return XENON_HUDPIC_COMING;
	if (picture->state != _ready)
		return XENON_HUDPIC_ORIGINAL;
	*found = picture->shown;
	return XENON_HUDPIC_READY;
}

/* ---------- a new map */

static int known_wanted(const struct hud_hires_finished *known, const long *assets, long count, int stock_sheets)
{
	long index;

	if (known->button)
		return count > 0;
	if (known->asset < 0)
		return stock_sheets;
	for (index = 0; index < count; index++)
		if (assets[index] == known->asset)
			return 1;
	return 0;
}

static struct picture *picture_of_known(const struct hud_hires_finished *known)
{
	long index;

	/* (a sheet whatever its kind: the known ones each have one) */
	for (index = 0; index < PICTURES; index++)
		if (pictures[index].state != _none && pictures[index].asset == known->asset && pictures[index].button == known->button &&
			(known->button || (pictures[index].width == known->bitmap_width && pictures[index].height == known->bitmap_height)) &&
			pictures[index].format == known->bitmap_format && pictures[index].bytes == known->bitmap_size &&
			pictures[index].crc == known->bitmap_crc)
			return &pictures[index];
	return NULL;
}

/* a new map has been loaded: what it does not have is let go, what it has and is not here yet is unpacked */
static void map_take(void)
{
	static long assets[160];
	static int stock_before;
	unsigned long serial = __atomic_load_n(&map_serial, __ATOMIC_ACQUIRE), from, bytes = 0;
	long count, index, kept = 0, unpacked = 0, refused = 0;
	int stock_sheets, menu;

	if (serial == map_seen)
		return;
	count = next_map[serial & 1].count;
	stock_sheets = next_map[serial & 1].stock_sheets;
	menu = next_map[serial & 1].menu;
	if (count > 0)
		memcpy(assets, next_map[serial & 1].assets, count * sizeof(*assets));
	/* (two maps loaded meanwhile: what was copied may be half of each. The next call takes the newest) */
	__atomic_thread_fence(__ATOMIC_ACQUIRE);
	if (serial != __atomic_load_n(&map_serial, __ATOMIC_RELAXED))
		return;
	map_seen = serial;
	from = ticks_now();
	ahead_count = ahead_next = 0;
	ahead_now = NULL;
	if (menu)
	{
		/* (nothing of a menu's now: its own large ones beside the game, the others as they are drawn; its map has some of the HUD, too,
		which it never draws) */
		for (index = 0; index < (long)hud_hires_finished_count && ahead_count < (long)(sizeof(ahead) / sizeof(ahead[0])); index++)
		{
			const struct hud_hires_finished *known = &hud_hires_finished[index];

			if (known->asset >= 0 && !known->button && known->size >= LARGE_PICTURE && hud_hires_embedded[known->asset].title &&
				known_wanted(known, assets, count, 0))
				ahead[ahead_count++] = index;
		}
		count = 0;
	}
	for (index = 0; index < PICTURES; index++)
	{
		struct picture *picture = &pictures[index];

		/* (the buttons used stay; and the original's own sheets made here, from one of its maps to the next: they all have the same twelve,
		0.7 MB, the menu's seven of them) */
		if (picture->button)
			picture->wanted = picture->state != _failed;
		else
			picture->wanted = picture->state == _ready && picture->asset < 0 && picture->made_here && stock_sheets && stock_before;
	}
	stock_before = stock_sheets;
	for (index = 0; index < (long)hud_hires_finished_count; index++)
	{
		struct picture *here = picture_of_known(&hud_hires_finished[index]);

		if (here && here->state == _ready && known_wanted(&hud_hires_finished[index], assets, count, stock_sheets))
			here->wanted = 1;
	}
	for (index = 0; index < PICTURES; index++)
		if (pictures[index].state != _none && !pictures[index].wanted)
			picture_free(&pictures[index]);
	for (index = 0; index < (long)hud_hires_finished_count; index++)
	{
		const struct hud_hires_finished *known = &hud_hires_finished[index];
		struct picture *here;

		if (!known_wanted(known, assets, count, stock_sheets))
			continue;
		bytes += known->size;
		if (picture_of_known(known))
		{
			kept++;
			continue;
		}
		here = picture_unpack(known, 0);
		if (here && here->state == _ready)
			unpacked++;
		else
			refused++;
	}
	xenon_hudpics_changes++;
	platform_log("xenon: hud kept: a new map: %ld pictures unpacked, %ld here already, %ld not made (no memory); %lu KB in all, %lu us",
		unpacked, kept, refused, bytes >> 10, (unsigned long)((unsigned long long)(ticks_now() - from) * 1000ULL / 49875ULL));
}

/* one that the other thread has finished, to the GPU */
static void picture_take(struct picture *picture);

/* the menu's large pictures, asked of the other thread one at a time: each takes its size of memory until the GPU has it */
static void ahead_ask(void)
{
	if (ahead_now && ahead_now->state == _coming && ahead_now->ahead)
		return;
	ahead_now = NULL;
	while (ahead_next < ahead_count && !ahead_now)
	{
		const struct hud_hires_finished *known = &hud_hires_finished[ahead[ahead_next]];
		struct xenon_hudwork job;

		/* (drawn before its turn) */
		if (picture_of_known(known))
		{
			ahead_next++;
			continue;
		}
		memset(&job, 0, sizeof(job));
		job.what = XENON_HUDWORK_PACKED;
		job.asset = known->asset;
		job.packed = known->packed;
		job.packed_bytes = known->packed_size;
		job.form.format = known->format;
		job.form.swizzle = known->swizzle;
		job.form.block_texels = known->block_texels;
		job.form.block_bytes = known->block_bytes;
		job.width = known->width;
		job.height = known->height;
		job.levels = known->levels;
		job.bytes = known->size;
		ahead_now = picture_ask(&job);
		/* (no room: again in the next frame) */
		if (!ahead_now)
			return;
		picture_is(ahead_now, known, 0);
		ahead_now->ahead = 1;
		ahead_next++;
	}
}

/* ---------- what the draws ask */

int xenon_hudpics_redraw(long asset, unsigned long bitmap_width, unsigned long bitmap_height, struct xenon_hudpic *found)
{
	struct picture *picture;
	long index;

	map_take();
	picture = picture_find(asset, 0, bitmap_width, bitmap_height, 0, 0, 0, 0);
	if (picture && picture->state == _coming && picture->ahead)
	{
		/* drawn before it was handed over: unpacked already, it is now; else the draw does not wait for the other thread */
		picture_take(picture);
		if (picture->state == _coming)
			picture_free(picture);
		if (picture->state != _ready)
			picture = NULL;
	}
	if (picture)
		return picture_answer(picture, found);
	for (index = 0; index < (long)hud_hires_finished_count; index++)
	{
		const struct hud_hires_finished *known = &hud_hires_finished[index];

		if (known->asset == asset && !known->button && known->bitmap_width == bitmap_width && known->bitmap_height == bitmap_height)
		{
			unsigned long from = ticks_now();

			picture = picture_unpack(known, 0);
			if (known->size >= LARGE_PICTURE)
				platform_log("xenon: hud kept: %s %d unpacked as it was first drawn: %lu KB in %lu us", hud_hires_embedded[asset].tag,
					hud_hires_embedded[asset].bitmap, (unsigned long)known->size >> 10,
					(unsigned long)((unsigned long long)(ticks_now() - from) * 1000ULL / 49875ULL));
			return picture_answer(picture, found);
		}
	}
	/* (the menus' titles: made by the draw, as before) */
	if (hud_hires_embedded[asset].title)
		return XENON_HUDPIC_OTHER;
	{
		struct xenon_hudwork job;

		memset(&job, 0, sizeof(job));
		job.what = XENON_HUDWORK_REDRAW;
		job.asset = asset;
		job.meters = (hires_flags(asset) & 6) != 0;
		job.bitmap_width = bitmap_width;
		job.bitmap_height = bitmap_height;
		picture = picture_ask(&job);
	}
	if (picture)
	{
		picture->width = bitmap_width;
		picture->height = bitmap_height;
		platform_log("xenon: hud kept: %s %d for a %lux%lu bitmap is not known ahead: made beside the game",
			hud_hires_embedded[asset].tag, hud_hires_embedded[asset].bitmap, bitmap_width, bitmap_height);
	}
	return XENON_HUDPIC_COMING;
}

static struct picture *button_ask(long asset)
{
	struct picture *picture;
	struct xenon_hudwork job;
	long index;

	map_take();
	picture = picture_find(asset, 1, 0, 0, 0, 0, 0, 0);
	if (picture)
		return picture;
	for (index = 0; index < (long)hud_hires_finished_count; index++)
		if (hud_hires_finished[index].asset == asset && hud_hires_finished[index].button)
			return picture_unpack(&hud_hires_finished[index], 0);
	memset(&job, 0, sizeof(job));
	job.what = XENON_HUDWORK_BUTTON;
	job.asset = asset;
	picture = picture_ask(&job);
	if (picture)
		platform_log("xenon: hud kept: button %s is not known ahead: made beside the game", hud_hires_embedded[asset].tag);
	return picture;
}

int xenon_hudpics_button(long asset, struct xenon_hudpic *found)
{
	struct picture *picture = button_ask(asset);

	if (picture && picture->state == _coming && !picture->missed)
		picture->missed = ticks_now() | 1;
	return picture_answer(picture, found);
}

int xenon_hudpics_sheet(const struct xenon_hudpic_sheet *sheet, unsigned long *(*decode)(void *), void *argument,
	struct xenon_hudpic *found)
{
	unsigned long crc = crc32(0L, sheet->pixels, (uInt)sheet->bytes);
	struct picture *picture;
	struct xenon_hudwork job;
	long index;

	map_take();
	for (index = 0; index < (long)hud_hires_finished_count; index++)
	{
		const struct hud_hires_finished *known = &hud_hires_finished[index];

		if (known->asset < 0 && known->bitmap_crc == crc && known->bitmap_size == sheet->bytes &&
			known->bitmap_width == sheet->width && known->bitmap_height == sheet->height && known->bitmap_format == sheet->format)
		{
			picture = picture_of_known(known);
			return picture_answer(picture ? picture : picture_unpack(known, 0), found);
		}
	}
	picture = picture_find(-1, 0, sheet->width, sheet->height, sheet->format, sheet->bytes, crc, sheet->kind);
	if (picture)
		return picture_answer(picture, found);
	memset(&job, 0, sizeof(job));
	job.what = XENON_HUDWORK_SHEET;
	job.kind = sheet->kind;
	job.bitmap_width = sheet->width;
	job.bitmap_height = sheet->height;
	job.pixels = decode(argument);
	if (!job.pixels)
		return XENON_HUDPIC_ORIGINAL;
	picture = picture_ask(&job);
	if (!picture)
	{
		free(job.pixels);
		turned_away = 1;
		return XENON_HUDPIC_COMING;
	}
	picture->width = sheet->width;
	picture->height = sheet->height;
	picture->format = sheet->format;
	picture->bytes = sheet->bytes;
	picture->crc = crc;
	picture->kind = sheet->kind;
	platform_log("xenon: hud kept: a %lux%lu sheet (format %lu, CRC %08lx) is not known ahead: made beside the game",
		sheet->width, sheet->height, sheet->format, crc);
	return XENON_HUDPIC_COMING;
}

void xenon_hudpics_button_done(long asset)
{
	if (asset >= 0 && asset < (long)(sizeof(done_with) * 8))
	{
		__atomic_fetch_and(&soon[asset / 32], ~(1UL << (asset % 32)), __ATOMIC_RELEASE);
		__atomic_fetch_or(&done_with[asset / 32], 1UL << (asset % 32), __ATOMIC_RELEASE);
	}
}

void xenon_hudpics_button_soon(long asset)
{
	if (asset >= 0 && asset < (long)(sizeof(soon) * 8))
		__atomic_fetch_or(&soon[asset / 32], 1UL << (asset % 32), __ATOMIC_RELEASE);
}

static void done_with_take(void)
{
	unsigned long word, bits;

	for (word = 0; word < sizeof(done_with) / sizeof(done_with[0]); word++)
	{
		if (!__atomic_load_n(&done_with[word], __ATOMIC_RELAXED))
			continue;
		bits = __atomic_exchange_n(&done_with[word], 0, __ATOMIC_ACQUIRE);
		due[word] &= ~bits;
		for (; bits; bits &= bits - 1)
		{
			struct picture *picture = picture_find((long)(word * 32 + (unsigned long)__builtin_ctzl(bits)), 1, 0, 0, 0, 0, 0, 0);

			if (picture)
			{
				picture_free(picture);
				/* (whoever waited for it looks again) */
				xenon_hudpics_changes++;
			}
		}
	}
}

static void soon_take(void)
{
	unsigned long word, bits;

	for (word = 0; word < sizeof(soon) / sizeof(soon[0]); word++)
	{
		for (bits = due[word]; bits; bits &= bits - 1)
		{
			long asset = (long)(word * 32 + (unsigned long)__builtin_ctzl(bits));
			struct picture *picture = picture_find(asset, 1, 0, 0, 0, 0, 0, 0);

			/* (one that could not be made, for want of memory, is tried again, once a second at most) */
			if (picture && picture->state == _failed && ticks_now() - picture->failed_at >= 49875000UL)
				picture_free(picture);
			button_ask(asset);
		}
		due[word] = __atomic_exchange_n(&soon[word], 0, __ATOMIC_ACQUIRE);
	}
}

static void picture_take(struct picture *picture)
{
	struct xenon_hudwork done;
	unsigned long from = ticks_now(), used = 0, index;
	int handle = 0;
	char missed[48] = "";

	if (!xenon_hudwork_take(picture->slot, &done))
		return;
	for (index = 0; index < PICTURES; index++)
		used += pictures[index].made_here;
	if (done.made)
	{
		if (picture->ahead || used + done.bytes <= MADE_HERE_MOST)
			handle = picture->button ? xenon_gpu_texture(0, (unsigned int)done.width, (unsigned int)done.height, done.made) :
				levels_to_gpu(done.made, done.width, done.height, done.levels, done.form.format, done.form.swizzle,
					done.form.block_texels, done.form.block_bytes);
		free(done.made);
	}
	picture->state = handle ? _ready : _failed;
	picture->failed_at = from;
	picture->shown.handle = handle;
	picture->shown.width = (unsigned short)done.width;
	picture->shown.height = (unsigned short)done.height;
	picture->shown.hires = picture->button ? 0 : hires_flags(picture->asset);
	picture->made_here = handle && !picture->ahead ? done.bytes : 0;
	xenon_hudpics_changes++;
	if (turned_away)
		turned_away = 0, xenon_hudpics_room++;
	if (picture->ahead)
	{
		platform_log("xenon: hud kept: %s %d unpacked beside the game: %lu KB, handed over in %lu us%s", hud_hires_embedded[picture->asset].tag,
			hud_hires_embedded[picture->asset].bitmap, done.bytes >> 10, (unsigned long)((unsigned long long)(ticks_now() - from) * 1000ULL / 49875ULL),
			handle ? "" : " (no memory: again as it is drawn)");
		/* (the draw then tries it once more itself) */
		if (!handle)
			picture_free(picture);
		return;
	}
	/* (a button has no picture of the game's to show meanwhile: the draws went without) */
	if (picture->button && picture->missed)
		snprintf(missed, sizeof(missed), ", %lu ms after it was first drawn", (from - picture->missed) / 49875UL);
	else if (picture->button)
		snprintf(missed, sizeof(missed), ", before it was drawn");
	platform_log("xenon: hud kept: %s: %lux%lu, %u levels, %lu KB, handed over in %lu us%s",
		handle ? "a picture made beside the game is ready" : "a picture could not be made (memory), the game's own stays",
		done.width, done.height, done.levels, done.bytes >> 10,
		(unsigned long)((unsigned long long)(ticks_now() - from) * 1000ULL / 49875ULL), missed);
}

void xenon_hudpics_frame(void)
{
	static long next;
	long step;

	layer = pthread_self();
	layer_known = 1;
	map_take();
	done_with_take();
	soon_take();
	/* (one a frame at most) */
	for (step = 0; step < PICTURES; step++)
	{
		struct picture *picture = &pictures[(next + step) % PICTURES];
		unsigned long before = xenon_hudpics_changes;

		if (picture->state != _coming)
			continue;
		picture_take(picture);
		if (xenon_hudpics_changes != before)
		{
			next = (next + step + 1) % PICTURES;
			break;
		}
	}
	ahead_ask();
}
