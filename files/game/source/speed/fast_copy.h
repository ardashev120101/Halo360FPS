/*
FAST_COPY.H

Halo 360 FPS (2026-12-22): clears and copies that use what the
console's processor has for them. Elsewhere they are the C library's.

A large clear costs what its lines cost to be read before they are overwritten (270 to 317 cycles each, measured): dcbz makes a
line of zeros without reading it. A copy waits for its source, line after line: asked for ahead (dcbt), all but the first are on
their way while it is awaited; and 16 bytes go at a time in place of 4.

Only for the program's own memory (its data, its heap, its stacks): dcbz on memory that is not cached stops the program.
*/

#ifndef __FAST_COPY_H__
#define __FAST_COPY_H__
#pragma once

/* (the compiler's names of the C library's two: cseries.h gives "memcpy" to csmemcpy, which comes here) */
#if defined(HALO_XENON) || defined(FAST_COPY_TEST)
#include <altivec.h>

#define FAST_LINE 128ul
#define FAST_ASK_AHEAD (8 * FAST_LINE)
#ifndef FAST_CLEAR_LINE    /* (the test's own: the processor it runs on clears 32 bytes) */
#define FAST_CLEAR_LINE(at) __asm__ volatile("dcbz 0,%0" : : "r"(at) : "memory")
#endif
#ifndef FAST_ASK           /* (the test's own: it looks at each place asked for) */
#define FAST_ASK(at) __asm__ volatile("dcbt 0,%0" : : "r"(at))
#endif

/* a walk over records that lie one behind the other, at one of them: the line four on is asked for, or, when a record is more than
a line, the beginning of the fourth record on; none from the end on. Nobody waits for it: it is there when the walk is */
static __inline__ void fast_ask_ahead(void const *record, long size, void const *end)
{
	unsigned char const *const at = (unsigned char const *)record + 4 * (size > (long)FAST_LINE ? size : (long)FAST_LINE);

	if (at < (unsigned char const *)end)
		FAST_ASK(at);
}

/* zeros: the lines that lie wholly inside at once, what is before the first and behind the last as ever (other threads' numbers
may share those) */
static __inline__ void fast_clear(void *to, unsigned long size)
{
	unsigned char *at = to, *const end = at + size;
	unsigned long const before = -(unsigned long)at & (FAST_LINE - 1);

	if (size < 3 * FAST_LINE)
	{
		__builtin_memset(at, 0, size);
		return;
	}
	if (before)
		__builtin_memset(at, 0, before);
	for (at += before; (unsigned long)(end - at) >= FAST_LINE; at += FAST_LINE)
		FAST_CLEAR_LINE(at);
	if (at != end)
		__builtin_memset(at, 0, (unsigned long)(end - at));
}

/* a copy whose two places do not overlap. Below 48 bytes finding out how they lie costs more than it saves */
static __inline__ void *fast_copy(void *to, void const *from, unsigned long size)
{
	unsigned char *out = to;
	unsigned char const *in = from;
	unsigned long left = size, ask;

	if (size < 48 || (((unsigned long)to | (unsigned long)from) & 3))
		return __builtin_memcpy(to, from, size);
	/* (every line of a short one at once, the first eight of a long one; never one behind its end) */
	for (ask = FAST_LINE; ask < size && ask < FAST_ASK_AHEAD; ask += FAST_LINE)
		FAST_ASK(in + ask);
	/* (words, until the target lies on 16 bytes) */
	for (; (unsigned long)out & 15; out += 4, in += 4, left -= 4)
		*(unsigned int *)out = *(unsigned int const *)in;
	if (!((unsigned long)in & 15))
	{
		for (; left >= 64; out += 64, in += 64, left -= 64)
		{
			const __vector unsigned char a = vec_ld(0, in), b = vec_ld(16, in), c = vec_ld(32, in), d = vec_ld(48, in);

			if (left > FAST_ASK_AHEAD)
				FAST_ASK(in + FAST_ASK_AHEAD);
			vec_st(a, 0, out);
			vec_st(b, 16, out);
			vec_st(c, 32, out);
			vec_st(d, 48, out);
		}
		for (; left >= 16; out += 16, in += 16, left -= 16)
			vec_st(vec_ld(0, in), 0, out);
	}
	else
	{
		const __vector unsigned char turn = vec_lvsl(0, in);
		__vector unsigned char a = vec_ld(0, in);

		/* (15: the last 16 bytes read never lie behind the source's last byte's own 16) */
		for (; left >= 64; out += 64, in += 64, left -= 64)
		{
			const __vector unsigned char b = vec_ld(15, in), c = vec_ld(31, in), d = vec_ld(47, in), e = vec_ld(63, in);

			if (left > FAST_ASK_AHEAD)
				FAST_ASK(in + FAST_ASK_AHEAD);
			vec_st(vec_perm(a, b, turn), 0, out);
			vec_st(vec_perm(b, c, turn), 16, out);
			vec_st(vec_perm(c, d, turn), 32, out);
			vec_st(vec_perm(d, e, turn), 48, out);
			a = e;
		}
		for (; left >= 16; out += 16, in += 16, left -= 16)
		{
			const __vector unsigned char b = vec_ld(15, in);

			vec_st(vec_perm(a, b, turn), 0, out);
			a = b;
		}
	}
	for (; left >= 4; out += 4, in += 4, left -= 4)
		*(unsigned int *)out = *(unsigned int const *)in;
	for (; left; left--)
		*out++ = *in++;
	return to;
}
#else
static __inline__ void fast_clear(void *to, unsigned long size) { __builtin_memset(to, 0, size); }
static __inline__ void *fast_copy(void *to, void const *from, unsigned long size) { return __builtin_memcpy(to, from, size); }
static __inline__ void fast_ask_ahead(void const *record, long size, void const *end) { (void)record, (void)size, (void)end; }
#endif

#endif // __FAST_COPY_H__
