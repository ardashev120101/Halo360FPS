/*
XENON_LOADING_LIGHT.C

Halo 360 FPS: Halo's own loading screen while the game starts (2026-12-22, a player: "everywhere we use the ring, let's use this
loading screen instead (in the game)"). A level's loading draws it with the graphics chip (source/interface/progress_bar.c).
While the game starts, the chip is not set up at first and the game's thread is busy, so the processor paints it into the
screen's memory, on the hardware thread that turned the launcher's ring.

The sums are progress_bar.c's and its two shaders', at the original's 640x480:
  - the last picture stays, a little larger, softer and fainter: the light's trail. Four looks at it a texel's part apart,
    each between four texels; across and down fall apart, so that is three texels a row and three rows a picture;
  - the picture under the light is added: blue is its grey, green half of it, red a quarter, times the mask, which is brightest
    in its middle and 5 of 255 everywhere else;
  - each of the two is rounded to 8 bits, as in the Mac's build: the trail's last greys come from that.
Then it is made as large as the screen and written in the screen's tiles.

In vectors of floats: this processor's vector unit has no whole-number multiply. Each colour is a plane of its own, a byte a
texel. A row's three texels are picked out of 32 bytes by one vec_perm each, its places worked out once.

A picture is as large as the processor's second cache, and a line that has to come from memory costs as much as 500
instructions. So BAND rows are made and shown at a time, while they are in the cache; the last picture's rows are asked for
two rows ahead; and a row that is about to be written is taken without being read. (The first form made a whole picture, then
showed it: 16.8 ms of the 16.7 there are, console two, 2026-12-22)
*/

#include <altivec.h>
#include <malloc.h>
#include <math.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "xenon_loading_light.h"

typedef __vector unsigned char bytes16;
typedef __vector unsigned short halves8;
typedef __vector unsigned int words4;
typedef __vector float floats4;

enum
{
	WIDE = 640, HIGH = 480,          /* the picture that is worked out */
	LINE = 128,                      /* the cache's */
	ROW = 6 * LINE,                  /* a row in memory, whole lines: a vec_perm looks up to 32 bytes past its place */
	BAND = 16,                       /* rows made and shown at a time */
	BLOCKS = WIDE / 16,
	PLANES = 3,                      /* blue, green, red */
	MASK_WIDE = 128, MASK_HIGH = 16,
	SCREEN_WIDEST = 1920
};

static struct
{
	/* the last picture and the one being made: PLANES times HIGH rows; which is the last */
	unsigned char *pictures[2];
	int last;
	/* the greys at 640x480 */
	unsigned char *greys;
	/* the trail, across: where each 16 texels' 32 bytes begin, the places of the three texels in them, their weights */
	short from[BLOCKS];
	bytes16 places[BLOCKS][3];
	floats4 across[BLOCKS][3][4];
	/* and down: the first of the three rows, and their weights */
	short above[HIGH];
	float down[HIGH][3];
	/* three rows of each plane, softened across; which rows of the last picture they are */
	floats4 soft[PLANES][3][WIDE / 4];
	int soft_row[PLANES][3];
	/* the mask: across (by its own texels) and down (by this picture's rows), 250 at the most, the 5 left out */
	float mask_across[MASK_WIDE], mask_down[HIGH];
	/* a row of the light: what it adds to blue */
	floats4 light[WIDE / 4], mask_now[WIDE / 4];
	/* the screen */
	uint32_t *screen;
	int width, height, pitch;
	/* its rows' places in the picture: the row above, and how much of the one below, in eighths */
	short *row_above;
	unsigned char *row_below;
	/* its columns' places when it is not once or twice as wide */
	short *column;
	unsigned char *column_right;
	bytes16 mixed[PLANES][BLOCKS + 2], line[2][PLANES][SCREEN_WIDEST / 16 + 2];
} *light;

static const bytes16 no_bytes = { 0 };

static floats4 all(float value)
{
	return (floats4){ value, value, value, value };
}

/* ---------- once */

/* a bilinear look at `at` (in texels, the first one's middle at 0) shared by the three texels from `first` on */
static void share(float weights[3], int first, float at, int count, float part)
{
	int left = (int)floorf(at);
	float right = at - (float)left;

	if (at <= 0.0f)
		left = 0, right = 0.0f;
	if (left >= count - 1)
		left = count - 1, right = 0.0f;
	weights[left - first] += part * (1.0f - right);
	if (right > 0.0f)
		weights[left + 1 - first] += part * right;
}

/* where the trail's looks are on one axis of `count` texels: texture coordinates from `begin` to `end` over a square 1/128
larger than the screen on each side; `apart` as halo_front_buffer_spread has it for a front buffer of this size */
static int looks(int place, int count, float begin, float end, float apart, float weights[3])
{
	const float edge = 1.0f + 1.0f / 128.0f, at = ((float)place + 0.5f) / (float)count * 2.0f - 1.0f;
	const float middle = begin + (at + edge) / (2.0f * edge) * (end - begin) - 0.5f;
	int first = (int)floorf(middle - apart);

	first = first < 0 ? 0 : first > count - 3 ? count - 3 : first;
	weights[0] = weights[1] = weights[2] = 0.0f;
	share(weights, first, middle - apart, count, 0.5f);
	share(weights, first, middle + apart, count, 0.5f);
	return first;
}

static void trail_prepare(void)
{
	const float apart = sqrtf(0.1f * 0.1f + 1.0f / 16.0f);
	int x, y, k;

	for (x = 0; x < WIDE; x++)
	{
		const int block = x / 16, lane = x % 16;
		float weights[3];
		const int first = looks(x, WIDE, 3.0f, 637.0f, apart, weights);

		if (!lane)
			light->from[block] = (short)first;
		for (k = 0; k < 3; k++)
		{
			((unsigned char *)&light->places[block][k])[lane] = (unsigned char)(first + k - light->from[block]);
			((float *)light->across[block][k])[lane] = weights[k];
		}
	}
	for (y = 0; y < HIGH; y++)
		light->above[y] = (short)looks(y, HIGH, 0.0f, 480.0f, apart, light->down[y]);
}

/* the picture at twice its size, between its texels as the chip looks at it */
static void greys_prepare(const unsigned char *greys)
{
	int x, y;

	for (y = 0; y < HIGH; y++)
	{
		const int y0 = (y - 1) >> 1, a = y0 < 0 ? 0 : y0, b = y0 + 1 >= LOADING_LIGHT_HIGH ? LOADING_LIGHT_HIGH - 1 : y0 + 1;
		const unsigned char *up = greys + a * LOADING_LIGHT_WIDE, *low = greys + b * LOADING_LIGHT_WIDE;
		const int lower = y & 1 ? 1 : 3;           /* (quarters of the row below) */
		unsigned char *to = light->greys + y * ROW;

		for (x = 0; x < WIDE; x++)
		{
			const int x0 = (x - 1) >> 1, c = x0 < 0 ? 0 : x0, d = x0 + 1 >= LOADING_LIGHT_WIDE ? LOADING_LIGHT_WIDE - 1 : x0 + 1;
			const int right = x & 1 ? 1 : 3;

			to[x] = (unsigned char)(((up[c] * (4 - right) + up[d] * right) * (4 - lower) +
				(low[c] * (4 - right) + low[d] * right) * lower + 8) >> 4);
		}
	}
}

static void mask_prepare(void)
{
	int x, y;

	for (x = 0; x < MASK_WIDE; x++)
		light->mask_across[x] = 250.0f * sinf(3.1415f * (float)x / 127.0f);
	for (y = 0; y < HIGH; y++)
	{
		float at = ((float)y + 0.5f) / (float)HIGH * (float)MASK_HIGH - 0.5f, below;
		int above;

		at = at < 0.0f ? 0.0f : at > MASK_HIGH - 1 ? MASK_HIGH - 1 : at;
		above = (int)at < MASK_HIGH - 1 ? (int)at : MASK_HIGH - 2;
		below = at - (float)above;
		light->mask_down[y] = powf(sinf(3.1415f * (float)above / 15.0f), 0.75f) * (1.0f - below) +
			powf(sinf(3.1415f * (float)(above + 1) / 15.0f), 0.75f) * below;
	}
}

static int screen_prepare(uint32_t *screen, int width, int height, int pitch)
{
	int place;

	light->screen = screen;
	light->width = width;
	light->height = height;
	light->pitch = pitch;
	light->row_above = malloc((size_t)height * sizeof(short));
	light->row_below = malloc((size_t)height);
	light->column = malloc((size_t)width * sizeof(short));
	light->column_right = malloc((size_t)width);
	if (!light->row_above || !light->row_below || !light->column || !light->column_right)
		return -1;
	for (place = 0; place < height; place++)
	{
		float at = ((float)place + 0.5f) * (float)HIGH / (float)height - 0.5f;

		at = at < 0.0f ? 0.0f : at > HIGH - 1 ? HIGH - 1 : at;
		light->row_above[place] = (short)((int)at < HIGH - 1 ? (int)at : HIGH - 2);
		light->row_below[place] = (unsigned char)((at - (float)light->row_above[place]) * 8.0f + 0.5f);
	}
	for (place = 0; place < width; place++)
	{
		float at = ((float)place + 0.5f) * (float)WIDE / (float)width - 0.5f;

		at = at < 0.0f ? 0.0f : at > WIDE - 1 ? WIDE - 1 : at;
		light->column[place] = (short)((int)at < WIDE - 1 ? (int)at : WIDE - 2);
		light->column_right[place] = (unsigned char)((at - (float)light->column[place]) * 8.0f + 0.5f);
	}
	return 0;
}

static void *lines(size_t bytes)
{
	void *memory = memalign(LINE, bytes);

	return memory ? memset(memory, 0, bytes) : NULL;
}

int loading_light_prepare(const unsigned char *greys, uint32_t *screen, int width, int height, int pitch)
{
	/* (whole tiles are written, 32 texels wide) */
	if (light || !greys || !screen || width < 640 || width > SCREEN_WIDEST || (width & 31) || (height & 1) || height < 480 || height > 1088)
		return -1;
	light = lines(sizeof(*light));
	if (!light)
		return -1;
	light->pictures[0] = lines(PLANES * HIGH * ROW);
	light->pictures[1] = lines(PLANES * HIGH * ROW);
	light->greys = lines(HIGH * ROW);
	if (!light->pictures[0] || !light->pictures[1] || !light->greys || screen_prepare(screen, width, height, pitch) != 0)
	{
		loading_light_free();
		return -1;
	}
	trail_prepare();
	greys_prepare(greys);
	mask_prepare();
	return 0;
}

void loading_light_free(void)
{
	if (!light)
		return;
	free(light->pictures[0]);
	free(light->pictures[1]);
	free(light->greys);
	free(light->row_above);
	free(light->row_below);
	free(light->column);
	free(light->column_right);
	free(light);
	light = NULL;
}

/* ---------- a picture */

/* sixteen bytes as floats */
static inline void floats_of(bytes16 bytes, floats4 to[4])
{
	const halves8 left = (halves8)vec_mergeh(no_bytes, bytes), right = (halves8)vec_mergel(no_bytes, bytes);

	to[0] = vec_ctf((words4)vec_mergeh((halves8)no_bytes, left), 0);
	to[1] = vec_ctf((words4)vec_mergel((halves8)no_bytes, left), 0);
	to[2] = vec_ctf((words4)vec_mergeh((halves8)no_bytes, right), 0);
	to[3] = vec_ctf((words4)vec_mergel((halves8)no_bytes, right), 0);
}

/* a row of the last picture, softened across */
static void row_soften(const unsigned char *row, floats4 *to)
{
	const floats4 none = all(0.0f);
	int block, k, lane;

	for (block = 0; block < BLOCKS; block++, to += 4)
	{
		const unsigned char *at = row + light->from[block];
		const bytes16 turn = vec_lvsl(0, at), middle = vec_ld(16, at);
		const bytes16 first = vec_perm(vec_ld(0, at), middle, turn), second = vec_perm(middle, vec_ld(32, at), turn);
		floats4 sum[4] = { none, none, none, none };

		for (k = 0; k < 3; k++)
		{
			const floats4 *weights = light->across[block][k];
			floats4 texels[4];

			floats_of(vec_perm(first, second, light->places[block][k]), texels);
			for (lane = 0; lane < 4; lane++)
				sum[lane] = vec_madd(texels[lane], weights[lane], sum[lane]);
		}
		for (lane = 0; lane < 4; lane++)
			to[lane] = sum[lane];
	}
}

/* the mask across, where it is now */
static void mask_place(float progress)
{
	float *to = (float *)light->mask_now;
	const float left = progress * 768.0f - 128.0f;
	int x;

	for (x = 0; x < WIDE; x++)
	{
		const float at = (float)x - left;       /* (texel u of the mask has its middle at u + 0.5, as the picture's) */

		if (at <= 0.0f || at >= MASK_WIDE - 1)
			to[x] = 0.0f;
		else
		{
			const int first = (int)at;

			to[x] = light->mask_across[first] + (light->mask_across[first + 1] - light->mask_across[first]) * (at - (float)first);
		}
	}
}

/* a row's lines asked for, before they are looked at; and taken, before all of them are written */
static inline void row_ask(const unsigned char *row)
{
	int at;

	for (at = 0; at < WIDE; at += LINE)
		__asm__ volatile("dcbt 0,%0" : : "r"(row + at));
}
static inline void row_take(unsigned char *row)
{
	int at;

	for (at = 0; at < ROW; at += LINE)
		__asm__ volatile("dcbz 0,%0" : : "r"(row + at) : "memory");
}

/* what a picture's rows have in common */
struct sums
{
	float stays, colour;             /* what stays of the last picture; the light's colour, for a mask of 0 to 255 */
	floats4 edge;                    /* and where the mask is 5 */
};

/* one row of one plane of the next picture */
static void row_make(int plane, int y, const struct sums *sums)
{
	static const float shares[PLANES] = { 1.0f, 0.5f, 0.25f };
	const unsigned char *last = light->pictures[light->last] + plane * HIGH * ROW, *greys = light->greys + y * ROW;
	unsigned char *to = light->pictures[!light->last] + (plane * HIGH + y) * ROW;
	const floats4 none = all(0.0f), half = all(0.5f), part = all(shares[plane]), mask = all(light->mask_down[y] * sums->colour), edge = sums->edge;
	const floats4 down[3] = { all(light->down[y][0] * sums->stays), all(light->down[y][1] * sums->stays), all(light->down[y][2] * sums->stays) };
	const floats4 *rows[3];
	int x, k;

	for (k = 0; k < 3; k++)
	{
		const int row = light->above[y] + k, kept = row % 3;

		if (light->soft_row[plane][kept] != row)
		{
			if (row + 2 < HIGH)
				row_ask(last + (row + 2) * ROW);
			row_soften(last + row * ROW, light->soft[plane][kept]);
			light->soft_row[plane][kept] = row;
		}
		rows[k] = light->soft[plane][kept];
	}
	row_take(to);
	for (x = 0; x < WIDE / 4; x += 4, to += 16, greys += 16)
	{
		floats4 lit[4], sum[4];
		int lane;

		floats_of(vec_ld(0, greys), lit);
		for (lane = 0; lane < 4; lane++)
			sum[lane] = vec_madd(rows[0][x + lane], down[0], none);
		for (lane = 0; lane < 4; lane++)
			lit[lane] = vec_madd(lit[lane], vec_madd(light->mask_now[x + lane], mask, edge), none);
		for (lane = 0; lane < 4; lane++)
			sum[lane] = vec_madd(rows[1][x + lane], down[1], sum[lane]);
		for (lane = 0; lane < 4; lane++)
			sum[lane] = vec_madd(rows[2][x + lane], down[2], sum[lane]);
		/* (rounded twice, once for each of the two draws) */
		for (lane = 0; lane < 4; lane++)
			sum[lane] = vec_madd(lit[lane], part, vec_add(vec_round(sum[lane]), half));
		vec_st(vec_packs(vec_packs(vec_ctu(sum[0], 0), vec_ctu(sum[1], 0)), vec_packs(vec_ctu(sum[2], 0), vec_ctu(sum[3], 0))), 0, to);
	}
}

/* ---------- to the screen */

/* `below` eighths of b, the rest of a, by the rounded averages the vector unit has */
static inline bytes16 mix(bytes16 a, bytes16 b, int below)
{
	const bytes16 middle = vec_avg(a, b);

	switch (below)
	{
	case 0: return a;
	case 1: return vec_avg(a, vec_avg(a, middle));
	case 2: case 3: return vec_avg(a, middle);
	case 5: case 6: return vec_avg(b, middle);
	case 7: return vec_avg(b, vec_avg(b, middle));
	case 8: return b;
	default: return middle;
	}
}

/* one row of the screen, its three planes */
static void screen_row(int y, bytes16 to[PLANES][SCREEN_WIDEST / 16 + 2])
{
	const unsigned char *picture = light->pictures[!light->last];
	const int above = light->row_above[y], below = light->row_below[y];
	int plane, block, x;

	for (plane = 0; plane < PLANES; plane++)
	{
		const unsigned char *a = picture + (plane * HIGH + above) * ROW;
		bytes16 *mixed = light->mixed[plane] + 1;

		for (block = 0; block < BLOCKS; block++)
			mixed[block] = mix(vec_ld(block * 16, a), vec_ld(block * 16, a + ROW), below);
		if (light->width == WIDE)
		{
			memcpy(to[plane], mixed, WIDE);
			continue;
		}
		/* (past its ends the row goes on as its last texels) */
		mixed[-1] = vec_splat(mixed[0], 0);
		mixed[BLOCKS] = vec_splat(mixed[BLOCKS - 1], 15);
		if (light->width == 2 * WIDE)
			for (block = 0; block < BLOCKS; block++)
			{
				const bytes16 here = mixed[block], left = vec_sld(mixed[block - 1], here, 15), right = vec_sld(here, mixed[block + 1], 1);
				const bytes16 first = vec_avg(vec_avg(left, here), here), second = vec_avg(vec_avg(right, here), here);

				to[plane][block * 2] = vec_mergeh(first, second);
				to[plane][block * 2 + 1] = vec_mergel(first, second);
			}
		else
		{
			const unsigned char *from = (const unsigned char *)mixed;
			unsigned char *out = (unsigned char *)to[plane];

			for (x = 0; x < light->width; x++)
				out[x] = (unsigned char)((from[light->column[x]] * (8 - light->column_right[x]) +
					from[light->column[x] + 1] * light->column_right[x] + 4) >> 3);
		}
	}
}

/* two halves of vectors, one byte or two of each in turn: the instructions themselves, since the compiler made other shuffles of
several together, each with a pattern read from memory (361 instructions a tile, where 80 do) */
#define IN_TURN(name, instruction) \
static inline bytes16 name(bytes16 a, bytes16 b) \
{ \
	bytes16 both; \
\
	__asm__(instruction " %0,%1,%2" : "=v"(both) : "v"(a), "v"(b)); \
	return both; \
}
IN_TURN(bytes_left, "vmrghb")
IN_TURN(bytes_right, "vmrglb")
IN_TURN(pairs_left, "vmrghh")
IN_TURN(pairs_right, "vmrglh")

/* two rows, the even one first, into the screen's tiles: 32 texels across of both are 256 bytes together, whole lines of the
cache, which are taken without reading them from memory and sent on their way there */
static void rows_write(int y)
{
	const int turned = y & 8 ? 128 : 0;
	unsigned char *at = (unsigned char *)(light->screen + (size_t)(y >> 5) * (size_t)light->pitch * 32u) + ((y >> 1) & 15) * 256;
	int tile, row, half;

	for (tile = 0; tile < light->width / 32; tile++, at += 4096)
	{
		__asm__ volatile("dcbz 0,%0" : : "r"(at) : "memory");
		__asm__ volatile("dcbz 0,%0" : : "r"(at + LINE) : "memory");
		for (half = 0; half < 2; half++)
			for (row = 0; row < 2; row++)
			{
				/* (a texel is blue, green, red and a byte of nothing) */
				const bytes16 blue = light->line[row][0][tile * 2 + half], green = light->line[row][1][tile * 2 + half],
					red = light->line[row][2][tile * 2 + half];
				const bytes16 bg_left = bytes_left(blue, green), bg_right = bytes_right(blue, green);
				const bytes16 r_left = bytes_left(red, no_bytes), r_right = bytes_right(red, no_bytes);
				unsigned char *to = at + ((half * 128 + row * 16) ^ turned);

				vec_st(pairs_left(bg_left, r_left), 0, to);
				vec_st(pairs_right(bg_left, r_left), 32, to);
				vec_st(pairs_left(bg_right, r_right), 64, to);
				vec_st(pairs_right(bg_right, r_right), 96, to);
			}
		__asm__ volatile("dcbst 0,%0" : : "r"(at) : "memory");
		__asm__ volatile("dcbst 0,%0" : : "r"(at + LINE) : "memory");
	}
}

/* the screen's rows from y on that `made` rows of the next picture are enough for; where it got to */
static int rows_show(int y, int made)
{
	for (; y < light->height && light->row_above[y + 1] + 1 < made; y += 2)
	{
		screen_row(y, light->line[0]);
		screen_row(y + 1, light->line[1]);
		rows_write(y);
	}
	return y;
}

void loading_light_picture(float progress, float stays)
{
	const float across = progress < 0.0f ? 0.0f : progress > 1.0f ? 1.0f : progress, colour = powf(sinf(across * 3.14159f), 0.9f) / 255.0f;
	const struct sums sums = { stays, colour, all(5.0f * colour) };
	int plane, y, band, shown = 0;

	mask_place(progress);
	memset(light->soft_row, -1, sizeof(light->soft_row));
	for (band = 0; band < HIGH; band += BAND)
	{
		for (plane = 0; plane < PLANES; plane++)
			for (y = band; y < band + BAND; y++)
			{
				if (!plane && y + 2 < HIGH)
					row_ask(light->greys + (y + 2) * ROW);
				row_make(plane, y, &sums);
			}
		shown = rows_show(shown, band + BAND);
	}
	__asm__ volatile("sync");
	light->last = !light->last;
}
