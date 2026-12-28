/* television.c: our picture, 1280 by 720, on whatever the Xbox sends to its television. The display chip stretches or shrinks it while it sends it, at no cost to the graphics chip. No size is refused.

   Three ways, by what the Xbox sends:
   - Whole pictures as large as ours or larger (720p, 1080p, a computer's screen): the kit's own code (its src/display.c), as since our first picture.
   - A television's smaller sizes, and those that get the odd lines first and then the even ones, in two halves (480p; 480i, 576i, 1080i): the Xbox's kernel sets the display chip, by the call that every game made with Microsoft's kit
     comes to (VdInitializeScaler). It brings filters for shrinking, five lines high, and knows the halves. The kit leaves televisions with halves at the system's own 640 by 480.
   - Two sizes of which the kernel says another one, and whatever its numbers do not get to a picture's end on: from here, by the filter of two points that is built into the chip.
   On all of them what the program before us left is put right first: where in its picture it began, and its window on the screen. For a 4:3 television the system may have black bars above and below its own; a picture that is stretched
   over the whole screen does not fit into that window, and the display then never comes to a picture's end.

   What has to be written for it is from xsdk's pull request 25 (jessenic, github.com/xenosworks/xsdk/pull/25, MIT), where it was tried on a television at 480i and 576i over the yellow plug and on HDMI; `ended_by_the_system` from its
   pull request 30. */
#include <string.h>

#include "xbox360/behind.h"
#include "xsdk/display.h"
#include "xsdk/log.h"

/* (scripts/xbox360/imports.txt. A place is across << 16 | down, a size width << 16 | height; a filter of kind 0 with nothing but zeros in it: the kernel takes its own) */
struct filter { float nyquist, flicker, beta; };
extern uint32_t VdInitializeScaler(uint32_t from, uint32_t size, uint32_t to, uint32_t onto, uint32_t picture, uint32_t down_kind, const struct filter *down, uint32_t across_kind, const struct filter *across);
extern uint32_t VdInitializeScalerCommandBuffer(uint32_t from, uint32_t size, uint32_t to, uint32_t onto, uint32_t picture, uint32_t down_kind, const struct filter *down, uint32_t across_kind, const struct filter *across,
	const void *plan, uint32_t *orders, uint32_t room);
static const struct filter own;

enum { WIDTH = 1280, HEIGHT = 720, OURS = WIDTH << 16 | HEIGHT, TICKS_A_MS = 49875 };

/* the display's registers, counted in words */
static volatile uint32_t *const chip = (volatile uint32_t *)0x7FC80000;
static uint32_t get(uint32_t place) { return chip[place]; }
static void set(uint32_t place, uint32_t value) { chip[place] = value; }
enum
{
	SHOWN_TOO = 0x0A10, WIDTH_TOO = 0x0A11,          /* the picture that is shown and its width, a second time */
	TAKE = 0x183B,                                   /* 1: what was written about the picture counts from now on; the display clears it */
	SHOWN = 0x1844, SHOWN_WIDTH = 0x1848, SHOWN_RIGHT = 0x184D, SHOWN_BOTTOM = 0x184E,
	HALVES = 0x194A,                                 /* bit 0: the two halves are taken out of the picture's lines in turn. Only without stretching: that makes the halves itself, and with both the display never comes to a picture's end */
	LINE = 0x194C,                                   /* the picture's line that is being sent */
	SYSTEMS_LINE = 0x194E,                           /* at this line the system's own threads get their turn */
	LOCK = 0x1973, LOCKED = 0x10000                  /* what is written about the stretching counts once this is let go */
};
/* What says how a picture lies on the television. The kit's ten in the order of its DisplaySize, and six that it leaves as it finds them */
enum { ON, POINTS, SIZE, QUARTER, ACROSS_FILTER, ACROSS, ACROSS_FIRST, DOWN_FILTER, DOWN, DOWN_FIRST, BEGIN, ABOVE, BELOW, LEFT, RIGHT, SECOND_HALF_FIRST, NUMBERS };
static const uint16_t places[NUMBERS] = { 0x1964, 0x1965, 0x1961, 0x197A, 0x196C, 0x196D, 0x196E, 0x1970, 0x1971, 0x1972, 0x1960, 0x1811, 0x1812, 0x1813, 0x1814, 0x1977 };
enum { ONE = 1 << 24, TWO_POINTS = 0x101, BUILT_IN = 0x100 };
_Static_assert((int)NUMBERS == (int)TELEVISION_NUMBERS, "behind.h has as many");

static VIDEO_MODE sent;                          /* what the Xbox sends, as the kernel says it */
static uint32_t screen_width, screen_height;     /* and as it is */
static bool shown, halves;
static bool set_here;                            /* the stretching is not the kit's */
static bool set_by_the_kernel;
static bool filters_are_ours;                    /* the kernel has put its filters for ours in the place of the system's */
static uint32_t before[NUMBERS], before_halves, before_line;
static uint32_t ours[NUMBERS], ours_line;

/* a line into the log beside the program, where a player with a television that we have never seen finds it (the game's own lines, a hundred a second, do not go to the drive: say.c), and with those to the Mac */
#define told(...) (xsdk_log_write(__VA_ARGS__), line(__VA_ARGS__))

/* (now and then a read of a display's register comes back wrong: xbox360/graphics/xgpu_display.inl, display_read) */
static uint32_t looked_at(uint32_t place)
{
	uint32_t value, tries = 0;

	do
		value = get(place);
	while ((value == 0xFFFFFFFFu || get(place) != value) && ++tries < 1000);
	return value;
}

static void numbers_seen(uint32_t *numbers)
{
	uint32_t i;

	for (i = 0; i < NUMBERS; i++)
		numbers[i] = looked_at(places[i]);
}

static void numbers_written(const uint32_t *numbers, uint32_t in_halves)
{
	uint32_t i;

	set(LOCK, LOCKED);
	for (i = 0; i < NUMBERS; i++)
		set(places[i], numbers[i]);
	if (set_here)
		set(HALVES, in_halves);
	set(LOCK, 0);
}

/* the program before us left its picture somewhere else than over the whole screen */
static bool left_elsewhere(void) { return before[BEGIN] || before[ABOVE] || before[BELOW] || before[LEFT] || before[RIGHT]; }

/* the picture's points for one of the screen's, 24 bits behind the point */
static uint32_t ratio(uint32_t picture, uint32_t screen) { return (uint32_t)(((uint64_t)picture << 24) / screen); }

/* The filter of two points that is built into the chip, for a picture whose ratios stand there: where it begins, 16 bits behind the point, by the kit's own sum (its src/display.c, phase). The second half begins a line of the whole screen
   further down */
static void two_points(uint32_t *numbers)
{
	numbers[POINTS] = TWO_POINTS;
	numbers[ACROSS_FILTER] = before[ACROSS_FILTER] | BUILT_IN;
	numbers[ACROSS_FIRST] = (3u << 15) + (numbers[ACROSS] >> 9);
	numbers[DOWN_FILTER] = before[DOWN_FILTER] | BUILT_IN;
	numbers[DOWN_FIRST] = (3u << 15) + (numbers[DOWN] >> 9);
	numbers[SECOND_HALF_FIRST] = halves ? numbers[DOWN_FIRST] + (numbers[DOWN] >> 8) : before[SECOND_HALF_FIRST];
}

/* a picture over the whole screen, by two points: the kit's own numbers (plan_values in its src/display.c), and those that it leaves out */
static void planned(uint32_t width, uint32_t height, uint32_t *numbers)
{
	memset(numbers, 0, NUMBERS * sizeof *numbers);
	numbers[ACROSS] = ratio(width, screen_width);
	numbers[DOWN] = ratio(height, screen_height);
	numbers[ON] = halves || numbers[ACROSS] != ONE || numbers[DOWN] != ONE;
	numbers[SIZE] = width << 16 | height;
	numbers[QUARTER] = width / 4 - 1;
	two_points(numbers);
}

/* The system's threads get their turn at one line of the picture, near the end of the one that the kernel has set last; the register has that line and the next one. In a lower picture that line never comes: then they stand still, the Guide
   is an empty box that hears no button, and nobody can end the program from outside (xsdk's pull request 11; console two, 2026-12-27, after a test had set the television's size anew; at 1024 by 768 the line lay at 722 then, two below our
   last). So a line beyond the picture goes to the same place near its end. One inside stays, and nothing is written */
static void systems_line(uint32_t height)
{
	const uint32_t kernels = set_by_the_kernel ? ours_line : before_line, line = kernels & 0xFFFF, near_the_end = height * 47 / 50 & ~1u;
	const uint32_t right = line && line < height && kernels >> 16 == line + 1 ? kernels : (near_the_end + 1) << 16 | near_the_end;

	if (looked_at(SYSTEMS_LINE) != right)
		set(SYSTEMS_LINE, right);
}

/* the display takes our picture in the place of the system's. (As the kit's `apply`) */
static bool taken(uint32_t picture)
{
	uint32_t waited;

	set(SHOWN_TOO, picture);
	set(WIDTH_TOO, WIDTH);
	set(SHOWN, picture);
	set(SHOWN_WIDTH, WIDTH);
	set(SHOWN_RIGHT, WIDTH);
	set(SHOWN_BOTTOM, HEIGHT);
	set(TAKE, 1);
	for (waited = 0; get(TAKE) && waited < 100; waited++)
		xsdk_thread_sleep(1);
	set(TAKE, 0);
	return waited < 100;
}

/* The last line that the display counts to, within three pictures' time: 720 or more, and it comes to the end of ours. (Then it is as it stays, too, for who measures it next: xbox360/graphics/display_timing.h.) Numbers of ours count from the
   next picture on; until then it counts the lines of the one before, which may have more than 720 (1080p on console three, 2026-12-27: 864) */
static uint32_t line_reached(void)
{
	uint64_t began;
	uint32_t now, most = 0;

	if (set_here)
		xsdk_thread_sleep(25);           /* (a picture's time, at 50 a second as well) */
	began = __builtin_ppc_get_timebase();
	do
	{
		now = get(LINE) & 0xFFFF;
		if (now > most && now < 2 * HEIGHT)
			most = now;
	}
	while (most < HEIGHT && __builtin_ppc_get_timebase() - began < 50 * TICKS_A_MS);
	return most;
}

/* The program is ended from outside: "Aurora Home", "Xbox Home", or a television that is switched on. An Xbox that was started without a screen sends 480i; when the television on its HDMI plug comes on, the system ends the program, and until
   the next one is there it goes on showing our last picture, shrunk as the kernel has it written down: 1280 points to 640. But by then it sends 1080p, eleven times as many points a second. The chip cannot shrink that fast, and the console
   stood still, two of two (xsdk's pull request 30). So, when another size is sent than at our start: the kernel writes down that nothing is shrunk. The call makes orders for the chip that nobody carries out, and touches none of its
   registers. This runs before the system takes the display (0x6E800000 and below); left on the list, it would stop the console at the next program's start */
static EX_TITLE_TERMINATE_REGISTRATION at_the_end;
static bool listed;

void television_let_go(void)
{
	if (__atomic_exchange_n(&listed, false, __ATOMIC_ACQ_REL))
		ExRegisterTitleTerminateNotification(&at_the_end, 0);
}

static void ended_by_the_system(void)
{
	enum { NOTHING_SHRUNK = 7, PLAN = 0x580 / 4, ORDERS = 256 };
	static uint32_t plan[PLAN], orders[ORDERS];
	VIDEO_MODE now = { 0 };

	VdQueryVideoMode(&now);
	if (now.display_width && (now.display_width != sent.display_width || now.display_height != sent.display_height || now.is_interlaced != sent.is_interlaced))
	{
		const uint32_t size = screen_width << 16 | screen_height;

		(void)VdInitializeScalerCommandBuffer(0, size, 0, size, size, NOTHING_SHRUNK, &own, NOTHING_SHRUNK, &own, plan, orders, ORDERS);
	}
	television_let_go();
}

static void on_the_list(void)
{
	at_the_end.notification_routine = ended_by_the_system;
	at_the_end.priority = 0x6E900000;
	__atomic_store_n(&listed, true, __ATOMIC_RELEASE);
	ExRegisterTitleTerminateNotification(&at_the_end, 1);
}

static void way_told(const char *who, bool in_time, uint32_t reached)
{
	uint32_t now[NUMBERS];

	numbers_seen(now);
	told("television: the stretching is set by %s: %x, points %03x, size %08x, across %08x %05x, down %08x %05x %05x, window %u %u %u %u, halves %x, the system's line %08x (%08x); our picture taken %s, line %u of %u reached%s", who, (unsigned)now[ON],
		(unsigned)now[POINTS], (unsigned)now[SIZE], (unsigned)now[ACROSS], (unsigned)now[ACROSS_FIRST], (unsigned)now[DOWN], (unsigned)now[DOWN_FIRST], (unsigned)now[SECOND_HALF_FIRST], (unsigned)now[ABOVE], (unsigned)now[BELOW],
		(unsigned)now[LEFT], (unsigned)now[RIGHT], (unsigned)looked_at(HALVES), (unsigned)looked_at(SYSTEMS_LINE), (unsigned)before_line, in_time ? "in time" : "LATE", (unsigned)reached, (unsigned)HEIGHT, reached < HEIGHT ? ": NOT ITS END" : "");
}

static bool shown_by_the_kit(uint32_t picture)
{
	uint32_t i;
	bool in_time;

	planned(WIDTH, HEIGHT, ours);
	if (left_elsewhere())
	{
		set(LOCK, LOCKED);                /* (the kit writes its ten and lets go) */
		for (i = BEGIN; i <= RIGHT; i++)
			set(places[i], 0);
	}
	systems_line(HEIGHT);
	in_time = NT_SUCCESS(xsdk_display_show(picture, WIDTH));
	way_told("the kit", in_time, line_reached());
	return in_time;
}

static bool by_the_kernel(bool in_time)
{
	uint32_t reached;

	if (!VdInitializeScaler(0, OURS, 0, screen_width << 16 | screen_height, OURS, 0, &own, 0, &own))
	{
		told("television: the kernel REFUSES to stretch 1280 by 720 to %u by %u", (unsigned)screen_width, (unsigned)screen_height);
		return false;
	}
	set_by_the_kernel = filters_are_ours = true;
	if (screen_width < WIDTH || screen_height < HEIGHT)
		on_the_list();
	numbers_seen(ours);
	ours_line = looked_at(SYSTEMS_LINE);
	reached = line_reached();
	way_told("the kernel", in_time, reached);
	return reached >= HEIGHT;
}

static void from_here(bool in_time)
{
	set_by_the_kernel = false;
	planned(WIDTH, HEIGHT, ours);
	numbers_written(ours, before_halves & ~1u);
	systems_line(HEIGHT);
	way_told("us", in_time, line_reached());
}

/* What the Xbox sends. Of two sizes of a computer's screen, 1440 by 900 and 1680 by 1050, the kernel says 1280 by 720 (it puts bars round that itself); what they are says another call of its own. That one is looked up by its number, for
   Halo is to start on a system too old to have it as well. true: the size that the kit goes by, too */
static bool size_seen(void)
{
	enum { QUERY_REAL_VIDEO_MODE = 0x2D2 };
	void (*really)(VIDEO_MODE *mode) = NULL;
	VIDEO_MODE real = { 0 };
	HANDLE kernel;

	VdQueryVideoMode(&sent);
	screen_width = sent.display_width;
	screen_height = sent.display_height;
	halves = sent.is_interlaced != 0;
	if (screen_width != WIDTH || screen_height != HEIGHT || XexGetModuleHandle("xboxkrnl.exe", &kernel) != 0 || XexGetProcedureAddress(kernel, QUERY_REAL_VIDEO_MODE, (void **)&really) != 0 || !really)
		return screen_width && screen_height;
	really(&real);
	if (!(real.display_width == 1440 && real.display_height == 900) && !(real.display_width == 1680 && real.display_height == 1050))
		return true;
	screen_width = real.display_width;
	screen_height = real.display_height;
	return false;
}

bool television_shows(uint32_t picture)
{
	const bool said = size_seen();
	bool in_time;

	numbers_seen(before);
	before_halves = looked_at(HALVES);
	before_line = looked_at(SYSTEMS_LINE);
	if (!screen_width || !screen_height)     /* (never seen: then as large as the system's own picture is stretched, with the bars round it) */
	{
		screen_width = (before[ON] && before[ACROSS] ? ratio(before[SIZE] >> 16, before[ACROSS]) : before[SIZE] >> 16) + before[LEFT] + before[RIGHT];
		screen_height = (before[ON] && before[DOWN] ? ratio(before[SIZE] & 0xFFFF, before[DOWN]) : before[SIZE] & 0xFFFF) + before[ABOVE] + before[BELOW];
	}
	told("television: the Xbox sends %u by %u%s, %s, %u.%02u a second%s; the picture before ours began at %08x, its window left %u %u %u %u free", (unsigned)screen_width, (unsigned)screen_height, halves ? " in two halves" : "",
		sent.is_widescreen ? "wide" : "4:3", (unsigned)sent.refresh_rate, (unsigned)(sent.refresh_rate * 100) % 100, said ? "" : sent.display_width ? " (the kernel says 1280 by 720)" : " (THE KERNEL DOES NOT SAY WHAT)",
		(unsigned)before[BEGIN], (unsigned)before[ABOVE], (unsigned)before[BELOW], (unsigned)before[LEFT], (unsigned)before[RIGHT]);
	shown = true;
	set_here = set_by_the_kernel = filters_are_ours = false;
	if (said && !halves && !(screen_width <= 720 && (screen_height == 480 || screen_height == 576)))
		return shown_by_the_kit(picture);
	set_here = true;
	in_time = taken(picture);                /* (black still. First, so that nothing of the system's memory is seen in our size) */
	if (!said || !by_the_kernel(in_time))
		from_here(in_time);
	return true;
}

/* As the kernel says it, for the system goes by that for its own pages, and draws none of them for a screen larger than the one that it knows (xsdk's pull request 25). The two monitors: 1280 by 720 */
void television_sends(uint32_t *width, uint32_t *height)
{
	*width = sent.display_width ? sent.display_width : screen_width;
	*height = sent.display_height ? sent.display_height : screen_height;
}

void television_plan(uint32_t width, uint32_t height, uint32_t pitch, struct television *as)
{
	as->width = width;
	as->height = height;
	as->pitch = pitch;
	if (width == WIDTH && height == HEIGHT)
		memcpy(as->numbers, ours, sizeof ours);
	else
		planned(width, height, as->numbers);
}

/* for the picture that is handed over next, under the lock of its address */
void television_takes(const struct television *as)
{
	numbers_written(as->numbers, before_halves & ~1u);
	set(WIDTH_TOO, as->pitch);
	set(SHOWN_WIDTH, as->pitch);
	set(SHOWN_RIGHT, as->pitch);
	set(SHOWN_BOTTOM, as->height);
	systems_line(as->height);
}

/* Before the program ends by itself: the system finds its display as it was. (Without the kernel's call: that wants a size which the kernel has set itself, and there is none for a while after a screen was taken off and put on again, xsdk's
   pull request 30) */
void television_ends(void)
{
	uint32_t i;

	television_let_go();
	if (!shown)
		return;
	shown = false;
	if (set_here)
	{
		if (filters_are_ours && before[ON])      /* (the system's own filters come back with its next picture; until then the built-in one) */
			two_points(before);
		numbers_written(before, before_halves);
	}
	else if (left_elsewhere())
	{
		set(LOCK, LOCKED);                       /* (the kit writes its ten back and lets go) */
		for (i = BEGIN; i <= RIGHT; i++)
			set(places[i], before[i]);
	}
	if (looked_at(SYSTEMS_LINE) != before_line)
		set(SYSTEMS_LINE, before_line);
	xsdk_display_close();
}
