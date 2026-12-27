/*
XENON_DRAWOPT.C

Halo 360 FPS experiment "drawopt" (2026-12-16): the setting HALO_XENON_DRAWOPT and the one function of it
that uses the vector unit (xenon_drawopt.h has the bits). As xenon_drawfast.c: built for the console, the
function carries a target attribute so it uses the vector unit in either build, and uses only integer
vector instructions the Xbox 360's unit has (vsubuhm, vperm, lvsl: no vmul*, vmsum*, vsum*).

Also compiled into a test of its own (DRAWOPT_TEST), on an emulated PowerPC.
*/

#if defined(HALO_XENON) || defined(DRAWOPT_TEST)

#include "xenon_drawopt.h"

typedef unsigned short do_v8u16 __attribute__((vector_size(16)));
typedef unsigned char do_v16u8 __attribute__((vector_size(16)));
typedef int do_v4i __attribute__((vector_size(16)));

#define DO_VMX __attribute__((target("altivec"), noinline))

#ifndef DRAWOPT_TEST
#include <stdlib.h>

void platform_log(const char *format, ...);

long xenon_drawopt_bits = -1;

long xenon_drawopt_read(void)
{
	const char *setting = getenv("HALO_XENON_DRAWOPT");
	long bits = setting && setting[0] ? atol(setting) : XENON_DO_DEFAULT;

	/* (8, immediate-mode written registers, was dropped: asked for, it does nothing) */
	if (bits < 0)
		bits = 0;
	bits &= ~8L;
	platform_log("xenon: drawopt %ld%s (HALO_XENON_DRAWOPT: 1 index ranges from the game's thread, 2 batch lines read "
		"ahead, 4 key hash without multiplies, 16 decal texture coordinates, 32 check; default %d, 0 off)", bits,
		setting && setting[0] ? "" : " (the default)", (int)XENON_DO_DEFAULT);
	xenon_drawopt_bits = bits;
	return bits;
}
#endif

DO_VMX void xenon_do_rebase(unsigned short *out, const unsigned short *in, unsigned long count, unsigned long minimum)
{
	unsigned long index = 0;

	/* the first ones a word at a time, until out is at a 16-byte boundary */
	while (index < count && ((unsigned long)(out + index) & 15))
	{
		out[index] = (unsigned short)(in[index] - minimum);
		index++;
	}
	if (count - index >= 8)
	{
		unsigned short low = (unsigned short)minimum;
		do_v8u16 take = { low, low, low, low, low, low, low, low };
		const unsigned short *from = in + index;
		/* (in's bytes from 'from' on, as two aligned blocks permuted: lvsl gives the permutation) */
		do_v16u8 order = (do_v16u8)__builtin_altivec_lvsl(0, from);

		for (; count - index >= 8; index += 8, from += 8)
		{
			/* the aligned blocks holding from[0] and from[7] (one block when from is aligned, so that no block
			past the last index's is read) */
			do_v8u16 block = *(const do_v8u16 *)((unsigned long)from & ~15UL);
			do_v8u16 next = *(const do_v8u16 *)((unsigned long)(from + 7) & ~15UL);
			do_v8u16 words = (do_v8u16)__builtin_altivec_vperm_4si((do_v4i)block, (do_v4i)next, order);

			*(do_v8u16 *)(out + index) = words - take;   /* (vsubuhm) */
		}
	}
	for (; index < count; index++)
		out[index] = (unsigned short)(in[index] - minimum);
}

#endif
