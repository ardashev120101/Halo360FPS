/*
CULL_FAST_GAME.H

Halo 360 FPS experiment (2026-12-08): what render_cameras.c and
structure_culling.c call for cull_fast.h's tests (settings, check, capture:
cull_fast.c). Console only.
*/
#ifndef __CULL_FAST_GAME_H
#define __CULL_FAST_GAME_H

#ifdef HALO_XENON
#include "cull_fast.h"

enum
{
	CULL_FAST_SCALAR = 1,
	CULL_FAST_VMX = 2,
};

/* -1 until the settings are read, then CULL_FAST_ flags (0: the game's own tests only) */
extern int cull_fast_flags;
int cull_fast_setup(void);

/* the fast answer, or -1 */
static __inline__ __attribute__((always_inline)) int cull_fast_answer(int flags, float const *planes, int plane_count, float const *box)
{
	if (flags & CULL_FAST_SCALAR)
	{
		return plane_count == 4 ? cull_fast_scalar(planes, 4, box) : cull_fast_scalar(planes, 6, box);
	}
	if (flags & CULL_FAST_VMX)
	{
		return cull_fast_vmx(planes, plane_count, box);
	}
	return -1;
}
#endif

#endif
