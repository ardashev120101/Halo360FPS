/* overlay_ping.h: how the performance overlay's panel is uncovered beside the radar (2026-12-23, of six mockups: "I like
ping"; the clip he saw: build/direct_opence/build/counter_anim/clips/1_ping.mp4). A ping leaves the radar's rim, runs
to the right and leaves the panel behind it, its light on the panel's glass; put away, it runs back and takes the panel with it. When
and how far: overlay_place.h (p->ping, p->hidden).

It is drawn by two pixel programs, in ping/: ping_picture.frag draws the panel's own triangles, as much of them as is uncovered;
ping_light.frag the light, on one rectangle (og_ping_sheet). What they measure by is worked out here once a picture (og_ping_of), so
the ping costs the processor two draws a picture for half a second, and nothing is made anew. xgpu_overlay.inl gives them to the GPU.
Plain C. */
#ifndef OVERLAY_PING_H
#define OVERLAY_PING_H

#include <math.h>
#include "overlay_place.h"
#include "sys_draw.h"

/* a point: a line of a screen 720 high, beside one player's radar; beside a smaller one all of it is as much smaller */
#define OG_POINTS (720.0f / OG_SCREEN_HIGH)
#define OG_PING_RIM 0.97f     /* where the front begins, the radar's rim is 1, */
#define OG_PING_FAR 4.15f     /* and ends: past the panel's farthest corner */
#define OG_PING_LIT 0.42f     /* the light on the glass, at the front */
#define OG_PING_TAIL 122.0f   /* units to the right of the panel that the light is drawn on: as far as its glow is seen, which trails on that
                                 side on the way back (at most a five hundredth of the light is left beyond) */

/* the pixel programs' constants 0 to 3 (ping/ping_picture.frag, ping_light.frag: ping_constants), in clip space and in points */
struct og_ping
{
	float radar[4];     /* its middle, and 1 / its half width and height */
	float front[4];     /* points in one of clip space, across and down; how far out the front is; 1: it runs away from the radar, -1: back */
	float light[4];     /* the line's strength; the light's on the glass; the game's own light, which a menu dims; - */
	float panel[4];     /* the panel's sides, in points from the radar's middle */
};

static inline float og_ping_smooth(float v)
{
	v = og_most(0.0f, og_least(1.0f, v));
	return v * v * (3.0f - 2.0f * v);
}

/* the radar's middle, in units, from where the panel is */
static inline float og_ping_across(const struct og_place *p) { return p->left - OG_BESIDE * p->scale - p->across; }
static inline float og_ping_down(const struct og_place *p) { return p->middle + OG_RAISED * p->scale; }

/* wide: the screen's width in units */
static inline void og_ping_of(struct og_ping *ping, const struct og_place *p, float wide)
{
	const float a = wide * 0.5f, b = OG_SCREEN_HIGH * 0.5f, points = OG_POINTS / p->scale;
	const float x = og_ping_across(p), y = og_ping_down(p), run = p->hidden ? 1.0f - p->ping : p->ping;

	ping->radar[0] = x / a - 1.0f;
	ping->radar[1] = 1.0f - y / b;
	ping->radar[2] = a / p->across;
	ping->radar[3] = b / (OG_SENSOR_HIGH * OG_SCREEN_HIGH * p->scale);
	ping->front[0] = a * points;
	ping->front[1] = -b * points;
	/* (fast at first, settling at the end; back slow at first) */
	ping->front[2] = OG_PING_FAR - (OG_PING_FAR - OG_PING_RIM) * (p->hidden ? powf(run, 1.5f) : powf(1.0f - run, 1.6f));
	ping->front[3] = p->hidden ? -1.0f : 1.0f;
	ping->light[0] = p->hidden ? og_ping_smooth(run / 0.14f) * (1.0f - og_ping_smooth((run - 0.74f) / 0.19f)) :
		og_ping_smooth(run / 0.10f) * (1.0f - og_ping_smooth((run - 0.70f) / 0.28f));
	ping->light[1] = OG_PING_LIT * (1.0f - og_ping_smooth((run - 0.70f) / 0.30f));
	ping->light[2] = p->light;
	ping->light[3] = 0.0f;
	ping->panel[0] = (p->left - x) * points;
	ping->panel[1] = (p->middle - y) * points - OG_HIGH * 0.5f * OG_POINTS;
	ping->panel[2] = ping->panel[0] + OG_WIDE * OG_POINTS;
	ping->panel[3] = ping->panel[1] + OG_HIGH * OG_POINTS;
}

/* the rectangle the light is drawn on, as the panel is made: with the panel's left side at `left`. From the radar's middle to where
   nothing of the ping is seen any more */
static inline void og_ping_sheet(struct sys_list *list, const struct og_place *p, float left)
{
	const struct sys_rgba white = { 1.0f, 1.0f, 1.0f, 1.0f };
	const float k = p->scale, from = left - OG_BESIDE * k - p->across;

	sys_rect(list, from, og_ping_down(p) - 53.0f * k, left + (OG_WIDE + OG_PING_TAIL) * k - from, 106.0f * k, white, white);
}

#endif
