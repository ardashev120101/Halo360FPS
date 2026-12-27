/*
CHANNEL_ROUND.H

Halo 360 FPS (second scan, 2026-12-15):
a colour channel scaled to its byte, rounded to a whole number, for
bitmaps_inlines.h's colours to pixels. The game wrote it (long)rint(value):
on the console a call of the C library's rint, which takes the number apart
through memory, then a conversion (fctiwz, saturating): 0.58 ms a frame in
a30's fight. fctiw does both in one: it rounds in the processor's rounding
mode (the one rint uses, to nearest, ties to even) and saturates as the
conversion does (a NaN gives 0x80000000 either way), so the result is the
same for every value; checked bit for bit on an emulated PowerPC over [-1, 2]
scaled, the halves, NaN, the infinities and 3e9. Other builds, the Mac's reference among
them, keep the C expression.
*/

#ifndef __CHANNEL_ROUND_H
#define __CHANNEL_ROUND_H

static __inline__ long channel_round(
	double value)
{
#if defined(HALO_XENON) && (defined(__PPC__) || defined(__powerpc__))
	/* (the whole number is the register's low word) */
	union
	{
		double register_bits;
		long long word;
	} converted;

	__asm__("fctiw %0, %1" : "=f"(converted.register_bits) : "f"(value));
	return (long)(int)converted.word;
#else
	return (long)__builtin_rint(value);
#endif
}

#endif
