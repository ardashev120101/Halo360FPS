/*
PADS_BUS.C

When the USB host asks the controllers, and how their reports come from libxenon's USB code to the program.

That code is the USB drives', too, and only one thread may be in it: every look takes the program's lock (struct pads_program).
A look never waits for it. When another thread has it, that one is asked to look as it lets go (pads_leaving), and hands the
reports over in a place of its own (collected); the program's thread takes them over from there, now or at its next look. So the
program never waits for a drive and still gets every report.
*/
#include <stdio.h>
#include <string.h>
#include "pads_inside.h"

void usb_do_poll(void);                                   /* libxenon (usb/usbmain.h) */
void pad_line_look(void), pad_line_say(void);             /* usb/pad_line.c */
extern int pad_line_says;                                 /* usb/pad_line.c: lines in the log */
int pad_state_is_gone(int port);                          /* usb/pad_state.c */

#define LOOK_EVERY (4 * PADS_TICKS_PER_MS)

struct pads_program pads_program;

/* ---------- how often the host asks

libxenon puts every interrupt endpoint in one of the OHCI's 32 frame lists (drivers/usb/ohci.c), so the host asks a controller
once in 32 ms: 31 reports a second at most. Here every fourth list head in the HCCA, the table the host reads at each 1 ms frame,
points at list 0's, where those endpoints are: a visit every 4 ms. Written once, after usb_init(); libxenon's own bookkeeping is
unchanged.

The host hands finished reports over in batches, and begins the next batch only when the last was taken. So a program looks twice a
frame: before the present, whose wait lets the next batch gather, and at its input. */
#if defined(__powerpc__) && !defined(PADS_NO_HOST)   /* (elsewhere the tests of what a program reads: no host. PADS_NO_HOST: a program inside the Xbox's own system, where the bus is not ours) */
enum { LISTS = 32, VISIT_EVERY = 4 };

static uint32_t ohci_register(uint32_t address)
{
	uint32_t value;

	__asm__ volatile("lwbrx %0,0,%1" : "=r"(value) : "r"(address) : "memory");
	return value;
}

static void visits_start(void)
{
	static const uint32_t ohci[2] = { 0xea002000u, 0xea004000u };
	int bus, list;

	for (bus = 0; bus < 2; bus++)
	{
		uint32_t hcca = ohci_register(ohci[bus] + 0x18);
		volatile uint32_t *heads = (volatile uint32_t *)(uintptr_t)(hcca | 0x80000000u);

		if (!hcca || hcca == 0xffffffffu)
		{
			if (pads_program.say)
				printf("xenon: usb visits: OHCI %08x has no schedule; left alone\n", (unsigned int)ohci[bus]);
			continue;
		}
		/* (the words are little-endian physical addresses: copied as they are) */
		for (list = VISIT_EVERY; list < LISTS; list += VISIT_EVERY)
			heads[list] = heads[0];
		for (list = 0; list < LISTS; list += 8)
			__asm__ volatile("dcbst 0,%0" : : "r"(&heads[list]) : "memory");
		__asm__ volatile("sync" : : : "memory");
		if (pads_program.say)
			printf("xenon: usb visits: OHCI %08x: the controllers are asked every %d ms\n", (unsigned int)ohci[bus], VISIT_EVERY);
	}
}
#else
static void visits_start(void) {}
#endif

void pads_start(const struct pads_program *program)
{
	if (program)
		pads_program = *program;
	pad_line_says = pads_program.say;
	visits_start();
}

/* ---------- under the lock: a look at the bus, and what it brought */

static struct collected
{
	uint32_t sequence;                /* odd while it is written */
	struct controller_data_s data[PADS];
	uint8_t gone[PADS];               /* that report was the last of one that has gone */
	uint32_t reports[PADS];           /* taken so far, by place */
	uint32_t at;                      /* when the bus was asked */
	int by_another;                   /* by a thread that let go of the lock (pads_leaving) */
} collected;

static uint32_t asked;                /* a look could not be made: whoever has the lock makes it as he lets go */
static uint32_t taken;                /* collected.sequence as the program's thread took it over last */
static volatile int line_due;         /* the controllers' own line for the log: said by whoever looks next, for its counts are read under the lock */

static void look(int by_another)
{
	struct controller_data_s now;
	uint32_t ticks;
	int place;

	usb_do_poll();
	__atomic_store_n(&asked, 0, __ATOMIC_RELAXED);
	ticks = pads_ticks();
	pad_line_look();
	if (line_due)
	{
		line_due = 0;
		pad_line_say();
	}
	__atomic_store_n(&collected.sequence, collected.sequence + 1, __ATOMIC_RELAXED);
	__atomic_thread_fence(__ATOMIC_SEQ_CST);
	for (place = 0; place < PADS; place++)
		if (pads_program.read ? pads_program.read(&now, place) : get_controller_data(&now, place))
		{
			collected.data[place] = now;
			collected.gone[place] = pad_state_is_gone(place) != 0;
			collected.reports[place]++;
		}
	collected.at = ticks;
	collected.by_another = by_another;
	__atomic_thread_fence(__ATOMIC_SEQ_CST);
	__atomic_store_n(&collected.sequence, collected.sequence + 1, __ATOMIC_RELAXED);
	pads_motors_send();
}

/* (A look writes over what the last one brought. If that was a press whose end comes now, the program would never see it: so
none is made while something lies there that the program's thread has not had. It takes it at its next call) */
void pads_leaving(void)
{
	if (__atomic_load_n(&asked, __ATOMIC_RELAXED) && __atomic_load_n(&taken, __ATOMIC_ACQUIRE) == collected.sequence &&
		__atomic_exchange_n(&asked, 0, __ATOMIC_ACQUIRE))
		look(1);
}

/* ---------- the program's thread */

/* a copy of what was collected; 0 when it was being written each time it was looked at */
static int copy_collected(struct collected *copy)
{
	int tries;

	for (tries = 0; tries < 4; tries++)
	{
		uint32_t before = __atomic_load_n(&collected.sequence, __ATOMIC_RELAXED);

		if (before & 1)
			continue;
		__atomic_thread_fence(__ATOMIC_SEQ_CST);
		memcpy(copy, &collected, sizeof(*copy));
		__atomic_thread_fence(__ATOMIC_SEQ_CST);
		if (__atomic_load_n(&collected.sequence, __ATOMIC_RELAXED) == before)
			return 1;
	}
	return 0;
}

static uint32_t looked_at, fresh_at;
uint32_t pads_looked_at(void) { return __atomic_load_n(&looked_at, __ATOMIC_RELAXED); }
uint32_t pads_fresh_at(void) { return __atomic_load_n(&fresh_at, __ATOMIC_RELAXED); }

/* (counts for the lines in the log: looks made here and left to the lock's holder, places taken from him, and the oldest a state
was, from the bus's last look, when this thread looked; and all the ages since the start, by millisecond) */
#define AGES 256   /* (the last: 255 ms or more) */
static struct { unsigned long here, left, from_him; uint32_t oldest; } counts;
static unsigned long ages[AGES];

/* what the looks have brought since the last time, into the states the program reads. 0: it was just being written */
static int take_over(struct collected *newest)
{
	static uint32_t used[PADS];
	int place;

	if (!copy_collected(newest))
		return 0;
	__atomic_store_n(&taken, newest->sequence, __ATOMIC_RELEASE);
	__atomic_store_n(&fresh_at, newest->at, __ATOMIC_RELAXED);
	for (place = 0; place < PADS; place++)
	{
		if (newest->reports[place] == used[place])
			continue;
		used[place] = newest->reports[place];
		counts.from_him += newest->by_another != 0;
		if (!pads_program.deaf)
			pads_take(place, &newest->data[place], newest->gone[place]);
	}
	return 1;
}

/* A look by this thread: 1 made, 0 another thread has the lock. Here, too, what the last look brought is taken over first, under
the lock, where nobody can write there. (Until 2026-12-24 a tap was lost when two looks, 40 ms and more apart, fell between two
calls of pads_poll()) */
static int try_look(void)
{
	struct collected before;

	if (pads_program.lock && !pads_program.lock())
	{
		__atomic_store_n(&asked, 1, __ATOMIC_RELEASE);
		return 0;
	}
	take_over(&before);
	look(0);
	if (pads_program.unlock)
		pads_program.unlock();
	return 1;
}

void pads_poll_now(void)
{
	struct collected newest;

	try_look();
	take_over(&newest);
}

static void say_ages(void)
{
	static const unsigned long per_mille[4] = { 500, 950, 990, 999 };
	unsigned long all = 0, seen = 0;
	int ms, which = 0, mark[4] = { 0 }, worst = 0;

	for (ms = 0; ms < AGES; ms++)
	{
		all += ages[ms];
		if (ages[ms])
			worst = ms;
	}
	for (ms = 0; ms < AGES && which < 4; ms++)
	{
		seen += ages[ms];
		while (which < 4 && seen * 1000 >= all * per_mille[which])
			mark[which++] = ms;
	}
	if (all)
		printf("xenon: input: state age since the start, %lu looks: median %d ms, 95th %d, 99th %d, 99.9th %d, worst %d%s\n", all,
			mark[0], mark[1], mark[2], mark[3], worst, worst == AGES - 1 ? " or more" : "");
}

/* every ten seconds: how the looks went, whether each press was shown, and the controllers' own line */
static void say_looks(uint32_t ticks)
{
	static uint32_t said_at;
	unsigned long came, shown;

	if (ticks - said_at < 10000 * PADS_TICKS_PER_MS)
		return;
	if (said_at)
	{
		printf("xenon: input: in 10 s %lu polls here, %lu handed to the drive's user (%lu with reports taken from it); "
			"the controller's state at most %lu ms old when looked at\n", counts.here, counts.left, counts.from_him,
			(unsigned long)(counts.oldest / PADS_TICKS_PER_MS));
		/* (a press is on its way for a frame; two taps of a button within one frame are one to the program) */
		pads_presses(&came, &shown);
		if (came)
			printf("xenon: input: %lu presses of buttons since the start, the game was shown %lu\n", came, shown);
		say_ages();
	}
	line_due = 1;
	said_at = ticks;
	memset(&counts, 0, sizeof(counts));
}

/* every two seconds while anything comes or is asked: what the controller says, and whether the program asks at all */
static void say_state(uint32_t ticks)
{
	static uint32_t said_at;
	static unsigned long said_states, said_asked;
	const struct controller_data_s *d = pads_newest();

	if (ticks - said_at <= 2000 * PADS_TICKS_PER_MS || (pads_states == said_states && pads_asked == said_asked))
		return;
	printf("xenon: controller: %lu states handed over, %lu axis reads by the game; sticks (%d %d) (%d %d) triggers %d %d buttons a%d b%d x%d y%d start%d\n",
		pads_states, pads_asked, d->s1_x, d->s1_y, d->s2_x, d->s2_y, d->lt, d->rt, d->a, d->b, d->x, d->y, d->start);
	said_at = ticks;
	said_states = pads_states;
	said_asked = pads_asked;
}

int pads_poll(void)
{
	static uint32_t last;
	struct collected newest;
	uint32_t ticks = pads_ticks(), age = 0;
	int looked, have;

	if (ticks - last < LOOK_EVERY)
		return 0;
	last = ticks;
	if (pads_program.say)
		say_looks(ticks);
	looked = try_look();
	counts.here += looked != 0;
	counts.left += !looked;
	have = take_over(&newest);
	/* (the look that brought them can be after this one began: another thread's) */
	if (have && (int32_t)(ticks - newest.at) > 0)
		age = ticks - newest.at;
	if (age > counts.oldest)
		counts.oldest = age;
	ages[age / PADS_TICKS_PER_MS < AGES - 1 ? age / PADS_TICKS_PER_MS : AGES - 1]++;
	__atomic_store_n(&looked_at, pads_ticks(), __ATOMIC_RELAXED);
	if (!looked && pads_program.late)
		pads_program.late(age, have);
	if (pads_program.say)
		say_state(ticks);
	return 1;
}
