/*
VEC_SWITCH.C

Halo 360 FPS (2026-12-28): vec_switch.h.
*/

#define _POSIX_C_SOURCE 200112L   /* (clock_gettime, which a strict ANSI mode hides in time.h: job_sched.c) */
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#if !(defined(__powerpc__) || defined(__PPC__))
#include <time.h>
#endif

#include "scheduler/job_sched.h"
#include "vec_switch.h"

void platform_log(const char *format, ...);

static char const *const vec_names[VEC_KINDS] = { "bounds", "pose", "boxes" };

unsigned vec_on;
int vec_ready = -1;

/* the groups that HALO_XENON_VEC names, a bit each */
static unsigned vec_named(char const *names)
{
	unsigned named = 0;
	int kind;

	for (kind = 0; names && kind < VEC_KINDS; kind++)
	{
		char const *at = strstr(names, vec_names[kind]);
		size_t length = strlen(vec_names[kind]);

		if (!strcmp(names, "all") || (at && (at == names || at[-1] == ',') && (at[length] == 0 || at[length] == ',')))
			named |= 1u << kind;
	}
#if !(defined(__powerpc__) || defined(__PPC__))
	named = 0;   /* (the vector versions are the 360's alone) */
#endif
	return named;
}

/* (whoever asks first, on any thread; two at once say the same, and the game's own version runs until it is said) */
void vec_setup(void)
{
	vec_on = vec_named(getenv("HALO_XENON_VEC"));
	vec_ready = 1;
}
