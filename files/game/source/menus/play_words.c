/*
PLAY_WORDS.C

Halo 360 FPS (2026-12-22; "objectives and hints come at their place"): each objective, hint
and chapter's title a level's scripts put on the screen gets a line in the log, a few dozen in a level:

    words: step 1423: objective 2

The level's route is played on the Mac as the original plays it and on the console, and both must say the same words in the same order.
*/

#include "cseries.h"
#include "play_words.h"

void platform_log(char const *format, ...);
long game_time_get(void);

void play_words(
	char const *kind,
	long index)
{
	platform_log("words: step %ld: %s %ld", (long)game_time_get(), kind, index);
}
