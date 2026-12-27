/*
XENON_MATH.C

Halo 360 FPS, the Xbox 360 build: square roots by the processor's own
instructions.

The C library's sqrt() and sqrtf() work the root out bit by bit in software
(newlib's __ieee754_sqrt): 5% of the vehicle level's game time in the first
profile on the console (2026-11-30). The console's processor has fsqrt and
fsqrts (checked there the same day: they run, and give the correctly rounded
results, so the game's numbers do not change). These two functions take the
library's place at link time. The game is built without the compiler's
built-in functions (-ffreestanding), so its calls stay calls.
*/

double sqrt(double x)
{
	double root;

	__asm__("fsqrt %0, %1" : "=f"(root) : "f"(x));
	return root;
}

float sqrtf(float x)
{
	float root;

	__asm__("fsqrts %0, %1" : "=f"(root) : "f"(x));
	return root;
}

/* Absolute values the same way (2026-12-01): the C library's fabs() takes the
number apart through memory (1.8 ms of a game tick in the profile on the
vehicle level); the processor's fabs instruction clears the sign bit and
nothing else, as the library's does, for every value (zeros, infinities and not-a-numbers included; the two compared bit for bit on an emulated PowerPC).
*/
#undef fabs    /* (xbox360/system/xenon_builtins.h: these are the functions themselves) */
#undef fabsf
double fabs(double x)
{
	double magnitude;

	__asm__("fabs %0, %1" : "=f"(magnitude) : "f"(x));
	return magnitude;
}

float fabsf(float x)
{
	float magnitude;

	__asm__("fabs %0, %1" : "=f"(magnitude) : "f"(x));
	return magnitude;
}
