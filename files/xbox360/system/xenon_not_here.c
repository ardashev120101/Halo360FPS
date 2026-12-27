/*
XENON_NOT_HERE.C (xsdk)

What layer.h asks and this back has not, or not yet: the answer is "not here", as said at each name there. A function that is built moves out of this file.
*/
#include <stdint.h>
#include <stddef.h>
#include <string.h>

#include "xbox360/layer.h"

/* ---------- a test's, of the other back: the profiler, the radar, the blade menu's picture */

void xenon_system_first_tick(void) { }
const char *xenon_system_shot(void) { return NULL; }
void xenon_profile_tick(long tick) { (void)tick; }
void xenon_profile_note(unsigned int which, uint32_t value) { (void)which, (void)value; }
void xenon_profile_frame(uint32_t frame, uint64_t begin, uint64_t end, const uint32_t *values) { (void)frame, (void)begin, (void)end, (void)values; }
void xenon_radar_draw(const float *dots, int count, float min_x, float min_y, float max_x, float max_y, int tick) { (void)dots, (void)count, (void)min_x, (void)min_y, (void)max_x, (void)max_y, (void)tick; }

/* ---------- not here for good: the power, which our own blade menu switches on libxenon. (That menu's files are linked for the letters of the numbers over the picture; the Xbox button is the Guide's) */

void xenon_smc_power_reboot(void) { }
void xenon_smc_power_shutdown(void) { }
