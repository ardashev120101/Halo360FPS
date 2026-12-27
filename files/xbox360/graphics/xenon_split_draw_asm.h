/*
XENON_SPLIT_DRAW_ASM.H

Halo 360 FPS: the few processor registers xenon_split_draw.c uses, apart so that
its hand-over can be run with two threads on the Mac.
*/
#ifndef XENON_SPLIT_DRAW_ASM_H
#define XENON_SPLIT_DRAW_ASM_H

/* a thread's floating-point modes (FPSCR) and vector modes (VSCR: the last word) */
struct processor_modes
{
	unsigned int vscr[4] __attribute__((aligned(16)));
	double fpscr;
};

static inline void modes_read(struct processor_modes *modes)
{
	__asm__ volatile("mffs %0" : "=f"(modes->fpscr));
	__asm__ volatile("mfvscr 0\n\tstvx 0,0,%0" : : "r"(modes->vscr) : "v0", "memory");
}

static inline void modes_set(const struct processor_modes *modes)
{
	__asm__ volatile("mtfsf 0xff, %0" : : "f"(modes->fpscr));
	__asm__ volatile("lvx 0,0,%0\n\tmtvscr 0" : : "r"(modes->vscr) : "v0", "memory");
}

static inline unsigned int hardware_thread(void)
{
	unsigned int id;

	__asm__ volatile("mfspr %0, 1023" : "=r"(id));
	return id;
}

/* the time base's lower half: 49,875 ticks a millisecond */
static inline unsigned long ticks_now(void)
{
	unsigned long ticks;

	__asm__ volatile("mftbl %0" : "=r"(ticks));
	return ticks;
}

#endif
