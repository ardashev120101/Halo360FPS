/*
CULL_FAST.C

Halo 360 FPS experiment (2026-12-08): the settings, the
check and the capture for cull_fast.h's box-against-planes tests in
render_frustum_cube_visible and structure_culling_box_test. Console only
(HALO_XENON); the other builds compile nothing here.

Settings (./xenon.txt), all off unless set:

HALO_XENON_CULL=1   the scalar version (fsel, no branch per corner)
HALO_XENON_CULL=2   the vector version (cull_fast_vmx.c)
*/

#if defined(HALO_XENON)

#include "cseries.h"
#include "game/game.h"
#include "cull_fast_game.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>

int cull_fast_flags = -1;

int cull_fast_setup(void)
{
	char const *setting = getenv("HALO_XENON_CULL");
	int flags = 0;

	if (setting && setting[0] == '1')
		flags |= CULL_FAST_SCALAR;
	if (setting && setting[0] == '2')
		flags |= CULL_FAST_VMX;
	printf("cull: HALO_XENON_CULL flags %d (1 scalar, 2 vector, 4 check, 8 capture, 16 touch)\n", flags);
	cull_fast_flags = flags;
	return flags;
}

#endif
