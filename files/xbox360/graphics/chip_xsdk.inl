/* chip_xsdk.inl: the drawing's start inside the Xbox's own system, in the place of libxenon's Xe_Init and edram_init. Part of xbox360/graphics/xgpu.c.

   Without that system a program finds the chip as the loader left it and does everything itself: a reset, the program that reads the orders, the chip's own fast memory tuned to its clock, the television. Here all of that is
   the kernel's and done; ours brings the ring of its orders and the first picture (xbox360/graphics/chip.c), and has the chip's registers at another address. What follows is the same: libxenon's own first orders, which set every
   state that a program of the time expects, and from then on the ring, the lists and the screen's two buffers as they are on libxenon. */
#include "xbox360/door.h"

#define CHIP_REGISTERS 0x7FC80000u
/* (libxenon's xe.c: what the chip writes back lies in one piece) */
#define CHIP_ZONE 0x20000
#define CHIP_READ_AT 0x10000
#define CHIP_FRAME_AT 0x10100
#define CHIP_RING_LOG2 12          /* 0x8000 bytes, in 8 bytes */

void *Xe_pAlloc(struct XenosDevice *device, u32 *phys, int size, int align);
u32 Xe_pRBAlloc(struct XenosDevice *device);
void Xe_pGInit(struct XenosDevice *device);
void Xe_pInvalidateGpuCache(struct XenosDevice *device, int base, int size);
extern void xenon_thread_yield(void), xenon_thread_nap(void);   /* (the game's: a turn for the others of this hardware thread) */

static void chip_register(uint32_t at, uint32_t value)
{
	rput32(at >> 2);
	rput32(value);
}

/* The display takes ours, 1280 by 720, and stretches it to the television itself; for one that gets its lines in two halves (480i, 1080i) the kit has no way yet, and the kernel names another size. Then the screen says what to do:
   the game would be black */
void words_screen_say(unsigned int background, const char *head, const char *words, const char *small);   /* (xbox360/crash/words_screen.h; its way out: xbox360/crash/words.c) */
void words_screen_look(void);
int words_way_out(void);
extern int chip_ours;
/* Halo's loading screen while the game starts (xbox360/start/xenon_loading.c), into the buffer that the display shows; the hand-over to the game's first picture is the ring's, xgpu_ring.inl. Weak: a small program has none */
void xenon_loading_begins(uint32_t *words, int width, int height, int pitch) __attribute__((weak));
static void television_refused(const struct door_chip *chip)
{
	static char small[120];

	snprintf(small, sizeof(small), "The Xbox's picture: %u by %u, ours would be %u by %u.", (unsigned int)chip->output_width, (unsigned int)chip->output_height, (unsigned int)chip->width, (unsigned int)chip->height);
	words_screen_say(0x30180c00u, "Halo cannot start", "Halo needs a picture of 720p or 1080p.\n\nPress A to leave. Then choose one of the two in the Xbox's own settings: Settings, System, Console Settings, Display.", small);
	while (!words_way_out())
	{
		words_screen_look();
		xenon_thread_yield(), xenon_thread_nap();
	}
	door_leave(1);
}

static int chip_start(void)
{
	static struct door_chip chip;
	static struct door_work work;
	u32 zone = 0;
	uint32_t i;
	volatile uint32_t *black = (volatile uint32_t *)seen_address(XGPU_SCREENS);

	memset(xe, 0, sizeof(*xe));
	xe->regs = (void *)CHIP_REGISTERS;
	xe->rb = Xe_pAlloc(xe, &zone, CHIP_ZONE, CHIP_ZONE);
	memset((void *)(uintptr_t)xe->rb, 0, CHIP_ZONE);
	Xe_pSyncFromDevice(xe, xe->rb, CHIP_ZONE);
	/* (the two screen buffers begin black, or the television shows what lay there) */
	for (i = 0; i < 0x800000 / 4; i++)
		black[i] = 0x000000FFu;
	Xe_pSyncFromDevice(xe, black, 0x800000);
	chip = (struct door_chip){ .ring = Xe_pRBAlloc(xe), .ring_log2 = CHIP_RING_LOG2, .read_at = zone + CHIP_READ_AT, .read_block = 6, .screen = XGPU_SCREENS, .narrow = !getenv("HALO_XSDK_WHOLE_RANGE") };
	work = (struct door_work){ .kind = DOOR_CHIP, .with = &chip };
	door_give(&work);
	while (!work.done)
		xenon_thread_yield(), xenon_thread_nap();
	__sync_synchronize();
	printf("xgpu: the chip %s: %u by %u for a television of %u by %u\n", work.result < 0 ? "IS REFUSED" : "is ours", (unsigned int)chip.width, (unsigned int)chip.height, (unsigned int)chip.output_width,
		(unsigned int)chip.output_height);
	chip_ours = work.result >= 0;
	if (work.result >= 0 && (chip.width != 1280 || chip.height != 720))
		television_refused(&chip);
	if (work.result < 0)
		return 0;
	/* a picture's end comes back as its number (libxenon's Xe_Init) */
	chip_register(0x0774, zone + CHIP_FRAME_AT);
	chip_register(0x0770, 0x20033);
	chip_register(0x15e0, 0x1234567);
	Xe_pGInit(xe);
	Xe_pInvalidateGpuCache(xe, 0, 0x20000000);
	xe->clear_stencil_z = 0xffffff00;
	xe->default_fb.ptr = XGPU_SCREENS;
	xe->default_fb.wpitch = 1280 * 4;
	xe->default_fb.width = 1280;
	xe->default_fb.height = 720;
	xe->default_fb.bypp = 4;
	xe->default_fb.base = (void *)(long)XGPU_SCREENS;
	xe->default_fb.format = XE_FMT_BGRA | XE_FMT_8888;
	xe->default_fb.tiled = 1;
	xe->tex_fb = xe->default_fb;
	if (xenon_loading_begins)
		xenon_loading_begins((uint32_t *)(uintptr_t)black, 1280, 720, 1280);
	return 1;
}
