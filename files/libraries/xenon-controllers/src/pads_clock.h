/* The processor's time base, its low word: 49.875 million ticks a second, round once in 86 seconds. Differences of two times
   are right as long as less than that lies between them; "is it over yet" by the sign of a difference only for 43 seconds. */
#pragma once
#include <stdint.h>

#define PADS_TICKS_PER_MS 49875u

#ifdef PADS_TEST
uint32_t pads_test_ticks(void);   /* the test's own clock */
static inline uint32_t pads_ticks(void) { return pads_test_ticks(); }
#else
static inline uint32_t pads_ticks(void)
{
	uint32_t ticks;

	__asm__ volatile("mftbl %0" : "=r"(ticks));
	return ticks;
}
#endif
