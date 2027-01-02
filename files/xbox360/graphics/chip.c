/* chip.c: the graphics chip from the system's hands into ours, and back. The kernel has it set up (its memory of its own, its clocks, the program that reads the orders): what a program brings is the ring of its orders, and the
   first picture. From there on xbox360/graphics speaks to the chip by its registers, as on libxenon. (The calls: xsdk's own src/gpu.c and src/display.c, whose measurements say why each is there.) */
#include <errno.h>
#include <stdio.h>
#include <string.h>

#include "xbox360/behind.h"
#include "xsdk/display.h"

enum { ENGINES = 0x4F810000 };        /* what D3D passes first (xsdk: src/gpu.c) */
static bool taken;
static volatile uint32_t *asked_by_the_system;   /* where the chip writes how far the system's own orders are done: memory that no cache holds */

static void shut_down(void) { }

/* The table through which every colour goes on its way to the television: 256 places, three numbers of 10 bits in each. The kit fills in a straight line from 0 to 1023, as libxenon does. On 2026-12-25 the menu came out with its
darks black and its lights white, just as if a television that expects 16 to 235 were given 0 to 255 (measured on the logo against the same console on libxenon), and until 0.5.3656 we filled in 64 to 940 for it.
That was wrong (GitHub issue 4, "Gray tint over whole picture"): the system fits the colours to the television itself, behind this table, as the Xbox's setting "Reference Levels" says (the registers 0x18E0 to 0x18EB; 0.927 times the colour
and 8 more on console three, 2027-01-01), and an ordinary game's table goes from 0 to 1023. Ours made them narrow a second time: on an Xbox set to "Standard" black came out as 16 of 255 and white as 234 */
static volatile uint32_t *const chip_registers = (volatile uint32_t *)0x7FC80000;
enum { TABLE_MODE = 0x1921, TABLE_AT = 0x1922, TABLE_PIECES = 0x1924, TABLE_COLOUR = 0x1925, TABLE_MASK = 0x1927, TABLE_CONTROL = 0x1930 };

static void table_told(const char *when)
{
	static const uint8_t places[] = { 0, 1, 8, 16, 32, 64, 96, 128, 160, 192, 224, 235, 255 };
	char line[400];
	int at = snprintf(line, sizeof line, "behind: the picture's table, %s: control %08x, mode %x, in hundredths of 1023 at", when, (unsigned)chip_registers[TABLE_CONTROL], (unsigned)chip_registers[TABLE_MODE]);
	uint32_t i;

	for (i = 0; i < sizeof places; i++)
	{
		uint32_t colour;

		chip_registers[TABLE_AT] = places[i];
		colour = chip_registers[TABLE_COLOUR];
		at += snprintf(line + at, sizeof line - (size_t)at, " %u:%u/%u/%u", (unsigned)places[i], (unsigned)(colour >> 20 & 1023), (unsigned)(colour >> 10 & 1023), (unsigned)(colour & 1023));
	}
	behind_say(line, (uint32_t)at);
	for (i = 0, at = snprintf(line, sizeof line, "behind: offsets of the table's two ends:"); i < 7; i++)
		at += snprintf(line + at, sizeof line - (size_t)at, " %x", (unsigned)chip_registers[TABLE_CONTROL + 1 + i]);
	behind_say(line, (uint32_t)at);
	for (i = 0; i < 2; i++)   /* (the user's settings for the picture: 10, and for a monitor: 15) */
	{
		uint32_t value = 0;
		uint16_t needs = 0;
		const NTSTATUS status = ExGetXConfigSetting(XCONFIG_USER_CATEGORY, i ? 15 : 10, &value, sizeof value, &needs);

		behind_say(line, (uint32_t)snprintf(line, sizeof line, "behind: the console's own setting %d: %08x (status %08x, %u bytes)", i ? 15 : 10, (unsigned)value, (unsigned)status, needs));
	}
}

/* from `first` for black to `last` for white, a straight line between */
static void table_filled(uint32_t first, uint32_t last)
{
	uint32_t i;

	chip_registers[TABLE_CONTROL] = 0;
	chip_registers[TABLE_MODE] = 0;
	chip_registers[TABLE_MASK] = 7;
	chip_registers[TABLE_AT] = 0;
	for (i = 0; i < 256; i++)
	{
		const uint32_t value = first + ((last - first) * i + 127) / 255;

		chip_registers[TABLE_COLOUR] = value << 20 | value << 10 | value;
	}
}

void chip_colours(void)
{
	table_told("as it is now");
	table_filled(0, 1023);
}

int32_t chip_taken(struct door_chip *chip)
{
	uint32_t width, height;   /* (the size that the kit offers: television.c does not go by it) */
	NTSTATUS status;

	if (!asked_by_the_system)
		asked_by_the_system = MmAllocatePhysicalMemoryEx(0, 0x10000, PAGE_READWRITE | PAGE_NOCACHE | MEM_LARGE_PAGES, 0, UINT32_MAX, 0x10000);
	if (!asked_by_the_system)
	{
		errno = ENOMEM;
		return -1;
	}
	*asked_by_the_system = 0;
	if (!VdInitializeEngines(ENGINES, (void *)shut_down, NULL, NULL, NULL))
	{
		errno = EIO;
		return -1;
	}
	taken = true;
	VdInitializeRingBuffer(chip->ring, chip->ring_log2);
	VdEnableRingBufferRPtrWriteBack(chip->read_at, chip->read_block);
	VdSetSystemCommandBufferGpuIdentifierAddress(asked_by_the_system);
	table_told("as the system left it");
	status = xsdk_display_open(XSDK_DISPLAY_720P, &width, &height);
	table_told("ours");
	if (!NT_SUCCESS(status) || !television_shows(chip->screen))
	{
		errno = EIO;
		return -1;
	}
	guide_begins(asked_by_the_system);
	television_sends(&chip->output_width, &chip->output_height);
	return 0;
}

/* (asked before the chip is ours, too: the game wants to know its screen's shape before it draws) */
uint32_t behind_wide(void)
{
	VIDEO_MODE video = { 0 };

	VdQueryVideoMode(&video);
	return video.is_widescreen != 0;
}

void chip_given_back(void)
{
	if (!taken)
		return;
	taken = false;
	television_ends();
	VdSetSystemCommandBufferGpuIdentifierAddress(NULL);
	VdShutdownEngines();
}
