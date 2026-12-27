/* guide.c: the system's own pictures over ours: the Guide that the Xbox button opens, its questions, a controller that has gone. A program that shows its pictures itself, as ours does, never shows them: the button sounds, the
system takes the controller, and nothing is on the screen. So every picture is offered to the system, as Direct3D does it, and while the system has something to show, the display gets the system's picture, in which ours lies
under its own. (Found and measured by xsdk's makers: libraries/xsdk/docs/HARDWARE.md, "The Guide shows through VdSwap"; the calls as in its src/gpu.c, xsdk_gpu_swap, and src/present.c) */
#include <string.h>

#include "xbox360/behind.h"
#include "xsdk/display.h"
#include "xsdk/texture.h"
#include "xsdk/xam.h"
#include "gpu_private.h"      /* (the kit's own: a picture's size planned for the display) */

/* the system's buffer of orders: their address, how many words, and what follows them */
enum { SYSTEM_WORDS = 0x94 / 4, ORDERS = 0, ORDER_WORDS = 1, FORMAT_8888 = 6, COLOURS_RGB = 0, ABOUT_THE_DISPLAY = 1, WIDTH = 1280, HEIGHT = 720 };
static volatile uint32_t *const chip_registers = (volatile uint32_t *)0x7FC80000;
/* (the kit's src/display.c: the scaler's ten registers in the order of its DisplaySize; its lock; the surface's width and its two ends) */
static const uint16_t scaler[DISPLAY_SCALER_REGISTERS] = { 0x1964, 0x1965, 0x1961, 0x197A, 0x196C, 0x196D, 0x196E, 0x1970, 0x1971, 0x1972 };
enum { SCALER_LOCK = 0x1973, SURFACE_WIDTH_TOO = 0x0A11, SURFACE_WIDTH = 0x1848, SURFACE_RIGHT = 0x184D, SURFACE_BOTTOM = 0x184E };

static DisplaySize ours, theirs;
static bool can;                     /* the display is on the kit's scaling: a picture of another size can be shown */
static volatile uint32_t *mark;      /* where the chip writes that the system's orders are done */
static uint32_t shown_so_far;

/* The system's page can be dead: on a console whose hack goes through the system's own sign-in page the Guide opens as an empty grey box, draws nothing more, hears no button and never closes, in the kit's own test as well (console
three, 2026-12-26). The game would stand still under it until somebody switches the console off. So: a button is pressed while a page is open, and a second and a half later the system has drawn nothing new: then the page is taken for
dead. The game goes on as if there were none, with its own pictures, and asks for the controllers past the page */
enum { ANSWERS_WITHIN = 1500 };       /* milliseconds: the slowest first pictures of a living Guide came 120 to 290 ms apart (the kit's measurement) */
static volatile bool open, dead;
static volatile uint32_t drawn_anew;  /* how many of the system's orders were new ones */
bool guide_is_open(void) { return open; }
bool guide_is_dead(void) { return dead; }

static void still_alive(void)
{
	static uint32_t held_before, pressed_at, anew_then;
	const uint32_t held = pads_raw_buttons(), now = (uint32_t)(__builtin_ppc_get_timebase() / 49875) | 1;

	if (held & ~held_before && !pressed_at)
		pressed_at = now, anew_then = drawn_anew;
	held_before = held;
	if (drawn_anew != anew_then)
		pressed_at = 0;
	if (!pressed_at || now - pressed_at < ANSWERS_WITHIN)
		return;
	pressed_at = 0;
	dead = true;
	line("behind: the system's own page is dead: it answers no button. The game goes on without it");
	ours_give_way(false);
}

/* The display's interrupt, twice a picture. Ours looks at the display itself and needs none, but the system's page does not go on without a program that takes it */
static volatile uint32_t interrupts;
static void interrupted(uint32_t source, void *context)
{
	(void)source, (void)context;
	interrupts++;
}

/* chip.c, once the display shows ours: what the system has to know of our pictures. Without it, it takes them for 640 by 480 (the kit's measurement) */
void guide_begins(volatile uint32_t *system_mark)
{
	struct { uint16_t front[2], output[2]; uint32_t left, top, right, bottom, scaled[2], filters[8]; } about = { .front = { WIDTH, HEIGHT }, .right = WIDTH, .bottom = HEIGHT };

	_Static_assert(sizeof about == 64, "the system copies 64 bytes");
	mark = system_mark;
	VdSetGraphicsInterruptCallback(interrupted, NULL);
	can = xsdk_display_output(&about.scaled[0], &about.scaled[1]) && xsdk_display_plan(WIDTH, HEIGHT, WIDTH, &ours);
	if (!can)
	{
		line("behind: the system's own pictures cannot be shown over ours on this television: the Guide will not be seen");
		return;
	}
	about.output[0] = (uint16_t)about.scaled[0];
	about.output[1] = (uint16_t)about.scaled[1];
	VdCallGraphicsNotificationRoutines(ABOUT_THE_DISPLAY, &about);
}

uint32_t behind_guide(void)
{
	static bool was;
	const bool is = xsdk_system_ui_open();

	if (is != was)
	{
		line("behind: the system's own page is %s; %u of its pictures shown so far", is ? "open" : "closed", (unsigned)shown_so_far);
		ours_give_way(is);
		if (!is)
			chip_colours();      /* (it fades itself in by the table that every colour goes through) */
		was = is;
		open = is;
		dead = false;
	}
	if (is && !dead)
		still_alive();
	return is && !dead;
}

void behind_over(struct door_over *over)
{
	static XsdkTexture front;
	static uint32_t last_orders, last_words;
	uint32_t system[SYSTEM_WORDS] = { 0 }, value = 0, fetch[6];
	uint32_t address = (uint32_t)over->picture, format = FORMAT_8888, colours = COLOURS_RGB, width = WIDTH, height = HEIGHT;

	over->drawn = over->shown = 0;
	if (!can || dead)
		return;
	if (!front.fetch[0] && !NT_SUCCESS(xsdk_texture_init(&front, XSDK_FORMAT_B8G8R8A8, WIDTH, HEIGHT, 1, true)))
	{
		can = false;
		return;
	}
	memcpy(fetch, front.fetch, sizeof fetch);
	fetch[1] |= address;
	VdGetSystemCommandBuffer(system, &value);
	VdSwap(over->room, fetch, mark, system, value, &address, &format, &colours, &width, &height);
	over->drawn = system[ORDERS] && system[ORDER_WORDS];
	if (over->drawn && (system[ORDERS] != last_orders || system[ORDER_WORDS] != last_words))
		drawn_anew++;
	last_orders = system[ORDERS], last_words = system[ORDER_WORDS];
	if (!over->drawn || address == (uint32_t)over->picture || format != FORMAT_8888 || colours != COLOURS_RGB)
		return;
	if (theirs.width != width || theirs.height != height)
	{
		(void)xsdk_display_plan(width, height, (width + 31) & ~31u, &theirs);
		line("behind: the system shows a picture of its own, %u by %u, at %08x", (unsigned)width, (unsigned)height, (unsigned)MmGetPhysicalAddress((const void *)address));
	}
	over->shown = MmGetPhysicalAddress((const void *)address);
	shown_so_far++;
}

/* a test's (HALO_XSDK_PAGE): the same page as the system's own questions, without a hand at a button */
void behind_page(uint32_t open)
{
	(void)open;
}

void behind_size(uint32_t system)
{
	const DisplaySize *const size = system ? &theirs : &ours;
	uint32_t i;

	if (!can)   /* (nothing was planned: the numbers would be zeros, and the screen black for good) */
		return;
	chip_registers[SCALER_LOCK] = 0x10000;
	for (i = 0; i < DISPLAY_SCALER_REGISTERS; i++)
		chip_registers[scaler[i]] = size->scaler[i];
	chip_registers[SCALER_LOCK] = 0;
	chip_registers[SURFACE_WIDTH_TOO] = chip_registers[SURFACE_WIDTH] = chip_registers[SURFACE_RIGHT] = size->pitch;
	chip_registers[SURFACE_BOTTOM] = size->height;
}
