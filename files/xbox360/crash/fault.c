/* fault.c: the program's own faults. The kernel hands them over on the thread that made them (libraries/xsdk/docs/HARDWARE.md, "How the kernel hands a title its faults"); without this the whole console stands still, says nothing
   and needs a hand at its power (2026-12-25, the game's second start in here).

   - A fraction read or written at an address that is no multiple of four is finished by hand, and the program goes on: xbox360/system/align.c, the same code as in our other program, which counts the places.
   - Everything else is told, to the log and in a try to the Mac: what, where, the registers, the way down the stack. Then a try has the console begin anew, which leads to
     our launcher; a program to play shows a page of words (xbox360/crash/words.c) and, at a button, goes back to who started it: Aurora, or the dashboard. */
#include <stdatomic.h>
#include <stdio.h>
#include <string.h>

#include "xbox360/behind.h"
#include "xsdk/xam.h"

extern uint32_t RtlSetVectoredExceptionHandler(uint32_t first, uint32_t handler);   /* (imports.txt; the kit's probe gave its handler as both) */
extern int xenon_alignment_emulate(uint64_t *registers);
extern void xenon_alignment_report(void);

enum { MISALIGNED = 0x80000002, NO_MEMORY_THERE = 0xC0000005, NO_INSTRUCTION = 0xC000001D, GOES_ON = -1, DEEPEST = 24 };
struct record { uint32_t code, flags, before, address, parameters, parameter[15]; };
struct context { uint32_t flags, msr, address, link; uint64_t count, whole[32]; uint32_t condition, xer; uint64_t fpscr, fraction[32]; };
struct both { struct record *record; struct context *context; };
_Static_assert(offsetof(struct context, whole) == 0x18 && offsetof(struct context, condition) == 0x118 && offsetof(struct context, fraction) == 0x128, "the kernel's own order");

static uint32_t hardware_thread(void)
{
	uint32_t id;

	__asm__ volatile("mfspr %0, 1023" : "=r"(id));
	return id & 7;
}

/* (in the order of libxenon's copy of the registers, which align.c reads: whole numbers, the address at 36, the hardware thread at 39, fractions from 40) */
static bool by_hand(struct context *c)
{
	uint64_t all[72] = { 0 };

	memcpy(all, c->whole, sizeof c->whole);
	memcpy(all + 40, c->fraction, sizeof c->fraction);
	all[36] = c->address;
	all[39] = hardware_thread();
	if (!xenon_alignment_emulate(all))
		return false;
	memcpy(c->whole, all, sizeof c->whole);
	memcpy(c->fraction, all + 40, sizeof c->fraction);
	c->address = (uint32_t)all[36];
	return true;
}

/* may this be read without a second fault? The program, its stacks, and the piece (ground.c) */
static bool readable(uint32_t address)
{
	return !(address & 3) && address >= 0x70000000u && address < 0xE0000000u && MmIsAddressValid((void *)address);
}

/* ---------- the page that a player sees */

extern void door_enter(void (*entry)(void *), void *argument, uint32_t own);   /* (doors.py: into ours) */
static void (*crash_page)(void *crash);
static char report[900];
static uint32_t asked_by;            /* the thread that wants the page: the game's first */

/* (a thread by where the system keeps its record: register 13 is the hardware thread's, 0x100 in it the thread's) */
static uint32_t this_thread(void)
{
	uint32_t pcr;

	__asm__ volatile("mr %0, 13" : "=r"(pcr));
	return *(const volatile uint32_t *)(pcr + 0x100);
}

void behind_crash_page(void (*page)(void *crash)) { crash_page = page; asked_by = this_thread(); }
void behind_rest(uint32_t milliseconds) { xsdk_thread_sleep(milliseconds); }

/* the few numbers that a report needs, as in the other version (crashdump) */
static void reported(const struct record *r, const struct context *c)
{
	int at = snprintf(report, sizeof report, "thread %u, fault %x\npc=%08x lr=%08x address=%08x msr=%08x\n", (unsigned)hardware_thread(), (unsigned)r->code, (unsigned)c->address, (unsigned)c->link,
		(unsigned)(r->parameters > 1 ? r->parameter[1] : 0), (unsigned)c->msr);
	uint32_t frame = (uint32_t)c->whole[1], i;

	for (i = 0; i < 32; i++)
		at += snprintf(report + at, sizeof report - (size_t)at, "r%u=%08x%c", (unsigned)i, (unsigned)c->whole[i], i % 6 == 5 || i == 31 ? '\n' : ' ');
	at += snprintf(report + at, sizeof report - (size_t)at, "callers:");
	for (i = 0; i < 8 && readable(frame); i++)
	{
		const uint32_t next = *(const uint32_t *)frame;

		if (next <= frame || !readable(next) || !readable(next + 4))
			break;
		at += snprintf(report + at, sizeof report - (size_t)at, " %08x", (unsigned)*(const uint32_t *)(next + 4));
		frame = next;
	}
}

static void ends(bool told_whole)
{
	if (told_whole && crash_page)
	{
		static struct door_crash crash;

		crash = (struct door_crash){ .report = report, .first = this_thread() == asked_by };
		door_enter(crash_page, &crash, 0);
	}
	television_let_go();
	XamLoaderTerminateTitle();
	for (;;)
		xsdk_thread_sleep(1000);
}

__attribute__((format(printf, 1, 2))) void line(const char *format, ...)
{
	char words[300];
	va_list more;
	int length;

	va_start(more, format);
	length = vsnprintf(words, sizeof words, format, more);
	va_end(more);
	if (length >= (int)sizeof words)
		length = (int)sizeof words - 1;
	if (length > 0 && words[length - 1] == '\n')
		length--;
	behind_say(words, (uint32_t)length);
}

static void told(const struct record *r, const struct context *c)
{
	const char *const what = r->code == NO_MEMORY_THERE ? "an address where nothing is" : r->code == NO_INSTRUCTION ? "no instruction of a program's" : r->code == MISALIGNED ? "an address that the instruction cannot take" : "another fault";
	uint32_t frame = (uint32_t)c->whole[1], i;

	line("CRASH: %s (%08x) at %08x, called from %08x, on hardware thread %u", what, (unsigned)r->code, (unsigned)c->address, (unsigned)c->link, (unsigned)hardware_thread());
	if (r->parameters)
		line("CRASH: %s %08x", r->code == NO_MEMORY_THERE && r->parameters > 1 ? (r->parameter[0] ? "writing to" : "reading from") : "about", (unsigned)r->parameter[r->parameters > 1 ? 1 : 0]);
	if (readable(c->address))
		line("CRASH: the instruction %08x", (unsigned)*(const uint32_t *)c->address);
	for (i = 0; i < 32; i += 8)
		line("CRASH: r%-2u %08x %08x %08x %08x %08x %08x %08x %08x", (unsigned)i, (unsigned)c->whole[i], (unsigned)c->whole[i + 1], (unsigned)c->whole[i + 2], (unsigned)c->whole[i + 3], (unsigned)c->whole[i + 4],
			(unsigned)c->whole[i + 5], (unsigned)c->whole[i + 6], (unsigned)c->whole[i + 7]);
	line("CRASH: cr %08x xer %08x ctr %08x msr %08x", (unsigned)c->condition, (unsigned)c->xer, (unsigned)c->count, (unsigned)c->msr);
	/* (both kinds of code keep the way back 4 bytes into the caller's frame; the kernel's own keep it 8 before it) */
	for (i = 0; i < DEEPEST && readable(frame); i++)
	{
		const uint32_t next = *(const uint32_t *)frame;

		if (next <= frame || !readable(next) || !readable(next + 4))
			break;
		line("CRASH: from %08x, frame %08x", (unsigned)*(const uint32_t *)(next + 4), (unsigned)next);
		frame = next;
	}
}

static int32_t handed_over(const struct both *both)
{
	static _Atomic uint32_t teller;   /* the thread that tells */
	const uint32_t me = this_thread();
	uint32_t nobody = 0;

	if (both->record->code == (uint32_t)MISALIGNED && by_hand(both->context))
		return GOES_ON;
	if (!atomic_compare_exchange_strong(&teller, &nobody, me))
	{
		if (nobody == me)   /* (a fault in the telling itself: what is told is told) */
			ends(false);
		for (;;)            /* (one crash is enough to tell) */
			xsdk_thread_sleep(1000);
	}
	behind_lines_to_drive(1);
	told(both->record, both->context);
	reported(both->record, both->context);
	xsdk_thread_sleep(700);   /* (both writers have had their time) */
	ends(true);
	return GOES_ON;
}

void faults_are_ours(void)
{
	RtlSetVectoredExceptionHandler((uint32_t)(uintptr_t)handed_over, (uint32_t)(uintptr_t)handed_over);
}

void behind_by_hand_so_far(void) { xenon_alignment_report(); }
