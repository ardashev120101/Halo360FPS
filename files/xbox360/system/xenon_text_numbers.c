/*
XENON_TEXT_NUMBERS.C

Halo 360 FPS (2026-12-25): a number with a fraction becomes text, and text such a number, by scratch numbers of each thread's own. The C library
keeps the ones it has used in a list for the next time: one list for the whole program, and no lock round it. Two threads that wrote "%.1f" at
the same moment were handed the same one, and the game died in the library (_Balloc; the address it went to was the text "532"), in a plain line
for the log: on 2026-12-20 and again today. Short of that a number could come out wrong.

The link leads the library's own calls through here (-Wl,--wrap, as for xenon_malloc.c), so this
holds for everybody's printf and scanf, atof and strtod: the game's, the layer's, libxenon's.
*/

#include <reent.h>
#include <stdlib.h>

char *__real__dtoa_r(struct _reent *reent, double number, int mode, int digits, int *point, int *sign, char **end);
double __real__strtod_r(struct _reent *reent, const char *text, char **end);

/* (of the library's record for a thread these two use the scratch numbers and the error, and nothing else) */
static __thread struct _reent own;

#define SCRATCH(everybodys) (&own)

char *__wrap__dtoa_r(struct _reent *reent, double number, int mode, int digits, int *point, int *sign, char **end)
{
	(void)reent;
	return __real__dtoa_r(SCRATCH(reent), number, mode, digits, point, sign, end);
}

double __wrap__strtod_r(struct _reent *reent, const char *text, char **end)
{
	struct _reent *const scratch = SCRATCH(reent);
	const double number = __real__strtod_r(scratch, text, end);

	if (scratch != reent && scratch->_errno)
	{
		reent->_errno = scratch->_errno;
		scratch->_errno = 0;
	}
	return number;
}

double __wrap_strtod(const char *text, char **end)
{
	return __wrap__strtod_r(_REENT, text, end);
}

/* (a thread's last word, still with its own variables: xenon_threads.c. The numbers leave its record before they are given back: at the program's
end a thread is stopped wherever it waits, for the memory's lock too, and comes here once more) */
void xenon_text_numbers_thread_ends(void)
{
	struct _reent last = own;

	_REENT_MP_FREELIST(&own) = NULL;
	_REENT_MP_RESULT(&own) = NULL;
	_REENT_MP_P5S(&own) = NULL;
	_reclaim_reent(&last);
}

