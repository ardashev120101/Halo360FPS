/*
XENON_BUILTINS.H

Halo 360 FPS, the Xbox 360 build with HALO_XENON_BUILTINS=on: read before every
source (-include). The build is "freestanding" (without that switch the
headers of the wrong C library are found: 180 sources fail, tried 2026-12-01),
and a freestanding build has none of the compiler's built-in functions, so
every fabs and every small copy is a call of the C library. The four below
are asked for by name instead: an absolute value becomes the processor's one
instruction, and a copy or fill of a small fixed size is written in line. The
results are the same bit for bit; only where the work is done changes.

The library's own headers are read first, so that their declarations are not
rewritten by the macros.
*/
#ifndef __XENON_BUILTINS_H
#define __XENON_BUILTINS_H
#ifndef __ASSEMBLER__

#include <math.h>
#include <string.h>

#define fabs(x) __builtin_fabs(x)
#define fabsf(x) __builtin_fabsf(x)
#define memcpy(destination, source, size) __builtin_memcpy(destination, source, size)
#define memset(destination, value, size) __builtin_memset(destination, value, size)

#endif
#endif
