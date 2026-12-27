/*
SOUND_WAITS.C

Halo 360 FPS (2026-12-22; "every sound asked for is found and heard within a step"): a sound whose
data is not in memory waits for the drive. A shot or a blow is left out after a tenth of a second, for it would be heard apart from what
made it; a spoken line comes when it comes (sound_manager.c, prioritize_sounds). How often either happens is said in one line every ten
seconds, and the sound that waited longest is named. HALO_SOUND_LATE_LOG=1 has a line for each of them.
*/

#include "cseries.h"
#include "cseries/cseries_windows.h"
#include "tag_files/tag_files.h"
#include "sound_waits.h"

void platform_log(char const *format, ...);

#define LINE_MS 10000
#define STEP_MS 33                 /* a step of the game: what is heard within one is heard at once */

static struct
{
	unsigned long begun, waited, over_a_step, left_out;
	unsigned long longest_ms;
	char longest[96], left_out_last[96];  /* names, for the level may be another by the time of the line */
	unsigned long line_at;
} waits;

static void keep_name(char *name, long definition_index)
{
	csstrncpy(name, tag_get_name(definition_index), sizeof(waits.longest) - 1);   /* (its last byte stays 0) */
}

void sound_waits_begun(void)
{
	waits.begun++;
}

void sound_waits_waited(
	long definition_index,
	unsigned long milliseconds)
{
	waits.waited++;
	waits.over_a_step += milliseconds > STEP_MS;
	if (milliseconds >= waits.longest_ms)
	{
		waits.longest_ms = milliseconds;
		keep_name(waits.longest, definition_index);
	}
}

void sound_waits_left_out(
	long definition_index)
{
	waits.left_out++;
	keep_name(waits.left_out_last, definition_index);
}

void sound_waits_line(void)
{
	const unsigned long now = system_milliseconds();

	if (now - waits.line_at < LINE_MS)
		return;
	if (waits.begun || waits.left_out)
		platform_log("sounds: %lu begun; %lu waited for the drive, %lu of them over a step, the longest %lu ms (%s); %lu left out, the drive "
			"too late (%s)", waits.begun, waits.waited, waits.over_a_step, waits.longest_ms, waits.waited ? waits.longest : "-",
			waits.left_out, waits.left_out ? waits.left_out_last : "-");
	waits.begun = waits.waited = waits.over_a_step = waits.left_out = waits.longest_ms = 0;
	waits.line_at = now;
}
