/* align: floating-point loads and stores at addresses that are not a multiple
   of four, on the Xbox 360.

   The game was written for the x86, where any address will do, and reads
   floats from packed data (its script engine's stack, for one: the first
   level's first tick stopped there, 2026-11-30). The 360's processor raises
   an alignment exception instead. Here the instruction is carried out by
   hand and the program goes on.

   This costs thousands of cycles each time. It is a net under the game, not
   the answer for code that does it every frame: the places are counted
   (xenon_alignment_report), so that the busy ones can be fixed in the source.

   Handled: lfs lfsu lfd lfdu stfs stfsu stfd stfdu, their indexed forms, and
   stfiwx. Anything else at vector 0x600 is a crash report, as before.

   Inside the Xbox's own system (2026-12-25, xbox360/crash/fault.c, which hands
   over the kernel's copy of the registers in the order used here) the vector is
   the kernel's: ALIGN_NO_VECTOR, and memory lies at other addresses:
   ALIGN_MEMORY(address), whether a program's own may be there. ALIGN_SAY: who
   takes the report's lines, as printf takes them. */
#include <stdio.h>
#include <string.h>
#include <stdint.h>
#ifndef ALIGN_NO_VECTOR
#include <ppc/cache.h>
#endif
#ifndef ALIGN_MEMORY
#define ALIGN_MEMORY(address) ((address) >= 0x80000000u && (address) < 0xA0000000u)
#endif

#ifndef ALIGN_SAY
#define ALIGN_SAY printf
#else
void ALIGN_SAY(const char *format, ...);
#endif

int xenon_alignment_emulate(uint64_t *context);
void xenon_alignment_report(void);

#define PLACES 64
static struct { uint32_t pc; unsigned long count; } places[PLACES];
unsigned long xenon_alignment_traps;

static uint32_t reg(const uint64_t *context, unsigned int number)
{
	return (uint32_t)context[number];
}

int xenon_alignment_emulate(uint64_t *context)
{
	uint32_t pc = (uint32_t)context[36], instruction, address;
	static volatile int inside_by_thread[8];   /* (by hardware thread: several can be in here at once) */
	unsigned int hardware_thread = (unsigned int)context[39] & 7;
#define inside inside_by_thread[hardware_thread]
	unsigned int opcode, target, base, index, extended, place;
	int update = 0, is_store, is_double, is_integer_word = 0;
	uint64_t *fp;

	/* (an alignment exception inside this function is a bug in it, not work
	for it: the crash report) */
	if (inside)
		return 0;
	inside = 1;
#define DONE(result) do { inside = 0; return (result); } while (0)
	if (pc < 0x80000000u || pc >= 0xA0000000u || (pc & 3))
		DONE(0);
	instruction = *(const uint32_t *)pc;
	opcode = instruction >> 26;
	target = (instruction >> 21) & 31;
	base = (instruction >> 16) & 31;
	index = (instruction >> 11) & 31;
	extended = (instruction >> 1) & 1023;
	if (opcode >= 48 && opcode <= 55)
	{
		/* lfs 48, lfsu 49, lfd 50, lfdu 51, stfs 52, stfsu 53, stfd 54, stfdu 55 */
		address = (base ? reg(context, base) : 0) + (uint32_t)(int32_t)(int16_t)(instruction & 0xFFFF);
		update = opcode & 1;
		is_double = (opcode & 2) != 0;
		is_store = opcode >= 52;
	}
	else if (opcode == 31)
	{
		switch (extended)
		{
		case 535: is_store = 0; is_double = 0; break;              /* lfsx */
		case 567: is_store = 0; is_double = 0; update = 1; break;  /* lfsux */
		case 599: is_store = 0; is_double = 1; break;              /* lfdx */
		case 631: is_store = 0; is_double = 1; update = 1; break;  /* lfdux */
		case 663: is_store = 1; is_double = 0; break;              /* stfsx */
		case 695: is_store = 1; is_double = 0; update = 1; break;  /* stfsux */
		case 727: is_store = 1; is_double = 1; break;              /* stfdx */
		case 759: is_store = 1; is_double = 1; update = 1; break;  /* stfdux */
		case 983: is_store = 1; is_double = 0; is_integer_word = 1; break; /* stfiwx */
		default: DONE(0);
		}
		address = (base ? reg(context, base) : 0) + reg(context, index);
	}
	else
		DONE(0);
	if (!ALIGN_MEMORY(address))
		DONE(0);   /* (not the program's memory: a real fault, reported as one) */

	/* The unaligned address is only ever touched as bytes: a floating-point
	instruction on it here would raise the same exception inside its own
	handler, without end (it did, the first time this ran). The saved
	floating-point registers are 64-bit slots, read and written as integers;
	single and double are converted in aligned local variables. */
	fp = &context[40 + target];
	{
		volatile unsigned char *bytes = (volatile unsigned char *)address;
		union { uint64_t bits; double value; } wide;
		union { uint32_t bits; float value; } single;
		unsigned int at;

		if (!is_store)
		{
			if (is_double)
			{
				wide.bits = 0;
				for (at = 0; at < 8; at++)
					wide.bits = (wide.bits << 8) | bytes[at];
			}
			else
			{
				single.bits = 0;
				for (at = 0; at < 4; at++)
					single.bits = (single.bits << 8) | bytes[at];
				wide.value = single.value;
			}
			*fp = wide.bits;
		}
		else
		{
			wide.bits = *fp;
			if (is_integer_word)
				single.bits = (uint32_t)wide.bits;   /* the low word of the register */
			else if (!is_double)
				single.value = (float)wide.value;
			if (is_double)
				for (at = 0; at < 8; at++)
					bytes[at] = (unsigned char)(wide.bits >> (56 - 8 * at));
			else
				for (at = 0; at < 4; at++)
					bytes[at] = (unsigned char)(single.bits >> (24 - 8 * at));
		}
	}
	if (update && base)
		context[base] = address;
	context[36] = pc + 4;

	xenon_alignment_traps++;
	for (place = 0; place < PLACES; place++)
	{
		if (places[place].pc == pc || !places[place].pc)
		{
			places[place].pc = pc;
			places[place].count++;
			break;
		}
	}
	DONE(1);
}

#ifndef ALIGN_NO_VECTOR
extern unsigned char xenon_alignment_stub[], xenon_alignment_stub_end[];

/* puts the handler in the place of libxenon's entry for vector 0x600 */
void xenon_alignment_install(void)
{
	unsigned char *vector = (unsigned char *)0x80000600;
	unsigned int bytes = (unsigned int)(xenon_alignment_stub_end - xenon_alignment_stub);

	memcpy(vector, xenon_alignment_stub, bytes);
	memdcbst(vector, (int)bytes);
	memicbi(vector, (int)bytes);
	printf("align: unaligned floating-point loads and stores are handled (%u bytes at the vector)\n", bytes);
}
#endif

/* the places that trapped, the busiest first, to the log */
void xenon_alignment_report(void)
{
	unsigned int place, shown;

	ALIGN_SAY("align: %lu unaligned floating-point accesses handled so far\n", xenon_alignment_traps);
	for (shown = 0; shown < 8; shown++)
	{
		unsigned int best = PLACES;

		for (place = 0; place < PLACES && places[place].pc; place++)
			if (places[place].count && (best == PLACES || places[place].count > places[best].count))
				best = place;
		if (best == PLACES)
			break;
		ALIGN_SAY("align:   %lu at %08x\n", places[best].count, (unsigned int)places[best].pc);
		places[best].count = 0;   /* (counted afresh for the next report) */
	}
}
