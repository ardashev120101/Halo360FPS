/* xgpu_stall.inl: what the GPU stands on when it does not finish a frame within 5 seconds (2026-12-21).
   Part of xbox360/graphics/xgpu.c, which #includes it: not compiled on its own.

   Until now the log had one line saying so and nothing to find the cause by. Seen in 6 of 14 runs that measure the passes
   (HALO_XENON_PASS_TIMES) and in none of over 100 played without it. The first STALL_SAYS times the chip's own registers go
   into the log, the words of its ring before the place it reads at, and those of the list it is in. Register numbers: the same
   as the Adreno 200's (Mesa, freedreno's registers); the ring's (0x1C5) and the frame mark's (0x1DD) are libxenon's too. */

#define STALL_SAYS 3u
#define STALL_WORDS 8u
#define RING_WORDS (0x8000u / 4u)          /* (xe.c, RINGBUFFER_PRIMARY_SIZE) */

/* eight words a line, each as the memory holds it (what the processor wrote; it is written back before the GPU is told) */
static void stall_words(const char *what, uint32_t physical, int first, int lines)
{
	int line;

	if (physical < 0x1000u || physical >= 0x20000000u)
		return;
	for (line = 0; line < lines; line++)
	{
		const uint32_t at = physical + (uint32_t)(first + line * (int)STALL_WORDS) * 4u;
		const volatile uint32_t *w = (const volatile uint32_t *)seen_address(at & ~3u);

		printf("xgpu: stall: %s %+d at %08x: %08x %08x %08x %08x %08x %08x %08x %08x\n", what, first + line * (int)STALL_WORDS,
			(unsigned int)at, (unsigned int)w[0], (unsigned int)w[1], (unsigned int)w[2], (unsigned int)w[3], (unsigned int)w[4],
			(unsigned int)w[5], (unsigned int)w[6], (unsigned int)w[7]);
	}
}

/* the list the GPU is in, as the ring handed it over: its length in words, or 0 */
static uint32_t stall_list_length(uint32_t base, uint32_t read_at)
{
	const volatile uint32_t *ring = (const volatile uint32_t *)xe->rb_primary;
	uint32_t back;

	for (back = 1; back < RING_WORDS; back++)
	{
		const uint32_t at = (read_at - back) & (RING_WORDS - 1u);

		if (ring[at] == 0xC0013F00u && ring[(at + 1u) & (RING_WORDS - 1u)] == base)
			return ring[(at + 2u) & (RING_WORDS - 1u)];
	}
	return 0;
}

/* The first time, all of it to the drive: halo/stall.bin, for a tool that goes through the orders as the chip does and says
   where they stop making sense, if they do in memory at all (2026-12-22: twice the chip had lost its place in them,
   and the log's few lines could not say where). The registers, the GPU's ring, the ring of the draws' words, libxenon's own.
   A file: "HXST", 1; then pieces: four letters, the GPU's address, the bytes, and those bytes. Big-endian. 8 MB, a third of a
   second, when nothing is drawn any more anyway */
static const void *direct_words_at(uint32_t *bytes);   /* xgpu_direct.inl */

static void stall_piece(FILE *file, const char name[4], const void *start, uint32_t bytes)
{
	uint32_t head[2];

	head[0] = chip_address(start);
	head[1] = bytes;
	fwrite(name, 1, 4, file);
	fwrite(head, 1, sizeof(head), file);
	fwrite(start, 1, bytes, file);
}

static void stall_save(void)
{
	/* (none that a read changes: the microcode's ports, 0x1FA and 0x460, are left out) */
	static const struct { uint16_t from, to; } parts[] = { { 0x1C0, 0x1C8 }, { 0x1DC, 0x1DE }, { 0x1EC, 0x1F8 }, { 0x1FC, 0x200 },
		{ 0x440, 0x45C }, { 0x47E, 0x480 }, { 0x578, 0x580 }, { 0x5C0, 0x5D4 }, { 0xA2C, 0xA34 } };
	static uint32_t values[128][2];
	const void *words;
	uint32_t count = 0, bytes, reg;
	unsigned int part;
	FILE *file;

	for (part = 0; part < sizeof(parts) / sizeof(parts[0]); part++)
		for (reg = parts[part].from; reg < parts[part].to && count < 128u; reg++, count++)
		{
			values[count][0] = reg;
			values[count][1] = xe->regs[reg];
		}
	file = fopen("./stall.bin", "wb");
	if (!file)
	{
		printf("xgpu: stall: halo/stall.bin cannot be written\n");
		return;
	}
	words = "HXST\0\0\0\1";
	fwrite(words, 1, 8, file);
	stall_piece(file, "REGS", values, count * 8u);
	stall_piece(file, "RING", (const void *)(uintptr_t)xe->rb_primary, RING_WORDS * 4u);
	words = direct_words_at(&bytes);
	stall_piece(file, "WORD", words, bytes);
	stall_piece(file, "OWN ", (const void *)(uintptr_t)xe->rb_secondary, 0x400000u);
	fclose(file);
	printf("xgpu: stall: the chip's registers and all its orders are in halo/stall.bin (tools/measure/gpu_stall.py)\n");
}

static void stall_say(const char *where)
{
	static unsigned int said;
	volatile unsigned int *const regs = xe->regs;
	const uint32_t read_at = regs[0x1C4] & (RING_WORDS - 1u), base = regs[0x458], left = regs[0x459];
	const uint32_t physical = base & 0x1FFFFFFCu;
	uint32_t length;

	if (said++ >= STALL_SAYS)
		return;
	printf("xgpu: stall: in %s: waiting for %08x, the last mark is %08x; ring read at %u, written to %u (told %u); status %08x, "
		"command processor %08x, its engine %08x %08x, interrupts %08x\n", where, (unsigned int)xe->frameidx,
		*(volatile unsigned int *)(xe->rb + 0x10100), (unsigned int)read_at, (unsigned int)xe->rb_primary_wptr, regs[0x1C5],
		regs[0x5D0], regs[0x47F], regs[0x1F6], regs[0x1F7], regs[0x1F3]);
	length = stall_list_length(base, read_at);
	printf("xgpu: stall: list %08x, %u of %u words left; list within it %08x, %u left; state list %08x, %u left; queues %08x %08x %08x %08x\n",
		(unsigned int)base, (unsigned int)left, (unsigned int)length, regs[0x45A], regs[0x45B], regs[0x44D], regs[0x44E], regs[0x1FD],
		regs[0x1FE], regs[0x1FF], regs[0x44F]);
	stall_words("the ring", chip_address(xe->rb_primary), (int)(read_at >= 40u ? read_at - 40u : 0u), 7);
	stall_words("the list's beginning", physical, 0, 2);
	if (length > 48u && left && left < length)
		stall_words("the list before the place read", physical, (int)(length - left) - 48, 8);
	if (said == 1u)
		stall_save();
}
