/* overlay_place.h: where on the screen the performance overlay is, and how it gets there (2026-12-22: "make the
fps overlay "responsive""; he approved it. pause screen
should also dim").

With each picture the game says what it shows (struct og_screen: game/source/drawing/screen_notes.h). From that and the
time gone by, this file says what of the overlay is on the screen, where, and how strongly:

    the panel   beside the radar ("aligned to the radar"; in a split screen beside the lowest, as much smaller as that is),
                and exactly as high as it (of twenty mockups he picked that one the same evening).
                Without a radar in the corner, as far from the screen's left as from its bottom. None while the player is dead: with
                the rest of his HUD his radar is gone, and the panel with it, on the same picture (2026-12-23: "when you die
                fps counter (if shown) shouldn't shift left, should disappear, like radar"; until then it went over to the corner)
    the small   a panel of its own on a full page of menus, at the lower left under the page's own footer (he picked it of twenty,
    one         2026-12-24: "i like 20"; until then a band along the whole bottom). And the same in a film, as far from the left, on the
                lower black bar: in its middle, and lower, where it is on the menus, while a chapter title stands there (the same evening:
                "apply small FPS thing to cut scenes, if toggled, too", "not as during play, as during viewing menus"; until then the
                counter's rows lay side by side there, across the whole bar)
    nothing     on a black screen

The small one is there only when the setting's second row is ON; until it is turned on the counter is in play alone
(2026-12-24: "when ON, fps counter as built shows in menus and cutscenes", "otherwise only shown in-game"). The panel does not
ask for it: also behind the pause menu, where the game is still seen, it stays.

Coming from nothing, a new life too, the panel is uncovered beside the radar by a ping that leaves the radar's rim and runs to the
right (2026-12-23, of six mockups: "I like ping"; until then it slid out from behind the radar; overlay_ping.h draws it). It
starts as soon as the pictures come steadily: a new life's first ones can stand still for half a second, and a ping would stand there
with them. When the radar goes or comes back while the player lives and the panel is there, it moves over. There is one of the two at
a time: the one that is there goes before the other comes, and neither ever stands half on a film's black bar: the panel comes back
only when the leaving bar's edge is under it, the film's only when the coming bar covers its place. All of it by the time gone by, not
by pictures: the same at 30 and at 60 a second. (But no picture counts for more than OG_LONGEST: after a standstill things go on from
where they were.)

The setting in the pause menu puts it away and brings it out again, and nothing else does (the same day: "back button should no
longer trigger the FPS counter, it will just be triggered by the settings toggle"). Away is the way in run backwards: beside the radar
the ping runs back to it and takes the panel with it; where it only fades in (in the corner, on the menus, in a film), and on its way
over from the corner, it only fades away. Which of the two is settled when the setting is changed; from then on it only gets less, and
is gone in half a second, whatever the screen does meanwhile. Out again is the way in. Changed on the way, it turns round where it is.
Who plays alone never sees the ping run back: the setting's own page is a full one, with nothing on it or the menus' panel, which fades, and
turned to SHOW the panel comes by its ping as that page goes. The way back is a split screen's, where another player's page leaves the view with
the panel as it is.

Plain C, no state of its own. Places are in the system layer's units: the screen is 540 high
(xbox360/overlay/sys_draw.h). */
#ifndef OVERLAY_PLACE_H
#define OVERLAY_PLACE_H

/* what a picture shows (number for number OpenCE's struct screen_notes) */
struct og_screen
{
	float sensor_x, sensor_y, sensor_wide, sensor_high;   /* the radar's middle and half its size, shares of the screen; no width: none */
	float bars;       /* a film's black bars: 0 out, 1 all the way in */
	float title;      /* 1: a chapter title stands in the lower one, or will in a moment */
	float black;      /* how black the whole picture is made */
	float light;      /* what a menu over it leaves of the game's light (the pause menu a third) */
	float page;       /* 1: a full page of menus */
	float dead;       /* 1: nobody is alive in the view beside whose radar the panel is */
	float menus;      /* how far from the screen's left what is on the menus begins, a share of its width */
};

enum og_form { OG_NONE, OG_PANEL, OG_MENU, OG_FILM };

/* ---------- the places, in units */
#define OG_SCREEN_HIGH 540.0f
#define OG_WIDE 151.5f                  /* the panel, beside one player's radar */
#define OG_HIGH 92.25f                  /* and as high as that: twice 41 of 480 lines */
/* the radar as the game gives it is the circle its blips lie in, middle (89, 403) and 41 to each side of 640 by 480 for one
   player: a line lower than its picture. With these two the panel begins and ends on the picture's own lines */
#define OG_BESIDE 13.0f                 /* from that circle's right side to the panel */
#define OG_RAISED 0.75f                 /* and its middle so far above the circle's */
#define OG_SENSOR_HIGH (41.0f / 480.0f) /* half the height of one player's radar, a share of the screen: what the panel's size goes by */
#define OG_SENSOR_MIDDLE 452.625f       /* and the panel's middle, for a corner before any radar was seen */
#define OG_LEFT 208.0f                  /* where the panel is beside it (and always was, before the game said what is on the screen) */
#define OG_BAND_TOP 499.5f              /* the menus' footer ends here, on line 444 of the game's 480 */
#define OG_BAR_HIGH 67.5f               /* a film's black bar all the way in: an eighth of the screen */
/* the small panel's height and where its middle is: on the menus between their footer and the screen's edge, and there in a film, too, under a
   chapter title (whose letters end over it: 343 Guilty Spark's helmet has some at the left); without one in the middle of the black bar */
#define OG_SMALL_HIGH 31.5f
#define OG_SMALL_LOW ((OG_BAND_TOP + OG_SCREEN_HIGH) * 0.5f)
#define OG_SMALL_MIDDLE (OG_SCREEN_HIGH - OG_BAR_HIGH * 0.5f)
/* and how far from the screen's left, until the game has said where its menus begin (og_screen, menus): 64 of 640 columns */
#define OG_SMALL_SIDE (64.0f / 640.0f)

/* ---------- the times, in seconds */
#define OG_PING 0.48f       /* in beside the radar: the ping from the radar's rim past the panel's end */
#define OG_PING_BACK 0.36f  /* and back */
#define OG_STEADY 0.12f     /* so long the pictures come steadily, the radar on them, before it starts (in the consoles' logs, 2026-12-23, 46 of
                               142 new lives stand still once more after three to five pictures), */
#define OG_HITCH 0.1f       /* each within so long of the one before (in a run that is slow on purpose none does: there it starts after OG_WAIT) */
#define OG_SHOW 0.2f        /* fading in, where there is no radar */
#define OG_AWAY 0.15f       /* fading out */
#define OG_MOVE 0.45f       /* between the corner and the radar's side */
#define OG_MAKE_ROOM 0.25f  /* the film's down for a chapter title, or up again */
#define OG_SURE 0.1f        /* so long without a radar before it counts as gone */
#define OG_WAIT 1.0f        /* and so long after a black screen or a death: a new life's first pictures have none yet, and at a level's
                               start the radar's own picture may still be on its way from the drive */
#define OG_HOLD 0.25f       /* so long after a title before the film's goes up again (343 Guilty Spark's helmet film shows its title anew every
                               62 steps, for 60) */
#define OG_LONGEST 0.05f    /* what a picture counts for at most */
#define OG_GAP 1.5f         /* no picture for so long: a level was loaded */
#define OG_DARK 0.5f        /* a panel does not come in while the picture is blacker than this: its ping would not be seen */
#define OG_BLACK 0.98f

struct og_place
{
	enum og_form form;
	float shown;                 /* 0 to 1, but for the picture's own blackness */
	float left, middle, scale;   /* the panel: its left side, the middle of its height, its size (1: beside one player's radar) */
	float down;                  /* the film's: 0 in the bar's middle, 1 under a title */
	float untitled;              /* seconds since a title was told, to OG_HOLD */
	float from, to, way;         /* the panel's way over from the corner, or back: from where to where, how far along (1: there) */
	float ping;                  /* how much of its way the ping has run that uncovers the panel: 0 at the radar's rim, 1 all of it */
	int pings;                   /* the panel comes, or is put away, by the ping, not by fading */
	float across;                /* half the radar's width, in units */
	float seen, steady;          /* seconds a radar has been there; and those of them in which the pictures came steadily */
	float missing;               /* seconds without a radar */
	float bars;                  /* as the last picture had them, */
	int leaving;                 /* and whether they were on their way out */
	int hidden;                  /* put away by the setting, as of the last picture */
	float opacity, light;        /* for the picture being made */
	float side;                  /* the small panel: how far from the screen's left, a share of its width */
};

static inline float og_least(float a, float b) { return a < b ? a : b; }
static inline float og_most(float a, float b) { return a > b ? a : b; }
static inline float og_apart(float a, float b) { return a < b ? b - a : a - b; }

/* nothing on the screen, and whatever comes next comes in anew */
static inline void og_place_black(struct og_place *p)
{
	p->form = OG_NONE;
	p->shown = p->opacity = 0.0f;
	p->missing = p->seen = p->steady = 0.0f;
	p->untitled = OG_HOLD;
}

static inline void og_place_begin(struct og_place *p)
{
	og_place_black(p);
	p->middle = OG_SENSOR_MIDDLE;
	p->scale = p->way = p->ping = p->light = 1.0f;
	p->left = p->from = p->to = OG_LEFT;
	p->across = OG_LEFT - OG_BESIDE;      /* (until a radar says it) */
	p->down = p->bars = 0.0f;
	p->side = OG_SMALL_SIDE;
	p->pings = p->leaving = p->hidden = 0;
}

/* a game that does not say what its pictures show: the panel, always, where it was before 2026-12-22 */
static inline void og_place_fixed(struct og_place *p)
{
	og_place_begin(p);
	p->form = OG_PANEL;
	p->shown = p->opacity = 1.0f;
}

static inline float og_panel_bottom(const struct og_place *p) { return p->middle + OG_HIGH * 0.5f * p->scale; }

/* "its spacing on left is same as to bottom" */
static inline float og_corner(const struct og_place *p) { return OG_SCREEN_HIGH - og_panel_bottom(p); }

/* the small panel's middle; a film's eased on its way for a title */
static inline float og_small_middle(const struct og_place *p)
{
	const float eased = p->down * p->down * (3.0f - 2.0f * p->down);

	return p->form == OG_FILM ? OG_SMALL_MIDDLE + (OG_SMALL_LOW - OG_SMALL_MIDDLE) * eased : OG_SMALL_LOW;
}

/* a film's lower black bar: its edge, over which the picture is */
static inline float og_bar_edge(const struct og_screen *s) { return OG_SCREEN_HIGH - OG_BAR_HIGH * s->bars; }

/* the panel is all on the picture, and beside a living player's radar; a film's is all on the bar */
static inline int og_has_room(const struct og_place *p, const struct og_screen *s)
{
	if (p->form == OG_PANEL)
		return s->dead <= 0.0f && og_bar_edge(s) >= og_panel_bottom(p);
	return p->form != OG_FILM || og_bar_edge(s) <= og_small_middle(p) - OG_SMALL_HIGH * 0.5f;
}

/* which of them this picture has room for; everywhere: in films and on the menus' pages too, not in play alone */
static inline enum og_form og_wanted(const struct og_place *p, const struct og_screen *s, int everywhere)
{
	const enum og_form panel = s->dead > 0.0f ? OG_NONE : OG_PANEL;

	if (s->page > 0.0f)
		return everywhere ? OG_MENU : OG_NONE;
	if (s->bars <= 0.0f)
		return panel;
	if (p->leaving)
		return og_bar_edge(s) >= og_panel_bottom(p) ? panel : OG_NONE;
	return everywhere && og_bar_edge(s) <= OG_SMALL_MIDDLE - OG_SMALL_HIGH * 0.5f ? OG_FILM : OG_NONE;
}

/* the panel on its way: from where it is to there */
static inline void og_go(struct og_place *p, float from, float to)
{
	p->from = from;
	p->to = to;
	p->way = from == to ? 1.0f : 0.0f;
}

/* so much further along, and where that is. (Fast at first, settling at the end) */
static inline void og_move(struct og_place *p, float further)
{
	float rest;

	p->way = og_least(1.0f, p->way + further);
	rest = 1.0f - p->way;
	p->left = p->to - (p->to - p->from) * rest * rest * rest;
}

static inline void og_step_panel(struct og_place *p, const struct og_screen *s, float seconds, float beside)
{
	const int radar = s->sensor_wide > 0.0f, gone = p->missing >= (p->shown > 0.0f ? OG_SURE : OG_WAIT);
	const float to = radar ? beside : gone ? og_corner(p) : p->to;

	if (p->shown <= 0.0f)
	{
		if (s->black > OG_DARK || (radar ? p->steady < OG_STEADY && p->seen < OG_WAIT : !gone))
			return;
		og_go(p, to, to);
		p->pings = radar;
		if (radar)
			p->ping = 0.0f, p->shown = 1.0f;
		else
			p->ping = 1.0f;
	}
	else if (p->ping >= 1.0f && og_apart(to, p->to) > 0.5f)
		og_go(p, p->left, to);   /* (a radar that goes while the ping still runs: first that, then the way over) */
	p->ping = og_least(1.0f, p->ping + seconds / OG_PING);
	p->shown = og_least(1.0f, p->shown + seconds / OG_SHOW);
	og_move(p, seconds / OG_MOVE);
}

/* put away: the ping back from as far as it has come, or as it was fading in */
static inline void og_step_panel_away(struct og_place *p, float seconds)
{
	if (!p->pings)
		p->shown = og_most(0.0f, p->shown - seconds / OG_SHOW);
	else if ((p->ping = og_most(0.0f, p->ping - seconds / OG_PING_BACK)) <= 0.0f)
		p->shown = 0.0f;
}

/* A picture, so many seconds after the one before; wide: the screen's width in units; hidden: the setting has put the
   overlay away; everywhere: it has it in films and on the menus' pages too (og_wanted). Then p->form is what to draw, with p->opacity over it and p->light on its colours: the panel at p->left,
   p->middle and p->scale, as much of it as the ping has uncovered (overlay_ping.h), or the small one at og_small_middle */
static inline void og_place_step(struct og_place *p, const struct og_screen *s, float seconds, float wide, int hidden, int everywhere)
{
	const int radar = s->sensor_wide > 0.0f, pressed = hidden && !p->hidden;
	const float scale = s->sensor_high / OG_SENSOR_HIGH, middle = s->sensor_y * OG_SCREEN_HIGH - OG_RAISED * scale;
	enum og_form want;
	float beside;

	/* (the bars move with the game's steps, which not every picture has) */
	if (s->bars != p->bars)
		p->leaving = s->bars < p->bars;
	p->bars = s->bars;
	p->hidden = hidden;
	p->light = s->light;
	p->side = s->menus > 0.0f ? s->menus : OG_SMALL_SIDE;
	if (s->black >= OG_BLACK || seconds > OG_GAP)
	{
		og_place_black(p);
		return;
	}
	p->seen = radar ? p->seen + og_least(seconds, OG_WAIT * 0.25f) : 0.0f;   /* (four pictures at least: one standstill is not enough) */
	p->steady = radar && seconds <= OG_HITCH ? p->steady + seconds : 0.0f;
	seconds = og_least(seconds, OG_LONGEST);
	/* (a film that is skipped: its bars are gone at one stroke, and what stood on them is too. And a death: the radar is gone at
	   one stroke, and the panel with it) */
	if (!og_has_room(p, s))
		p->shown = 0.0f;
	p->missing = radar || s->dead > 0.0f ? 0.0f : p->missing + seconds;
	p->untitled = s->title > 0.0f ? 0.0f : og_least(OG_HOLD, p->untitled + seconds);
	want = og_wanted(p, s, everywhere);
	if (radar && (og_apart(scale, p->scale) > 0.02f || og_apart(middle, p->middle) > 1.0f))
	{
		/* another radar, of another size or height: not a way to slide. The panel goes, and comes in beside that one */
		if (p->form == OG_PANEL && p->shown > 0.0f)
			want = OG_NONE;
		else
			p->scale = scale, p->middle = middle;
	}
	if (radar && want == OG_PANEL)
		p->across = s->sensor_wide * wide;
	beside = (s->sensor_x + s->sensor_wide) * wide + OG_BESIDE * p->scale;
	/* (the setting is changed: back into the radar goes what stands beside it, or is only just coming out of it) */
	if (pressed && p->form == OG_PANEL && p->shown > 0.0f)
		p->pings = p->ping < 1.0f || (radar && p->way >= 1.0f && og_apart(p->to, beside) < 0.5f);
	if (p->form != want && p->shown > 0.0f)
	{
		/* (a ping that is under way goes on, so that it does not stand still as it fades) */
		p->shown = og_most(0.0f, p->shown - seconds / OG_AWAY);
		if (p->form == OG_PANEL && !hidden)
			p->ping = og_least(1.0f, p->ping + seconds / OG_PING);
		else if (p->form == OG_PANEL && p->pings)
			og_step_panel_away(p, seconds);
	}
	else
	{
		if (p->form != want)
			p->form = want, p->shown = 0.0f;
		if (want == OG_PANEL && !hidden)
			og_step_panel(p, s, seconds, beside);
		else if (want == OG_PANEL)
			og_step_panel_away(p, seconds);
		else if (want != OG_NONE)
		{
			const float down = p->untitled < OG_HOLD ? 1.0f : 0.0f, most = seconds / OG_MAKE_ROOM;

			p->down = p->shown <= 0.0f ? down : down > p->down ? og_least(down, p->down + most) : og_most(down, p->down - most);
			p->shown = hidden ? og_most(0.0f, p->shown - seconds / OG_SHOW) : og_least(1.0f, p->shown + seconds / OG_SHOW);
		}
	}
	p->opacity = p->shown * (1.0f - s->black);
}

#endif
