/* overlay_graph.h: the performance overlay (2026-12-21: "show FPS and thread usage as a nice graph overlay in the
bottom left corner ... back button would show that overlay", and the same day, of its first form: "revise overlay to be
cleaner and better. less confusing"; 2026-12-22: "make the fps overlay "responsive"", and "matching the transparency level of
the radar": of twenty mockups, he picked number 5). On a panel of the radar's own glass, three rows,
each with its name at the left and its graph at the right:

    60     the frames a second over the last 14 seconds: the line at the top is 60, the one at the foot 0
    FPS
    CPU    how busy each of the six hardware threads is, a bar each: a whole bar is all of its time. The processor has three cores of
           two threads: a core's two bars stand close together and the next core apart, here as on the small panel
           (2026-12-24: "make it more clear the xbox has three cores", "Yes, both, so the counter matches everywhere")
    GPU    the same of the GPU

One rule for the colours: blue is well, orange is at its limit (under 55 frames a second; a thread or the GPU busy 95 % of
the time or more). (The first form had each picture's time and each thread's past in graphs of their own, with a number
under each thread: too much to read at a glance.)

On the menus they stand on a small panel of their own at the lower left, side by side, and on the same one in a film's lower black bar
(2026-12-24: "to more closely look like the one in-game ... make it more clear the xbox has three cores (maybe space the bars
apart) and put the two lines for each hyperthread close to each other"; of twenty looks, build/direct_opence/build/counter_strip:
"i like 20"; and "apply small FPS thing to cut scenes, if toggled, too"): the threads and the GPU are standing bars there, a core's two
close together and the next core apart. Where all of them are, and when, is overlay_place.h's.

This file keeps the numbers and draws the picture, with the system layer's shapes and letters (xbox360/overlay/sys_draw.h), in
its units: the screen is 540 high, 960 wide (720 on a 4:3 one). xgpu_overlay.inl measures and gives the picture to the GPU.
Plain C, so that a test on a PC can draw it, too. */
#ifndef OVERLAY_GRAPH_H
#define OVERLAY_GRAPH_H

#include <stdint.h>
#include <string.h>

#include "overlay_place.h"
#include "sys_draw.h"
#include "sys_font.h"

#define OG_THREADS 6u
#define OG_BARS (OG_THREADS + 1u)    /* the threads, then the GPU */
#define OG_RATES 56u                 /* the frames a second kept, one a quarter of a second */
#define OG_SAMPLES_A_SECOND 4u
#define OG_REFRESH 60u
#define OG_SLOW 55u                  /* under this many frames a second: orange */
#define OG_FULL 95u                  /* from this many percent on: orange */
#define OG_VERTICES 2600             /* the picture's room */

struct og_state
{
	uint8_t rates[OG_RATES];             /* `next` is the oldest */
	uint8_t busy[OG_BARS];               /* percent */
	unsigned int next, samples;
	unsigned int rate;                   /* the number: over the last whole second */
	/* pictures shown and the time they stayed on the screen, in microseconds: since the last sample; in this second */
	unsigned int pictures, microseconds, second_pictures, second_microseconds;
	const char *note;                    /* words over the panel, or NULL: a test run that is slow on purpose says so */
};

/* the panel's rows, in units from its left side and its top (its own place and size: overlay_place.h) */
#define OG_NAMES 8.5f
#define OG_GRAPHS 43.0f
#define OG_GRAPHS_WIDE 100.0f
#define OG_RATES_TOP 9.0f
#define OG_RATES_HIGH 27.0f
#define OG_THREADS_TOP 44.25f
#define OG_THREAD_HIGH 3.0f
#define OG_THREAD_GAP 0.75f             /* between a core's two, */
#define OG_CORE_STEP 9.75f              /* and from one core to the next */
#define OG_GPU_TOP 77.25f
#define OG_GPU_HIGH 6.75f
#define OG_NOTE_HIGH 20.0f              /* the note's own piece, just over the panel */
/* the small panel: how far from the screen's side, and what is on it from its left side and its top (its height and its place: overlay_place.h).
   What is on the menus begins 64 of the game's 640 columns from the side, and so does the panel */
#define OG_SMALL_MARGIN (64.0f / 640.0f)
#define OG_SMALL_WIDE 315.0f
#define OG_SMALL_CENTRE 16.125f         /* the middle of all that is on it */
#define OG_SMALL_NUMBER 19.5f           /* the number's size, its name's under it, and from the one's line to the other's */
#define OG_SMALL_FPS 9.75f
#define OG_SMALL_FPS_STEP 10.125f
#define OG_SMALL_TEXT 9.0f
#define OG_SMALL_RATES 43.5f
#define OG_SMALL_RATES_WIDE 72.0f
#define OG_SMALL_BARS_TOP 4.5f          /* the line of the frames and all the bars: as high as each other */
#define OG_SMALL_BARS_HIGH 23.25f
#define OG_SMALL_CPU 133.5f
#define OG_SMALL_CORES 168.0f           /* the first core's bars; from one core to the next; a bar's width, and between a core's two */
#define OG_SMALL_CORE_STEP 28.5f
#define OG_SMALL_THREAD_WIDE 7.5f
#define OG_SMALL_THREAD_GAP 1.5f
#define OG_SMALL_GPU 259.5f
#define OG_SMALL_GPU_BAR 289.5f
#define OG_SMALL_GPU_WIDE 16.5f

/* a picture went, after this long on the screen */
static inline void og_picture(struct og_state *s, uint32_t microseconds)
{
	s->pictures++;
	s->microseconds += microseconds;
}

/* frames a second from pictures and the time they were shown: whole pictures over their own time, so a steady 60 is 60
   whenever it is asked for */
static inline unsigned int og_rate(unsigned int pictures, unsigned int microseconds)
{
	const unsigned int rate = microseconds ? (unsigned int)(((uint64_t)pictures * 1000000u + microseconds / 2u) / microseconds) : 0u;

	return rate > OG_REFRESH ? OG_REFRESH : rate;
}

/* a quarter of a second went: how busy each thread and the GPU was in it, in percent */
static inline void og_sample(struct og_state *s, const uint8_t percent[OG_BARS])
{
	unsigned int bar;

	s->rates[s->next] = (uint8_t)og_rate(s->pictures, s->microseconds);
	s->next = (s->next + 1u) % OG_RATES;
	s->second_pictures += s->pictures;
	s->second_microseconds += s->microseconds;
	s->pictures = s->microseconds = 0;
	s->samples++;
	/* (the first second's number is of as much of it as there is) */
	if (s->samples < OG_SAMPLES_A_SECOND || s->samples % OG_SAMPLES_A_SECOND == 0)
		s->rate = og_rate(s->second_pictures, s->second_microseconds);
	if (s->samples % OG_SAMPLES_A_SECOND == 0)
		s->second_pictures = s->second_microseconds = 0;
	/* (halfway to the new share each time, so that a bar is calm enough to read) */
	for (bar = 0; bar < OG_BARS; bar++)
	{
		const unsigned int now = percent[bar] > 100u ? 100u : percent[bar];

		s->busy[bar] = (uint8_t)(s->samples == 1u ? now : (s->busy[bar] + now + (now > s->busy[bar])) / 2u);
	}
}

/* a busy share in percent, from the ticks a thread only waited of a stretch of time */
static inline uint8_t og_busy(uint64_t napped, uint64_t stretch)
{
	return (uint8_t)(!stretch || napped >= stretch ? 0u : 100u - (unsigned int)(napped * 100u / stretch));
}

/* the GPU's, from how far its own counter of the clocks in which it works went in a stretch of the processor's time: 498.75 MHz, ten clocks to a
   tick. -1: farther than there were clocks (a read that came back wrong, or the counter was set back) */
static inline int og_chip_busy(uint32_t clocks, uint64_t stretch)
{
	const uint64_t all = stretch * 10u;

	if (!stretch || clocks > all + all / 50u)
		return -1;
	return clocks >= all ? 100 : (int)((uint64_t)clocks * 100u / all);
}

/* ---------- the picture */

static inline struct sys_rgba og_well(float alpha) { return sys_rgb(0x75BAFFu, alpha); }   /* (the HUD's blue) */
static inline struct sys_rgba og_limit(float alpha) { return sys_rgb(0xFF9D3Cu, alpha); }

/* The panel's glass is the radar's: the radar's disc lets 85 % of the picture through, whatever that is, and adds 5, 20 and 40 of
   255 of red, green and blue: 15 % of a clear blue. (Measured in 3,390 of the console's own pictures, from black to snow.) What stands on it is solid, as the
   radar's dots are, and has a soft dark edge: snow would swallow it otherwise */
static inline struct sys_rgba og_glass(void) { return sys_rgb(0x2382FFu, 0.154f); }
static inline struct sys_rgba og_dark(float alpha) { return sys_rgb(0x04101Fu, alpha); }
#define OG_EDGE 0.46f                   /* how dark that edge is */
#define OG_EDGE_SHARP 1.25f             /* and how soft round a letter: sys_vertex's sharp, which is 4 to 10 for the letters themselves */
#define OG_HAIR 0.75f                   /* a hairline: one of the screen's 720 lines */
static inline struct sys_rgba og_mark(void) { return sys_rgb(0xD6E8FFu, 0.42f); }   /* the one where a full bar ends */

static inline void og_box(struct sys_list *list, float left, float top, float wide, float high, struct sys_rgba colour)
{
	sys_rect(list, left, top, wide, high, colour, colour);
}

/* the nearest whole lines of the screen, one at least: so the six bars, and the gaps between them, are all alike in a smaller
   panel too */
static inline float og_whole(const struct sys_list *list, float units)
{
	const float lines = (float)(int)(units * list->pixels_per_unit + 0.5f);

	return (lines < 1.0f ? 1.0f : lines) / list->pixels_per_unit;
}

/* letters on the glass, with their soft dark edge */
static void og_words(struct sys_list *list, const char *line, float left, float base, float size, struct sys_rgba colour)
{
	int at = list->count;

	sys_text(list, line, left, base, size, 0.0f, og_dark(OG_EDGE));
	for (; at < list->count; at++)
		list->vertices[at].sharp = OG_EDGE_SHARP;
	sys_text(list, line, left, base, size, 0.0f, colour);
}

/* the frames a second so far: a line with its area under it, the newest at the right end */
static void og_draw_rates(struct sys_list *list, const struct og_state *s, float left, float top, float wide, float high)
{
	const unsigned int count = s->samples < OG_RATES ? s->samples : OG_RATES;
	const float step = wide / (float)(OG_RATES - 1u), foot = top + high, area = 0.07f, thick = 1.8f;
	float x[OG_RATES], y[OG_RATES];
	unsigned char slow[OG_RATES];
	unsigned int index;

	og_box(list, left, top, wide, 0.75f, sys_rgb(0xFFFFFFu, 0.28f));
	og_box(list, left, foot - 0.75f, wide, 0.75f, sys_rgb(0xFFFFFFu, 0.28f));
	for (index = 0; index < count; index++)
	{
		const unsigned int rate = s->rates[(s->next + OG_RATES - count + index) % OG_RATES];

		x[index] = left + step * (float)(OG_RATES - count + index);
		y[index] = foot - high * (float)rate / (float)OG_REFRESH;
		slow[index] = rate < OG_SLOW;
	}
	for (index = 0; index + 1u < count; index++)
	{
		const float across[4] = { x[index], x[index + 1u], x[index + 1u], x[index] };
		const float down[4] = { y[index], y[index + 1u], foot, foot };
		const struct sys_rgba shade = slow[index] || slow[index + 1u] ? og_limit(area) : og_well(area);
		const struct sys_rgba shades[4] = { shade, shade, shade, shade };

		sys_quad(list, across, down, shades);
	}
	if (count > 1u)
		sys_stroke(list, x, y, (int)count, 0, thick + 0.6f, 0.0f, 3.0f, og_dark(OG_EDGE));
	for (index = 0; index + 1u < count; index++)
		sys_stroke(list, x + index, y + index, 2, 0, thick, 0.0f, 0.6f, slow[index] || slow[index + 1u] ? og_limit(1.0f) : og_well(1.0f));
}

/* how much of its time is taken: a whole bar is all of it. (Its empty part is dark: a pale one is not seen on snow) */
static void og_draw_bar(struct sys_list *list, float left, float top, float wide, float high, unsigned int percent)
{
	const int full = percent >= OG_FULL;

	og_box(list, left, top, wide, high, full ? og_limit(0.24f) : og_dark(0.22f));
	if (percent)
		og_box(list, left, top, wide * (float)percent * 0.01f, high, full ? og_limit(1.0f) : og_well(1.0f));
}

/* the three cores one under the other: hardware threads 0 and 1 are the first, 2 and 3 the second, 4 and 5 the third. In whole lines, so that the bars,
   and the gaps, are alike in a smaller panel and on every screen. A hairline at each core's end, where full ones do */
static void og_draw_cores(struct sys_list *list, const struct og_state *s, float left, float top, float wide, float high, float gap, float step)
{
	unsigned int core;

	high = og_whole(list, high), gap = og_whole(list, gap), step = og_whole(list, step);
	for (core = 0; core < OG_THREADS / 2u; core++, top += step)
	{
		og_draw_bar(list, left, top, wide, high, s->busy[core * 2u]);
		og_draw_bar(list, left, top + high + gap, wide, high, s->busy[core * 2u + 1u]);
		og_box(list, left + wide - OG_HAIR, top, OG_HAIR, high * 2.0f + gap, og_mark());
	}
}

/* the frames a second, standing on base (each digit in a place of its own, so that the number stands still) */
static void og_draw_number(struct sys_list *list, const struct og_state *s, float left, float base, float size)
{
	const struct sys_rgba colour = s->rate < OG_SLOW ? og_limit(1.0f) : sys_rgb(0xFFFFFFu, 1.0f);
	const float digit = sys_text_width("0", size, 0.0f);
	char text[2] = { 0, 0 };
	unsigned int place;

	for (place = 0; place < 2u; place++)
	{
		const unsigned int figure = place ? s->rate % 10u : s->rate / 10u;
		float at;

		if (!s->samples || (!place && !figure))
			continue;
		text[0] = (char)('0' + figure);
		at = left + digit * (float)place + (digit - sys_text_width(text, size, 0.0f)) * 0.5f;
		og_words(list, text, at, base, size, colour);
	}
}

/* words over the panel, whose top is `under`; k: the size, 1 as beside one player's radar */
static void og_draw_note(struct sys_list *list, const char *note, float left, float under, float k)
{
	const float names = 11.0f * k, wide = OG_WIDE * k, high = OG_NOTE_HIGH * k;

	sys_rounded(list, left, under - high - 3.0f * k, wide, high, 7.0f * k, og_limit(0.92f), og_limit(0.92f));
	sys_text(list, note, left + (wide - sys_text_width(note, names, 0.0f)) * 0.5f, under - 8.5f * k, names, 0.0f, sys_rgb(0x07101Cu, 1.0f));
}

/* the panel; k: its size */
static void og_draw_panel(struct sys_list *list, const struct og_state *s, float left, float top, float k)
{
	const struct sys_rgba white = sys_rgb(0xFFFFFFu, 0.90f);
	const float names = 11.0f * k, text = left + OG_NAMES * k, graphs = left + OG_GRAPHS * k, wide = OG_GRAPHS_WIDE * k;
	const float gpu = og_whole(list, top + OG_GPU_TOP * k), gpu_high = og_whole(list, OG_GPU_HIGH * k);

	sys_rounded(list, left, top, OG_WIDE * k, OG_HIGH * k, 6.0f * k, og_glass(), og_glass());
	if (s->note)
		og_draw_note(list, s->note, left, top, k);
	og_draw_number(list, s, text, top + 25.5f * k, 23.0f * k);
	og_words(list, "FPS", text, top + 37.5f * k, names, white);
	og_draw_rates(list, s, graphs, top + OG_RATES_TOP * k, wide, OG_RATES_HIGH * k);
	og_words(list, "CPU", text, top + 61.5f * k, names, white);
	og_draw_cores(list, s, graphs, og_whole(list, top + OG_THREADS_TOP * k), wide, OG_THREAD_HIGH * k, OG_THREAD_GAP * k, OG_CORE_STEP * k);
	og_words(list, "GPU", text, top + 84.5f * k, names, white);
	og_draw_bar(list, graphs, gpu, wide, gpu_high, s->busy[OG_THREADS]);
	if (s->busy[OG_THREADS] < 99u)   /* (a full one ends where the hairline would be) */
		og_box(list, graphs + wide - OG_HAIR, gpu, OG_HAIR, gpu_high, og_mark());
}

/* ---------- the small panel, on the menus and in a film */

/* What is under its glass. On the dark menus this is not seen: there the panel is the radar's glass. But the planet, the nebula and the ring in the
   sun drift by behind it, and the settings' pages of a paused game lie over the game's own picture, where the bars' empty parts and the grey letters
   were lost. As strong as the band that lay there until 2026-12-24 */
static inline struct sys_rgba og_under_glass(void) { return sys_rgb(0x000000u, 0.62f); }

/* how much of its time is taken, standing: filled from the foot up in whole lines, one at least if it does anything at all. (Its empty part is pale:
   the ground is always dark here) */
static void og_draw_standing(struct sys_list *list, float left, float top, float wide, float high, unsigned int percent)
{
	const int full = percent >= OG_FULL;
	const float lines = percent ? og_whole(list, high * (float)percent * 0.01f) : 0.0f;

	og_box(list, left, top, wide, high, full ? og_limit(0.24f) : og_well(0.20f));
	og_box(list, left, top + high - lines, wide, lines, full ? og_limit(1.0f) : og_well(1.0f));
}

/* the three cores side by side, their bars standing: one hairline over a core's two, where full ones end. (Places and widths in whole columns, so that
   the six and the gaps between them are alike) */
static void og_draw_cores_standing(struct sys_list *list, const struct og_state *s, float left, float top, float high)
{
	const float wide = og_whole(list, OG_SMALL_THREAD_WIDE), gap = og_whole(list, OG_SMALL_THREAD_GAP), step = og_whole(list, OG_SMALL_CORE_STEP);
	unsigned int core;

	for (core = 0; core < OG_THREADS / 2u; core++, left += step)
	{
		og_draw_standing(list, left, top, wide, high, s->busy[core * 2u]);
		og_draw_standing(list, left + wide + gap, top, wide, high, s->busy[core * 2u + 1u]);
		og_box(list, left, top, wide * 2.0f + gap, og_whole(list, OG_HAIR), og_mark());
	}
}

static void og_draw_small(struct sys_list *list, const struct og_state *s, float at)
{
	const struct sys_rgba white = sys_rgb(0xFFFFFFu, 0.90f);
	const float capital = (float)sys_font()->capital / (float)sys_font()->em, names = 11.0f;
	const float left = og_whole(list, list->width * OG_SMALL_MARGIN), top = og_whole(list, at - OG_SMALL_HIGH * 0.5f);
	const float middle = top + OG_SMALL_CENTRE, base = middle + names * capital * 0.5f;
	const float over = middle + (OG_SMALL_NUMBER * capital - OG_SMALL_FPS_STEP) * 0.5f;     /* (the number and its name, in the middle together) */
	const float bars = og_whole(list, top + OG_SMALL_BARS_TOP), high = og_whole(list, OG_SMALL_BARS_HIGH), gpu = og_whole(list, left + OG_SMALL_GPU_BAR);

	sys_rounded(list, left, top, OG_SMALL_WIDE, OG_SMALL_HIGH, 6.0f, og_under_glass(), og_under_glass());
	sys_rounded(list, left, top, OG_SMALL_WIDE, OG_SMALL_HIGH, 6.0f, og_glass(), og_glass());
	if (s->note)
		og_draw_note(list, s->note, left, og_least(top, OG_BAND_TOP), 1.0f);
	og_draw_number(list, s, left + OG_SMALL_TEXT, over, OG_SMALL_NUMBER);
	og_words(list, "FPS", left + OG_SMALL_TEXT, over + OG_SMALL_FPS_STEP, OG_SMALL_FPS, white);
	og_draw_rates(list, s, left + OG_SMALL_RATES, bars, OG_SMALL_RATES_WIDE, high);
	og_words(list, "CPU", left + OG_SMALL_CPU, base, names, white);
	og_draw_cores_standing(list, s, og_whole(list, left + OG_SMALL_CORES), bars, high);
	og_words(list, "GPU", left + OG_SMALL_GPU, base, names, white);
	og_draw_standing(list, gpu, bars, og_whole(list, OG_SMALL_GPU_WIDE), high, s->busy[OG_THREADS]);
	if (s->busy[OG_THREADS] < OG_FULL)
		og_box(list, gpu, bars, og_whole(list, OG_SMALL_GPU_WIDE), og_whole(list, OG_HAIR), og_mark());
}

/* what a picture of the overlay was made as: made again when any of it changes (and with every new sample). The panel's left
   side is not among it: the picture is moved as it is (og_shift), its opacity laid over it */
struct og_look
{
	enum og_form form;
	float middle, scale, light;
};
static inline struct og_look og_look_of(const struct og_place *p)
{
	const int panel = p->form == OG_PANEL;
	const struct og_look look = { p->form, panel ? p->middle : og_small_middle(p), panel ? p->scale : 1.0f, p->light };

	return look;
}
static inline int og_look_same(const struct og_look *a, const struct og_look *b)
{
	return a->form == b->form && a->middle == b->middle && a->scale == b->scale && a->light == b->light;
}

/* the panel's picture is made with its left side here, and moved by so much of the screen's width (-1 to 1 across) to where
   it is now */
#define OG_MADE_LEFT 0.0f
static inline float og_shift(const struct og_place *p, float wide)
{
	return p->form == OG_PANEL ? (p->left - OG_MADE_LEFT) * 2.0f / wide : 0.0f;
}

static void og_draw(struct sys_list *list, const struct og_state *s, const struct og_look *look)
{
	int index;

	if (look->form == OG_PANEL)
		og_draw_panel(list, s, OG_MADE_LEFT, look->middle - OG_HIGH * 0.5f * look->scale, look->scale);
	else if (look->form != OG_NONE)
		og_draw_small(list, s, look->middle);
	/* a menu over the game dims it, and this with it: the colours, not how much they cover */
	if (look->light < 1.0f)
		for (index = 0; index < list->count; index++)
		{
			struct sys_rgba *colour = &list->vertices[index].colour;

			colour->r *= look->light;
			colour->g *= look->light;
			colour->b *= look->light;
		}
}

#endif
