/*
PADS.C

What a program reads: whose controller is whose, and no press lost between two looks of the program.

libxenon has four places for controllers; the light on each shows which it has. Every place has its state here, and there is
a fifth state: that of the controller somebody played with last (a button, a trigger, a stick well off its middle).

One player: pad 0 is the fifth state. Whichever controller is picked up is his, whatever its light says. One that only lies
there does not count, or a single report of it (a stick that trembles) would let go of everything he holds, and its going to
sleep would stop his game. Two or more players: a pad for each controller. The one a button was pressed on last is the first
player's, who asked for the others; the rest follow by their lights, one heard of later takes the next free pad, and nobody's
changes until there is one player again. Either change waits until nothing is held anywhere: a button held across it would be
pressed anew for somebody else. It waits for half a second at most, for a controller can lie on one of its buttons, and a
guitar's arm counts as a stick held to the side: a button still held then shows again once it has been let go.

A controller that is switched off or unplugged is let go by the USB code (usb/usbctrl.c) and keeps its place; until it reports
again pads_there() says that it is not there. With one player that goes for the controller played with last: any other that is
picked up takes its place.
*/
#include <stdio.h>
#include <stdlib.h>
#include "pads_inside.h"

enum { ANYONE = PADS, STATES };
#define TRIGGER_DOWN 30   /* (as in usb/pad_state.c) */
#define MIDDLE 8000       /* a stick within this is let go */
#define LONGEST_WAIT (500 * PADS_TICKS_PER_MS)   /* for a change of whose the controllers are */

/* ---------- a press between two looks of the program

A program looks once a frame, and the bus is asked every few milliseconds in between: a press that goes down and up between
two looks would never be seen (usb/pad_state.c keeps each for 40 ms, which is less than a frame at 20 a second). So a button
or trigger that went down since the last look is shown down for the next one, then as it is. A press still down at the look and
every release are seen as before: nothing comes later.
A button that was down at the last look, let go and pressed again before this one would seem held throughout. It is shown let go
for this look and down for the next: the second press comes a look late, where it came never. Triggers' releases are not kept.

(Buttons by bit: enum pads_button) */
struct latch
{
	unsigned int went_down, shown;
	unsigned int released;           /* let go in a state taken since the last look */
	unsigned int frame_down;         /* what the last look showed down */
	unsigned int frame_up;           /* of those, let go at that look (shown from here) */
	unsigned int forced_up, carried; /* let go again for this look; down for the next */
	unsigned char trigger_peak[2], trigger_shown[2];
	unsigned long came, seen;        /* presses of buttons: each must be shown, once */
};

static struct pad
{
	struct controller_data_s now;
	int heard;                       /* it has reported since the program began */
	int gone;                        /* and has been switched off or unplugged since */
	unsigned int hidden;             /* buttons held since before whose it is changed: not shown until they are let go */
	struct latch latch;
} pads[STATES];

static int several;                           /* a pad for each controller */
static int whose[PADS];                       /* with several: the place of each pad's controller; -1: nobody's yet */
static int pressed_last = -1;                 /* the place a button went down on last */
static volatile int in_use = -1;              /* the place somebody played with last; the first heard of until then */
unsigned long pads_states, pads_asked;

static unsigned int buttons_of(const struct controller_data_s *d)
{
	return (d->a ? 1u << PADS_A : 0) | (d->b ? 1u << PADS_B : 0) | (d->x ? 1u << PADS_X : 0) | (d->y ? 1u << PADS_Y : 0) |
		(d->back ? 1u << PADS_BACK : 0) | (d->start ? 1u << PADS_START : 0) | (d->s1_z ? 1u << PADS_LEFT_STICK : 0) |
		(d->s2_z ? 1u << PADS_RIGHT_STICK : 0) | (d->lb ? 1u << PADS_LEFT_SHOULDER : 0) | (d->rb ? 1u << PADS_RIGHT_SHOULDER : 0) |
		(d->up ? 1u << PADS_UP : 0) | (d->down ? 1u << PADS_DOWN : 0) | (d->left ? 1u << PADS_LEFT : 0) | (d->right ? 1u << PADS_RIGHT : 0);
}

/* a new state: what went down since the last one */
static void latch_note(struct latch *latch, const struct controller_data_s *before, const struct controller_data_s *now)
{
	const unsigned char was[2] = { before->lt, before->rt }, is[2] = { now->lt, now->rt };
	const unsigned int down = buttons_of(now) & ~buttons_of(before);
	int trigger;

	latch->came += (unsigned long)__builtin_popcount(down);
	latch->went_down |= down;
	latch->released |= buttons_of(before) & ~buttons_of(now);
	for (trigger = 0; trigger < 2; trigger++)
		if (is[trigger] >= TRIGGER_DOWN && (was[trigger] < TRIGGER_DOWN || latch->trigger_peak[trigger]) && is[trigger] > latch->trigger_peak[trigger])
			latch->trigger_peak[trigger] = is[trigger];
}

static void latch_frame(struct latch *latch, const struct controller_data_s *now)
{
	const unsigned int down = buttons_of(now);
	int trigger;

	/* (down at the last look, let go and down again since: shown let go now, down at the next. A press the last look showed only
	from here was already let go then) */
	latch->forced_up = latch->frame_down & (latch->released | latch->frame_up) & latch->went_down;
	latch->shown = (latch->went_down | latch->carried) & ~latch->forced_up;
	latch->carried = latch->forced_up;
	latch->seen += (unsigned long)__builtin_popcount((down | latch->shown) & ~latch->forced_up & ~latch->frame_down);
	latch->frame_down = (down | latch->shown) & ~latch->forced_up;
	latch->frame_up = latch->frame_down & ~down;
	latch->went_down = latch->released = 0;
	for (trigger = 0; trigger < 2; trigger++)
	{
		latch->trigger_shown[trigger] = latch->trigger_peak[trigger];
		latch->trigger_peak[trigger] = 0;
	}
}

void pads_frame(void)
{
	int state;

	for (state = 0; state < STATES; state++)
		latch_frame(&pads[state].latch, &pads[state].now);
}

void pads_presses(unsigned long *came, unsigned long *shown)
{
	*came = pads[ANYONE].latch.came;
	*shown = pads[ANYONE].latch.seen;
}

/* ---------- whose controller is whose */

/* somebody plays with it */
static int is_held(const struct controller_data_s *d)
{
	return buttons_of(d) || d->lt >= TRIGGER_DOWN || d->rt >= TRIGGER_DOWN || abs(d->s1_x) > MIDDLE || abs(d->s1_y) > MIDDLE ||
		abs(d->s2_x) > MIDDLE || abs(d->s2_y) > MIDDLE;
}

/* a pad for every controller there is that has none: the next free one. (One that is switched off has no use for a player's place;
   who has a pad keeps it while he is away) */
static void fill(void)
{
	int place, pad;

	for (place = 0; place < PADS; place++)
	{
		if (!pads[place].heard || pads[place].gone)
			continue;
		for (pad = 0; pad < PADS && whose[pad] >= 0 && whose[pad] != place; pad++)
			;
		if (pad == PADS || whose[pad] == place)
			continue;
		whose[pad] = place;
		if (pads_program.say)
			printf("xenon: controller port %d is player %d's\n", place, pad + 1);
	}
}

/* into the controller's own state, and into everyone's if it is the one in use */
void pads_take(int place, const struct controller_data_s *now, int gone)
{
	const int into[2] = { place, ANYONE };
	int i;

	if (!pads[place].heard && pads_program.say)
		printf("xenon: a controller reports, port %d\n", place);
	if (gone != pads[place].gone && pads_program.say)
		printf("xenon: controller port %d %s\n", place, gone ? "has gone: switched off, unplugged or out of reach" : "is there again");
	pads[place].gone = gone;
	if (!gone && (in_use < 0 || is_held(now)))
		in_use = place;
	if (buttons_of(now) & ~buttons_of(&pads[place].now))
		pressed_last = place;
	for (i = 0; i < (place == in_use ? 2 : 1); i++)
	{
		struct pad *pad = &pads[into[i]];

		latch_note(&pad->latch, &pad->now, now);
		pad->now = *now;
		pad->hidden &= buttons_of(now);
		pad->heard = 1;
	}
	/* (one who comes back has a pad at once, also when the program asks for nobody's just now) */
	if (several && !gone)
		fill();
	pads_states++;
	if (pads_program.heard)
		pads_program.heard(place, now);
}

void pads_pretend(int place, const struct controller_data_s *state)
{
	if (place >= 0 && place < PADS)
		pads_take(place, state, 0);
}

static int anything_held(void)
{
	int place;

	for (place = 0; place < PADS; place++)
		if (is_held(&pads[place].now))
			return 1;
	return 0;
}

static const struct pad *behind(int pad);

void pads_several(int wanted)
{
	static int asked, first = -1;   /* what was asked for last, and the controller that was pressed last then */
	static uint32_t asked_at;
	const struct pad *same;
	int pad, state, was;

	wanted = wanted != 0;
	if (wanted != asked)
	{
		asked = wanted;
		first = pressed_last;
		asked_at = pads_ticks();
	}
	if (wanted != several)
	{
		if (anything_held() && pads_ticks() - asked_at < LONGEST_WAIT)
			return;
		was = pads_place(0);
		for (pad = 0; pad < PADS; pad++)
			whose[pad] = -1;
		if (wanted && first >= 0 && !pads[first].gone)
		{
			whose[0] = first;
			if (pads_program.say)
				printf("xenon: controller port %d is player 1's: it was pressed last\n", first);
		}
		else if (!wanted && pads_program.say)
			printf("xenon: one player: every controller is theirs\n");
		several = wanted;
		if (several)
			fill();
		/* (the first player's own controller goes on as it was) */
		same = pads_place(0) == was ? behind(0) : NULL;
		for (state = 0; state < STATES; state++)
			if (&pads[state] != same)
				pads[state].hidden = buttons_of(&pads[state].now);
	}
	if (several)
		fill();
}

/* the controller that vibrates for a pad, too */
int pads_place(int pad)
{
	return pad < 0 || pad >= PADS ? -1 : several ? whose[pad] : pad ? -1 : in_use;
}

/* ---------- what the program reads */

/* the state behind a pad; NULL: there is none */
static const struct pad *behind(int pad)
{
	int state = several ? pad >= 0 && pad < PADS ? whose[pad] : -1 : pad ? -1 : ANYONE;

	return state >= 0 && pads[state].heard ? &pads[state] : NULL;
}

const struct controller_data_s *pads_newest(void)
{
	return &pads[ANYONE].now;
}

int pads_present(int pad)
{
	return behind(pad) != NULL;
}

/* (one nobody has touched yet counts as there: a program begins before a wireless one is switched on) */
int pads_there(int pad)
{
	const int place = pads_place(pad);

	return place < 0 || !pads[place].gone;
}

static int at_rest(void)
{
	return pads_program.still && *pads_program.still;
}

int pads_axis(int pad, int axis)
{
	const struct pad *from = behind(pad);
	const struct controller_data_s *now = from ? &from->now : NULL;

	pads_asked++;
	if (!from || at_rest())
		return 0;
	switch (axis)
	{
	case PADS_LEFT_X: return now->s1_x;
	case PADS_LEFT_Y: return now->s1_y == -32768 ? 32767 : -now->s1_y;
	case PADS_RIGHT_X: return now->s2_x;
	case PADS_RIGHT_Y: return now->s2_y == -32768 ? 32767 : -now->s2_y;
	case PADS_LEFT_TRIGGER: return (from->latch.trigger_shown[0] > now->lt ? from->latch.trigger_shown[0] : now->lt) * 32767 / 255;
	case PADS_RIGHT_TRIGGER: return (from->latch.trigger_shown[1] > now->rt ? from->latch.trigger_shown[1] : now->rt) * 32767 / 255;
	default: return 0;
	}
}

static int button_of(const struct pad *from, int button)
{
	if (!from || at_rest() || button < 0 || button >= PADS_BUTTONS || button == PADS_GUIDE)
		return 0;
	return ((buttons_of(&from->now) | from->latch.shown) & ~from->latch.forced_up & ~from->hidden) >> button & 1;
}

int pads_button(int pad, int button)
{
	return button_of(behind(pad), button);
}

int pads_any_button(int button)
{
	return button_of(&pads[ANYONE], button);
}
