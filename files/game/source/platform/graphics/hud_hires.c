/*
HUD_HIRES.C

The high-res HUD's textures (hud_hires.h): which one stands for a bitmap being
uploaded, and each one's GL texture.

Which bitmap is at an address the game knows (from the loaded map's tags:
game/source/menus/hud_hires_tags.c). Each texture is decoded from its PNG when
first drawn and kept: up to 71 of the HUD's, about 227 MB with their mip
levels, though a game draws only some (the scopes' only when zoomed), and
the titles of the menus shown, about 3 MB each (11 MB for the carnage
report's, a whole panel), and their button icons, about 0.3 MB each (5.3
MB for the message icons' sheet). On the desktop builds a map's HUD PNGs
are decoded as it loads, on a thread of their own, so that the HUD's first
frame only uploads them (decoding them there held that frame up); what is
decoded and not drawn is let go when the map is unloaded.
They are drawn with linear filtering and their mip levels (d3d8_gl.c,
configure_sampler), as they are larger than they appear.

The embedded PNGs are the ones tools/hud_assets.py, title_assets.py and
button_assets.py write. A menus folder's PNGs can be anyone's. Only 8-bit
RGBA, non-interlaced PNGs are read, with their data inflated by the port's
zlib (libraries/zlib).
*/

#include "hud_hires.h"
#include "platform/system/platform.h"
#include "platform/system/port_config.h"
#include "xgpu.h"

#include "zlib_prefixed.h"

#if !defined(HALO_ANDROID) && !defined(HALO_WEB)
#define HUD_HIRES_DECODE_AHEAD
#include <pthread.h>
#include <sched.h>
#endif
#include <stdlib.h>
#include <string.h>

/* the game's (game/source/menus/hud_hires_tags.c) */
long hud_hires_asset_at(unsigned long address, long width, long height);
long hud_hires_asset_stock_custom_edition(unsigned long address, long width, long height, long asset);

/* Include every embedded HUD and button style, including stick frames. */
#define MAXIMUM_TEXTURES 256
/* a PNG's inflated rows and its texels, which are held at once: 128 MB for
a 4096 by 4096 sheet (the largest shipped, 2048 by 2048, takes 32 MB), and
no more for a small file that names a large size (a menus folder's) */
#define MAXIMUM_DECODED_SIZE (192UL << 20)

/* a texture's PNG decoded ahead of its first draw (decode_state) */
enum
{
	_decode_none,
	_decode_queued,
	_decode_decoding,
	_decode_done,
};

static struct
{
	unsigned int texture;
	unsigned long levels;
	int failed;
	int other_pixels_logged;
	/* (decoded ahead: these, the decoding thread's until it is done, under
	decode_lock) */
	int decode_state;
	unsigned char *pixels;
	unsigned long width, height;
} textures[MAXIMUM_TEXTURES];

#ifdef HUD_HIRES_DECODE_AHEAD
/* (the thread, detached, is waited for by its decode_running) */
static pthread_mutex_t decode_lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t decode_finished = PTHREAD_COND_INITIALIZER;
static int decode_running, decode_stopping;
#endif

long hud_hires_asset_count(void)
{
	return hud_hires_embedded_count < MAXIMUM_TEXTURES ? (long)hud_hires_embedded_count : MAXIMUM_TEXTURES;
}

/* whether the texture may stand for a Custom Edition map's stock bitmap of
its name too (game/assets/hud/custom_edition.json) */
int hud_hires_asset_custom_edition(long asset)
{
	return asset >= 0 && asset < hud_hires_asset_count() && hud_hires_embedded[asset].custom_edition;
}

int hud_hires_asset_ce_only(long asset)
{
	return asset >= 0 && asset < hud_hires_asset_count() && hud_hires_embedded[asset].ce_only;
}

long hud_hires_ce_stock_find(char const *tag, long bitmap)
{
	unsigned int index;
	for (index = 0; index < hud_hires_ce_stock_count; index++)
		if (hud_hires_ce_stock[index].bitmap == bitmap && !strcmp(tag, hud_hires_ce_stock[index].tag))
			return (long)index;
	return -1;
}

long hud_hires_ce_stock_count_get(void) { return hud_hires_ce_stock_count; }
char const *hud_hires_ce_stock_tag(long index) { return hud_hires_ce_stock[index].tag; }
long hud_hires_ce_stock_bitmap(long index) { return hud_hires_ce_stock[index].bitmap; }

int hud_hires_ce_stock_matches(long index, unsigned long address, long width, long height,
	unsigned long size)
{
	const struct hud_hires_ce_stock *stock;
	if (index < 0 || (unsigned long)index >= hud_hires_ce_stock_count || !address)
		return 0;
	stock = &hud_hires_ce_stock[index];
	return width == stock->width && height == stock->height && size == stock->size &&
		crc32(0L, (const Bytef *)address, (uInt)size) == stock->crc;
}

char const *hud_hires_asset_tag(long asset)
{
	return hud_hires_embedded[asset].tag;
}

long hud_hires_asset_bitmap(long asset)
{
	return hud_hires_embedded[asset].bitmap;
}

/* whether the texture can stand for a bitmap of this size: a whole multiple
of it, the same both ways */
long hud_hires_asset_fits(long asset, long width, long height)
{
	const struct hud_hires_embedded *embedded = &hud_hires_embedded[asset];

	return width > 0 && height > 0 && embedded->width % width == 0 && embedded->height % height == 0 &&
		embedded->width / width == embedded->height / height && embedded->width / width > 1;
}

/* Changed settings since the previous rendered frame: HUD bit 0, titles bit 1.
 * Pending menu edits do not change config_changes(). */
unsigned long hud_hires_settings_changed(void)
{
	static unsigned long read_at = (unsigned long)-1;
	static unsigned long previous;
	unsigned long current, changed;

	if (read_at == config_changes()) return 0;
	current = (config_boolean("display.high_res_hud") ? 1UL : 0UL) |
		(config_boolean("display.high_res_text") ? 2UL : 0UL);
	changed = read_at == (unsigned long)-1 ? 0 : previous ^ current;
	read_at = config_changes();
	previous = current;
	return changed;
}

int hud_hires_bitmap_affected(unsigned long address, long width, long height, unsigned long changed)
{
	long asset = hud_hires_asset_at(address, width, height);

	return asset >= 0 && asset < hud_hires_asset_count() &&
		(changed & (hud_hires_embedded[asset].title ? 2UL : 1UL)) != 0;
}

long hud_hires_override_find(unsigned long address, unsigned long width, unsigned long height,
	unsigned long level0_size)
{
	static int hud_enabled, titles_enabled;
	static unsigned long read_at = (unsigned long)-1;
	long asset;

	if (read_at != config_changes())
	{
		read_at = config_changes();
		hud_enabled = config_boolean("display.high_res_hud");
		titles_enabled = config_boolean("display.high_res_text");
	}
	if (!hud_enabled && !titles_enabled)
		return -1;
	asset = hud_hires_asset_at(address, (long)width, (long)height);
	if (asset < 0 || asset >= hud_hires_asset_count())
		return -1;
	if (!(hud_hires_embedded[asset].title ? titles_enabled : hud_enabled))
		return -1;
	/* (a Custom Edition map's stock HUD bitmap, laid out as this texture's,
	has its own pixels) */
	if (hud_hires_asset_stock_custom_edition(address, (long)width, (long)height, asset))
	{
		const struct hud_hires_embedded *embedded = &hud_hires_embedded[asset];

		/* Resource maps can be modified too. Match the stock pixels after
		the CE loader has put them in hardware order, not just their name. */
		return width == embedded->ce_width && height == embedded->ce_height &&
			level0_size == embedded->ce_size &&
			crc32(0L, (const Bytef *)address, (uInt)level0_size) == embedded->ce_crc ? asset : -1;
	}
	if (crc32(0L, (const Bytef *)address, (uInt)level0_size) != hud_hires_embedded[asset].crc)
	{
		if (!textures[asset].other_pixels_logged)
		{
			platform_log("high-res hud: %s bitmap %d is not the one its texture was drawn for here "
				"(another language's or a modified map): drawn as it is",
				hud_hires_embedded[asset].tag, hud_hires_embedded[asset].bitmap);
			textures[asset].other_pixels_logged = 1;
		}
		return -1;
	}
	return asset;
}

int hud_hires_override_coverage(long asset)
{
	return asset >= 0 && asset < hud_hires_asset_count() && hud_hires_embedded[asset].coverage;
}

/* ---------- sprites */

/* the placeholders of the textures drawn for some of a bitmap's sprites
(game/source/menus/hud_hires_tags.c): their D3D textures' Data */
/* Room for the gameplay button styles and map-owned sprite placeholders. */
#define MAXIMUM_PLACEHOLDERS 64

static struct
{
	unsigned long data;
	long asset;
} placeholders[MAXIMUM_PLACEHOLDERS];
static long placeholder_count = 0;
/* a bit of 1024 for each placeholder's Data (placeholder_filter_bit): a
texture whose bit is clear is no placeholder, found without searching
them, as the renderer asks for each texture it binds */
static unsigned char placeholder_filter[128];

static unsigned long placeholder_filter_bit(unsigned long data)
{
	return (unsigned long)((data * 2654435761UL) & 0xFFFFFFFFUL) >> 22;
}

/* (after a placeholder's Data has changed) */
static void placeholder_filter_build(void)
{
	long index;

	memset(placeholder_filter, 0, sizeof(placeholder_filter));
	for (index = 0; index < placeholder_count; index++)
	{
		unsigned long bit = placeholder_filter_bit(placeholders[index].data);

		if (placeholders[index].data)
			placeholder_filter[bit >> 3] |= (unsigned char)(1 << (bit & 7));
	}
}

/* the sequences whose sprites the texture is drawn for (hud_hires.h), or 0 */
unsigned long hud_hires_asset_sprites(long asset)
{
	return hud_hires_embedded[asset].sprites;
}

/* whether the texture drawn for some of a bitmap's sprites can be drawn for
the bitmap whose pixels are at address (guest virtual; its first mip level
level0_size bytes): its setting on, the pixels those it was drawn for, and
the texture decoded */
int hud_hires_sprites_drawable(long asset, unsigned long address, unsigned long level0_size)
{
	static int hud_enabled, titles_enabled;
	static unsigned long read_at = (unsigned long)-1;
	unsigned long levels;

	if (read_at != config_changes())
	{
		read_at = config_changes();
		hud_enabled = config_boolean("display.high_res_hud");
		titles_enabled = config_boolean("display.high_res_text");
	}
	if (asset < 0 || asset >= hud_hires_asset_count() || !hud_hires_embedded[asset].sprites ||
		!(hud_hires_embedded[asset].title ? titles_enabled : hud_enabled))
	{
		return 0;
	}
	if (crc32(0L, (const Bytef *)address, (uInt)level0_size) != hud_hires_embedded[asset].crc)
	{
		if (!textures[asset].other_pixels_logged)
		{
			platform_log("high-res hud: %s bitmap %d is not the one its sprites' texture was drawn for "
				"here (another language's or a modified map): drawn as it is",
				hud_hires_embedded[asset].tag, hud_hires_embedded[asset].bitmap);
			textures[asset].other_pixels_logged = 1;
		}
		return 0;
	}
	return hud_hires_override_texture(asset, &levels) != 0;
}

/* the placeholder the game draws the texture's sprites from: its D3D
texture (NULL forgets it) */
void hud_hires_register_placeholder(long asset, const unsigned long *texture)
{
	long index;

	for (index = 0; index < placeholder_count && placeholders[index].asset != asset; index++)
		;
	if (texture && index == placeholder_count && placeholder_count < MAXIMUM_PLACEHOLDERS)
		placeholder_count++;
	if (index < placeholder_count)
	{
		placeholders[index].data = texture ? texture[1] : 0;
		placeholders[index].asset = asset;
	}
	placeholder_filter_build();
}

unsigned int hud_hires_placeholder_texture(unsigned long data, unsigned long *levels)
{
	unsigned long bit = placeholder_filter_bit(data);
	long index;

	if (!(placeholder_filter[bit >> 3] & 1 << (bit & 7)))
		return 0;
	for (index = 0; data && index < placeholder_count; index++)
	{
		if (placeholders[index].data == data)
			return hud_hires_override_texture(placeholders[index].asset, levels);
	}
	return 0;
}

int hud_hires_override_point_threshold(long asset)
{
	return asset >= 0 && asset < hud_hires_asset_count() && hud_hires_embedded[asset].point_threshold;
}

/* ---------- decoding */

#include "hud_upscale.inl"

unsigned char *hud_hires_upscale_pixels(const unsigned char *bgra, unsigned long width, unsigned long height)
{
	return upscale_pixels(bgra, width, height, 256);
}

static unsigned char *png_decode(const unsigned char *data, unsigned long size,
	unsigned long *png_width, unsigned long *png_height);

/* The background's old icon otherwise draws over the existing high-res meter
 * contour. Only the five known Xbox sheets get this matching contour; their
 * text, and customized sheets, retain their original pixels and layout. */
static void upscale_outline(unsigned char *pixels, const unsigned char *bgra,
	unsigned long width, unsigned long height, long kind)
{
	unsigned long crc, png_width, png_height, row;
	long asset;
	unsigned char *outline;
	char const *name;
	unsigned long left, top, right, bottom;

	if (width != 128 || height != 32 || (kind != 2 && kind != 3))
		return;
	crc = crc32(0L, bgra, (uInt)(width * height * 4));
	if (kind == 2)
	{
		if (crc != 0x23894da5UL && crc != 0x38fb467aUL && crc != 0xcd279468UL)
			return;
		name = "ui\\hud\\redraws\\vehicle_wrench_outline";
		left = 73; top = 11; right = 101; bottom = 25;
	}
	else
	{
		if (crc != 0x17446e88UL && crc != 0xb14f00a1UL)
			return;
		name = "ui\\hud\\redraws\\passenger_health_outline";
		left = 74; top = 10; right = 89; bottom = 24;
	}
	for (asset = 0; asset < hud_hires_asset_count(); asset++)
	{
		const struct hud_hires_embedded *embedded = &hud_hires_embedded[asset];

		if (strcmp(embedded->tag, name))
			continue;
		outline = png_decode((const unsigned char *)embedded->png, embedded->png_size, &png_width, &png_height);
		if (outline && png_width == width * 4 && png_height == height * 4)
			for (row = top * 4; row < bottom * 4; row++)
				memcpy(pixels + (row * width * 4 + left * 4) * 4,
					outline + (row * width * 4 + left * 4) * 4, (right - left) * 16);
		free(outline);
		break;
	}
}

unsigned int hud_hires_upscale_texture(const unsigned char *bgra, unsigned long width,
	unsigned long height, long kind, unsigned long *levels)
{
	unsigned char *pixels;
	unsigned long largest;
	GLuint texture;

	if (!xgpu_gl_ready())
		return 0;
	pixels = kind == 4 ? upscale_pixels(bgra, width, height, 512) : hud_hires_upscale_pixels(bgra, width, height);
	if (!pixels)
		return 0;
	upscale_outline(pixels, bgra, width, height, kind);
	*levels = 1;
	for (largest = (width > height ? width : height) * 4; largest > 1; largest >>= 1)
		(*levels)++;
	glGenTextures(1, &texture);
	glBindTexture(GL_TEXTURE_2D, texture);
	glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_BASE_LEVEL, 0);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAX_LEVEL, (GLint)*levels - 1);
	glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, (GLsizei)width * 4, (GLsizei)height * 4,
		0, GL_RGBA, GL_UNSIGNED_BYTE, pixels);
	glGenerateMipmap(GL_TEXTURE_2D);
	xgpu_gl_state_invalidate();
	free(pixels);
	return texture;
}

#ifdef HALO_XENON
/* Halo 360 FPS (stutter, 2026-12-07): the processor's time base ticks spent inflating a HUD PNG's rows and
undoing their filters (and halving them), summed since the start, for the console's "made in" line
(xenon_d3d.inl) */
unsigned long hud_hires_png_inflate_ticks, hud_hires_png_filter_ticks;
static unsigned long png_ticks(void)
{
	unsigned long now;

	__asm__ volatile("mftbl %0" : "=r"(now));
	return now;
}
#define PNG_TIME_START(name) unsigned long name = png_ticks()
#define PNG_TIME_ADD(name, total) ((total) += png_ticks() - (name))
#else
#define PNG_TIME_START(name) (void)0
#define PNG_TIME_ADD(name, total) (void)0
#endif

static unsigned long big_endian_long(const unsigned char *bytes)
{
	return ((unsigned long)bytes[0] << 24) | ((unsigned long)bytes[1] << 16) |
		((unsigned long)bytes[2] << 8) | bytes[3];
}

static unsigned char paeth(unsigned char left, unsigned char up, unsigned char up_left)
{
	int estimate = (int)left + up - up_left;
	int to_left = abs(estimate - left), to_up = abs(estimate - up), to_up_left = abs(estimate - up_left);

	if (to_left <= to_up && to_left <= to_up_left)
		return left;
	return to_up <= to_up_left ? up : up_left;
}

/* the PNG's texels, RGBA in rows top first, and its size; NULL if it is not
one that tools/hud_assets.py writes */
static unsigned char *png_decode(const unsigned char *data, unsigned long size, unsigned long *png_width,
	unsigned long *png_height)
{
	unsigned long position = 8;
	unsigned long width = size >= 33 ? big_endian_long(data + 16) : 0;
	unsigned long height = size >= 33 ? big_endian_long(data + 20) : 0;
	unsigned long stride = width * 4, filtered_size = height * (stride + 1);
	unsigned char *compressed = NULL, *filtered = NULL, *pixels = NULL;
	unsigned long compressed_size = 0, row, column;
	uLongf inflated_size = filtered_size;
	int result;
#ifdef HALO_XENON
	unsigned long filter_from = 0;
#endif

	if (size < 33 || memcmp(data, "\x89PNG\r\n\x1a\n", 8) || memcmp(data + 12, "IHDR", 4) ||
		!width || !height || width > 8192 || height > 8192 ||
		data[24] != 8 || data[25] != 6 || data[28] != 0)
		return NULL;
	if (filtered_size + stride * height > MAXIMUM_DECODED_SIZE)
	{
		platform_log("png: %lux%lu is too large to decode (more than %lu MB)", width, height,
			MAXIMUM_DECODED_SIZE >> 20);
		return NULL;
	}
	*png_width = width;
	*png_height = height;
	compressed = malloc(size);
	while (compressed && position + 12 <= size)
	{
		unsigned long length = big_endian_long(data + position);

		if (length > size - position - 12)
			break;
		if (!memcmp(data + position + 4, "IDAT", 4))
		{
			memcpy(compressed + compressed_size, data + position + 8, length);
			compressed_size += length;
		}
		else if (!memcmp(data + position + 4, "IEND", 4))
		{
			break;
		}
		position += 12 + length;
	}
	filtered = compressed ? malloc(filtered_size) : NULL;
	pixels = filtered ? malloc(stride * height) : NULL;
	if (!pixels)
	{
#ifdef HALO_XENON
		platform_log("png: %lux%lu: no memory (%lu + %lu + %lu bytes)", width, height, size, filtered_size, stride * height);
#endif
		goto failed;
	}
	{
		PNG_TIME_START(inflate_from);
		result = uncompress(filtered, &inflated_size, compressed, compressed_size);
		PNG_TIME_ADD(inflate_from, hud_hires_png_inflate_ticks);
	}
	/* (the game's zlib is 1.1, which can stop short of saying the stream has
	ended when the output is exactly full: all of it is enough) */
	if ((result != Z_OK && result != Z_BUF_ERROR) || inflated_size != filtered_size)
	{
#ifdef HALO_XENON
		platform_log("png: %lux%lu: inflating gave %d, %lu of %lu bytes", width, height, result,
			(unsigned long)inflated_size, filtered_size);
#endif
		goto failed;
	}
	/* (each row by its filter, the first pixel's 4 bytes, which have none to
	their left, apart; the first row has none above: zeroes) */
#ifdef HALO_XENON
	filter_from = png_ticks();
#endif
	for (row = 0; row < height; row++)
	{
		const unsigned char *line = filtered + row * (stride + 1) + 1;
		unsigned char filter = line[-1];
		unsigned char *out = pixels + row * stride;
		const unsigned char *above = row ? out - stride : NULL;

		if (filter > 4)
			goto failed;
#ifdef HALO_XENON
		/* port (Halo 360 FPS): a turn for the loader, which shares this hardware thread, every 32 rows
		(inflating above is still one piece) */
		if (!(row & 31))
		{
			extern void xenon_thread_yield(void);

			xenon_thread_yield();
		}
#endif
		if (!above && filter == 2)
			filter = 0; /* (up: zero) */
		else if (!above && filter == 4)
			filter = 1; /* (Paeth of left, zero and zero: left) */
		switch (filter)
		{
		case 0:
			memcpy(out, line, stride);
			break;
		case 1:
			memcpy(out, line, 4);
			for (column = 4; column < stride; column++)
				out[column] = (unsigned char)(line[column] + out[column - 4]);
			break;
		case 2:
			for (column = 0; column < stride; column++)
				out[column] = (unsigned char)(line[column] + above[column]);
			break;
		case 3:
			for (column = 0; column < 4; column++)
				out[column] = (unsigned char)(line[column] + (above ? above[column] : 0) / 2);
			for (column = 4; column < stride; column++)
				out[column] = (unsigned char)(line[column] +
					((unsigned)out[column - 4] + (above ? above[column] : 0)) / 2);
			break;
		default:
			/* (Paeth of zero, up and zero: up) */
			for (column = 0; column < 4; column++)
				out[column] = (unsigned char)(line[column] + above[column]);
			for (column = 4; column < stride; column++)
				out[column] = (unsigned char)(line[column] + paeth(out[column - 4], above[column], above[column - 4]));
			break;
		}
	}
	PNG_TIME_ADD(filter_from, hud_hires_png_filter_ticks);
	free(compressed);
	free(filtered);
	return pixels;

failed:
	free(compressed);
	free(filtered);
	free(pixels);
	return NULL;
}

/* a GL texture of a decoded PNG's texels (which it frees), as below */
static unsigned int png_pixels_texture(unsigned char *pixels, unsigned long width, unsigned long height,
	unsigned long *levels)
{
	unsigned long largest;
	GLuint texture;

	/* (no OpenGL: a null renderer's postgame scoreboard asks for its icons) */
	if (!pixels || !xgpu_gl_ready())
	{
		free(pixels);
		return 0;
	}
	*levels = 1;
	for (largest = width > height ? width : height; largest > 1; largest >>= 1)
		(*levels)++;
	glGenTextures(1, &texture);
	glBindTexture(GL_TEXTURE_2D, texture);
	xgpu_gl_state_invalidate();
	glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_BASE_LEVEL, 0);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAX_LEVEL, (GLint)*levels - 1);
	glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, (GLsizei)width, (GLsizei)height, 0, GL_RGBA, GL_UNSIGNED_BYTE, pixels);
	glGenerateMipmap(GL_TEXTURE_2D);
	xgpu_gl_state_invalidate();
	free(pixels);
	return texture;
}

unsigned int hud_hires_png_texture(const void *png, unsigned long size, unsigned long *levels)
{
	unsigned long width = 0, height = 0;
	unsigned char *pixels = png_decode(png, size, &width, &height);

	return png_pixels_texture(pixels, width, height, levels);
}

unsigned int hud_hires_override_texture(long asset, unsigned long *levels)
{
	const struct hud_hires_embedded *embedded;

	if (asset < 0 || asset >= hud_hires_asset_count() || textures[asset].failed || !xgpu_gl_ready())
		return 0;
	if (textures[asset].texture)
	{
		*levels = textures[asset].levels;
		return textures[asset].texture;
	}
	embedded = &hud_hires_embedded[asset];
	{
		unsigned char *pixels = NULL;
		unsigned long width = 0, height = 0;
		int decoded = 0;

#ifdef HUD_HIRES_DECODE_AHEAD
		/* (its PNG decoded as the map loaded, or being decoded: waited for) */
		pthread_mutex_lock(&decode_lock);
		while (textures[asset].decode_state == _decode_decoding)
			pthread_cond_wait(&decode_finished, &decode_lock);
		if (textures[asset].decode_state == _decode_done)
		{
			pixels = textures[asset].pixels;
			width = textures[asset].width;
			height = textures[asset].height;
			textures[asset].pixels = NULL;
			decoded = 1;
		}
		textures[asset].decode_state = _decode_none;
		pthread_mutex_unlock(&decode_lock);
#endif
		if (!decoded)
			pixels = png_decode((const unsigned char *)embedded->png, embedded->png_size, &width, &height);
		textures[asset].texture = png_pixels_texture(pixels, width, height, &textures[asset].levels);
	}
	if (!textures[asset].texture)
	{
		platform_log("high-res hud: could not decode the texture for %s bitmap %d", embedded->tag, embedded->bitmap);
		textures[asset].failed = 1;
		return 0;
	}
	*levels = textures[asset].levels;
	return textures[asset].texture;
}

/* ---------- decoding ahead */

#ifdef HUD_HIRES_DECODE_AHEAD
static void *decode_thread_main(void *unused)
{
	long asset, count = hud_hires_asset_count();

	(void)unused;
	for (asset = 0; asset < count; asset++)
	{
		const struct hud_hires_embedded *embedded = &hud_hires_embedded[asset];
		unsigned long width = 0, height = 0;
		unsigned char *pixels;

#ifdef HALO_XENON
		/* port (Halo 360 FPS): a turn for the loader, which shares this hardware thread (xenon_threads.c) */
		sched_yield();
#endif

		pthread_mutex_lock(&decode_lock);
		if (decode_stopping)
		{
			pthread_mutex_unlock(&decode_lock);
			break;
		}
		if (textures[asset].decode_state != _decode_queued)
		{
			pthread_mutex_unlock(&decode_lock);
			continue;
		}
		textures[asset].decode_state = _decode_decoding;
		pthread_mutex_unlock(&decode_lock);
		pixels = png_decode((const unsigned char *)embedded->png, embedded->png_size, &width, &height);
		pthread_mutex_lock(&decode_lock);
		textures[asset].pixels = pixels;
		textures[asset].width = width;
		textures[asset].height = height;
		textures[asset].decode_state = _decode_done;
		pthread_cond_broadcast(&decode_finished);
		pthread_mutex_unlock(&decode_lock);
	}
	pthread_mutex_lock(&decode_lock);
	decode_running = 0;
	pthread_cond_broadcast(&decode_finished);
	pthread_mutex_unlock(&decode_lock);
	return NULL;
}
#endif

void hud_hires_map_unloaded(void)
{
#ifdef HUD_HIRES_DECODE_AHEAD
	long asset;

	pthread_mutex_lock(&decode_lock);
	decode_stopping = 1;
	while (decode_running)
		pthread_cond_wait(&decode_finished, &decode_lock);
	pthread_mutex_unlock(&decode_lock);
	for (asset = 0; asset < MAXIMUM_TEXTURES; asset++)
	{
		free(textures[asset].pixels);
		textures[asset].pixels = NULL;
		textures[asset].decode_state = _decode_none;
	}
#endif
}

void hud_hires_map_loaded(const long *assets, long count)
{
#ifdef HUD_HIRES_DECODE_AHEAD
	long index, queued = 0;
	pthread_t thread;

	hud_hires_map_unloaded();
	/* (none for a test's run that draws nothing, or with the high-res HUD
	off: then each is decoded when first drawn, as titles are) */
	if (!config_boolean("display.high_res_hud") || config_boolean("debug.null_renderer"))
		return;
	for (index = 0; index < count; index++)
	{
		long asset = assets[index];

		if (asset >= 0 && asset < hud_hires_asset_count() && !hud_hires_embedded[asset].title &&
			!textures[asset].texture && !textures[asset].failed)
		{
			textures[asset].decode_state = _decode_queued;
			queued++;
		}
	}
	if (!queued)
		return;
	decode_stopping = 0;
	decode_running = 1;
#ifdef HALO_XENON
	{ extern void xenon_thread_next(const char *); xenon_thread_next("hud decode"); }   /* port (Halo 360 FPS): its hardware thread, xenon_threads.c */
#endif
	if (pthread_create(&thread, NULL, decode_thread_main, NULL) == 0)
	{
		pthread_detach(thread);
	}
	else
	{
		decode_running = 0;
		for (index = 0; index < MAXIMUM_TEXTURES; index++)
			textures[index].decode_state = _decode_none;
	}
#else
	(void)assets;
	(void)count;
#endif
}

#ifdef HALO_XENON
/* Halo 360 FPS: an embedded PNG's texels as 8-bit RGBA, for the Xbox 360's GPU code
(xbox360/graphics/xenon_d3d.inl), which has no OpenGL; the caller frees them. NULL: it could not be
decoded. (Until 2026-12-05 the console's copy was in the Mac's byte order and was turned round here,
into a copy of the file: scripts/game/embed_assets.py now writes the words in the console's own order.) */
static unsigned char *embedded_rgba(const struct hud_hires_embedded *embedded, unsigned long *width,
	unsigned long *height)
{
	return png_decode((const unsigned char *)embedded->png, embedded->png_size, width, height);
}

static unsigned long *rgba_to_argb(unsigned char *pixels, unsigned long width, unsigned long height)
{
	unsigned long *words = pixels ? malloc(width * height * 4) : NULL;
	unsigned long at;

	for (at = 0; words && at < width * height; at++)
		words[at] = ((unsigned long)pixels[at * 4 + 3] << 24) | ((unsigned long)pixels[at * 4] << 16) |
			((unsigned long)pixels[at * 4 + 1] << 8) | pixels[at * 4 + 2];
	free(pixels);
	return words;
}

/* the texture drawn for the placeholder whose D3D texture has this Data, or -1: no placeholder's */
long hud_hires_placeholder_asset(unsigned long data)
{
	unsigned long bit = placeholder_filter_bit(data);
	long index;

	if (!data || !(placeholder_filter[bit >> 3] & 1 << (bit & 7)))
		return -1;
	for (index = 0; index < placeholder_count; index++)
		if (placeholders[index].data == data && placeholders[index].asset < hud_hires_asset_count())
			return placeholders[index].asset;
	return -1;
}

/* a button's texture (a placeholder's) as 32-bit ARGB words; the caller frees it. NULL: not decoded */
unsigned long *hud_hires_button_pixels(long asset, unsigned long *width, unsigned long *height)
{
	return rgba_to_argb(embedded_rgba(&hud_hires_embedded[asset], width, height), *width, *height);
}

/* the texture drawn for a placeholder, as 32-bit ARGB words; the caller frees it. NULL: not a
placeholder. Until 2026-12-03 the empty placeholder was drawn: a gap in "Use [right stick] to look
around". */
unsigned long *hud_hires_placeholder_pixels(unsigned long data, unsigned long *width, unsigned long *height)
{
	long asset = hud_hires_placeholder_asset(data);

	return asset >= 0 ? hud_hires_button_pixels(asset, width, height) : NULL;
}

/* one PNG row undone from its filter (as png_decode does): above is the row before, NULL for the first */
static int png_unfilter(unsigned char *out, const unsigned char *line, const unsigned char *above,
	unsigned long stride, unsigned char filter)
{
	unsigned long column;

	if (filter > 4)
		return 0;
	if (!above && filter == 2)
		filter = 0;
	else if (!above && filter == 4)
		filter = 1;
	switch (filter)
	{
	case 0:
		memcpy(out, line, stride);
		break;
	case 1:
		memcpy(out, line, 4);
		for (column = 4; column < stride; column++)
			out[column] = (unsigned char)(line[column] + out[column - 4]);
		break;
	case 2:
		for (column = 0; column < stride; column++)
			out[column] = (unsigned char)(line[column] + above[column]);
		break;
	case 3:
		for (column = 0; column < 4; column++)
			out[column] = (unsigned char)(line[column] + (above ? above[column] : 0) / 2);
		for (column = 4; column < stride; column++)
			out[column] = (unsigned char)(line[column] + ((unsigned)out[column - 4] + (above ? above[column] : 0)) / 2);
		break;
	default:
		for (column = 0; column < 4; column++)
			out[column] = (unsigned char)(line[column] + above[column]);
		for (column = 4; column < stride; column++)
			out[column] = (unsigned char)(line[column] + paeth(out[column - 4], above[column], above[column - 4]));
		break;
	}
	return 1;
}

/* (2026-12-04) A PNG decoded straight to half its size, as 32-bit ARGB words, a few rows at a time.
The meters' 2048x2048 sheets need 33 MB to decode whole and 16 MB a copy, and the console's heap had
no room for them ("no memory"). A sheet's largest level is never what the screen shows
(the redraws are 8 times the map's bitmaps, drawn at about their size), except for the meters' exact
segment numbers in red, which their shader reads from the largest level (nv2a_psh.c, point_threshold):
with exact_red, red is the top-left texel of each two by two, not their mean. The rest is the rounded
mean, as the next level of the Mac's mipmaps. */
static unsigned long *png_decode_half_argb(const unsigned char *data, unsigned long size,
	unsigned long *half_width, unsigned long *half_height, int exact_red)
{
	unsigned long width = size >= 33 ? big_endian_long(data + 16) : 0;
	unsigned long height = size >= 33 ? big_endian_long(data + 20) : 0;
	unsigned long stride = width * 4, position = 8, compressed_size = 0, row, x;
	unsigned char *compressed = NULL, *line = NULL, *rows = NULL;
	unsigned long *out = NULL;
	z_stream stream;
	int ready = 0;

	if (size < 33 || memcmp(data, "\x89PNG\r\n\x1a\n", 8) || memcmp(data + 12, "IHDR", 4) ||
		width < 2 || height < 2 || (width & 1) || (height & 1) || width > 8192 || height > 8192 ||
		data[24] != 8 || data[25] != 6 || data[28] != 0)
		return NULL;
	compressed = malloc(size);
	line = malloc(stride + 1);
	rows = malloc(stride * 2);
	out = malloc(width / 2 * (height / 2) * 4);
	if (!compressed || !line || !rows || !out)
		goto failed;
	while (position + 12 <= size)
	{
		unsigned long length = big_endian_long(data + position);

		if (length > size - position - 12)
			break;
		if (!memcmp(data + position + 4, "IDAT", 4))
		{
			memcpy(compressed + compressed_size, data + position + 8, length);
			compressed_size += length;
		}
		else if (!memcmp(data + position + 4, "IEND", 4))
			break;
		position += 12 + length;
	}
	memset(&stream, 0, sizeof(stream));
	stream.next_in = compressed;
	stream.avail_in = (uInt)compressed_size;
	if (inflateInit(&stream) != Z_OK)
		goto failed;
	ready = 1;
	for (row = 0; row < height; row++)
	{
		unsigned char *now = rows + (row & 1) * stride;
		const unsigned char *before = row ? rows + ((row - 1) & 1) * stride : NULL;
		int result;

		PNG_TIME_START(row_from);
#ifdef HALO_XENON
		unsigned long filter_row_from;
#endif

		stream.next_out = line;
		stream.avail_out = (uInt)(stride + 1);
		result = inflate(&stream, Z_SYNC_FLUSH);
		PNG_TIME_ADD(row_from, hud_hires_png_inflate_ticks);
#ifdef HALO_XENON
		filter_row_from = png_ticks();
#endif
		if ((result != Z_OK && result != Z_STREAM_END) || stream.avail_out || !png_unfilter(now, line + 1, before, stride, line[0]))
		{
			platform_log("png: %lux%lu: row %lu could not be inflated (%d)", width, height, row, result);
			goto failed;
		}
		if (row & 1)
		{
			const unsigned char *top = before, *bottom = now;
			unsigned long *target = out + (row / 2) * (width / 2);

			for (x = 0; x < width / 2; x++)
			{
				const unsigned char *a = top + x * 8, *b = a + 4, *c = bottom + x * 8, *d = c + 4;
				unsigned long red = exact_red ? a[0] : ((unsigned)a[0] + b[0] + c[0] + d[0] + 2) / 4;
				unsigned long green = ((unsigned)a[1] + b[1] + c[1] + d[1] + 2) / 4;
				unsigned long blue = ((unsigned)a[2] + b[2] + c[2] + d[2] + 2) / 4;
				unsigned long alpha = ((unsigned)a[3] + b[3] + c[3] + d[3] + 2) / 4;

				target[x] = (alpha << 24) | (red << 16) | (green << 8) | blue;
			}
		}
		PNG_TIME_ADD(filter_row_from, hud_hires_png_filter_ticks);
	}
	inflateEnd(&stream);
	free(compressed);
	free(line);
	free(rows);
	*half_width = width / 2;
	*half_height = height / 2;
	return out;

failed:
	if (ready)
		inflateEnd(&stream);
	free(compressed);
	free(line);
	free(rows);
	free(out);
	return NULL;
}

/* (2026-12-04) the texture drawn in place of a whole bitmap (hud_hires_override_find: the health,
shield and ammo meters and the other redrawn HUD sheets), as 32-bit ARGB words; the caller frees it.
NULL: it could not be decoded. Until then the console drew the map's own, smaller bitmaps. A sheet of
more than 512x512 texels comes at half its size (png_decode_half_argb): at full size the sheets of one
map filled the console's heap and later ones could not be made (the motion sensor's sweep was missing). Half size was not enough: the heap still filled on 7 of the 11 test levels, until
other rooms were cut and the console kept only the sheets' levels the screen reads (xenon_d3d.inl). */
unsigned long *hud_hires_override_pixels(long asset, unsigned long *width, unsigned long *height)
{
	const struct hud_hires_embedded *embedded;

	if (asset < 0 || asset >= hud_hires_asset_count())
		return NULL;
	embedded = &hud_hires_embedded[asset];
	if (embedded->width * embedded->height > 512UL * 512UL)
	{
		return png_decode_half_argb((const unsigned char *)embedded->png, embedded->png_size, width, height,
			embedded->point_threshold);
	}
	return rgba_to_argb(embedded_rgba(embedded, width, height), *width, *height);
}

/* (Halo 360 FPS, stutter 2026-12-07) A HUD texture's mip levels as xenon_d3d.inl keeps them for a bitmap
of bitmap_width by bitmap_height with its default settings, made ahead (game/assets/hud/console): each level 32-bit ARGB words in levels[], all the caller's to free; the
top level's size in width and height. Their number; 0: none made ahead for this asset and size (or out
of memory), and the caller makes them from the texture's own PNG. Decoding this is about a twelfth of
the work: the console decoded up to 2048x2048 texels to keep 512x512 (0.6 s, one frame). */
unsigned int hud_hires_console_levels(long asset, unsigned long bitmap_width, unsigned long bitmap_height,
	unsigned long *levels[13], unsigned long *width, unsigned long *height)
{
	const struct hud_hires_console_sheet *sheet = NULL;
	unsigned char *rgba;
	unsigned long strip_width = 0, strip_height = 0, row = 0;
	unsigned int index, count;

	for (index = 0; index < hud_hires_console_sheet_count; index++)
		if (hud_hires_console_sheets[index].asset == asset)
		{
			sheet = &hud_hires_console_sheets[index];
			break;
		}
	if (!sheet || sheet->bitmap_width != bitmap_width || sheet->bitmap_height != bitmap_height ||
		!sheet->levels || sheet->levels > 13)
		return 0;
	rgba = png_decode((const unsigned char *)sheet->png, sheet->png_size, &strip_width, &strip_height);
	if (!rgba || strip_width != sheet->width)
	{
		free(rgba);
		return 0;
	}
	count = sheet->levels;
	for (index = 0; index < count; index++)
	{
		unsigned long level_width = sheet->width >> index ? sheet->width >> index : 1;
		unsigned long level_height = sheet->height >> index ? sheet->height >> index : 1, x, y;
		unsigned long *words = row + level_height <= strip_height ? malloc(level_width * level_height * 4) : NULL;

		if (!words)
		{
			while (index--)
				free(levels[index]);
			free(rgba);
			return 0;
		}
		for (y = 0; y < level_height; y++, row++)
		{
			const unsigned char *texel = rgba + row * strip_width * 4;

			for (x = 0; x < level_width; x++, texel += 4)
				words[y * level_width + x] = ((unsigned long)texel[3] << 24) | ((unsigned long)texel[0] << 16) |
					((unsigned long)texel[1] << 8) | texel[2];
		}
		levels[index] = words;
	}
	free(rgba);
	*width = sheet->width;
	*height = sheet->height;
	return count;
}

/* (2026-12-04) a HUD sheet that has no redraw, four times its size (hud_hires_upscale_at gives its
kind), as hud_hires_upscale_texture makes it on the Mac, as 32-bit ARGB words; argb is its largest
level. The caller frees it; NULL: not made */
unsigned long *hud_hires_upscale_argb(const unsigned long *argb, unsigned long width, unsigned long height,
	long kind)
{
	unsigned char *bgra = malloc(width * height * 4), *pixels = NULL;
	unsigned long at;

	for (at = 0; bgra && at < width * height; at++)
	{
		bgra[at * 4] = (unsigned char)argb[at];
		bgra[at * 4 + 1] = (unsigned char)(argb[at] >> 8);
		bgra[at * 4 + 2] = (unsigned char)(argb[at] >> 16);
		bgra[at * 4 + 3] = (unsigned char)(argb[at] >> 24);
	}
	if (bgra)
		pixels = kind == 4 ? upscale_pixels(bgra, width, height, 512) : hud_hires_upscale_pixels(bgra, width, height);
	if (pixels)
		upscale_outline(pixels, bgra, width, height, kind);
	free(bgra);
	return pixels ? rgba_to_argb(pixels, width * 4, height * 4) : NULL;
}
#endif
