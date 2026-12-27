/*
XENON_STOPPED.C

Halo 360 FPS: when Halo cannot begin, or cannot go on, the screen says why.

The game shows its own errors in a font of the level that is loaded, and the PC's
version in a window. The console had neither before the first level: a drive
without level files left the screen black, one with a level file that had been
copied only in part left it blue, for as long as anybody waited (the published
game's first runs on a console, 2026-12-25; in our own builds the log on the Mac
says it). So the console's letters say it (xbox360/crash/words_screen.h). Whoever puts his own level files to this game
meets these before anything else can go wrong.
*/

#include <stdio.h>
#include <string.h>

#include "xbox360/layer.h"
#include "xbox360/start/xenon_run.h"
#include "xenon_stopped.h"

#define DARK_BLUE 0x30180c00u   /* (as after a crash) */
const char *halo_version_long(void);

#define CANNOT_START "Halo cannot start"
#define HAS_STOPPED "Halo has stopped"

static void stay_with(const char *head, const char *words, const char *messages)
{
	static char small[1400];
	const char *last = messages && strlen(messages) > 1000 ? strchr(messages + strlen(messages) - 1000, '\n') : messages;

	snprintf(small, sizeof(small), "%s\n\n%s", halo_version_long(), last ? last : "");
	xenon_ring_stop();
	printf("halo: stopped: %s. %s\n", head, words);
	words_screen_say(DARK_BLUE, head, words, small);
	for (;;)
	{
		words_screen_look();
		xenon_poll();
	}
}

void xenon_stopped_without_drive(void)
{
	stay_with(CANNOT_START, "The Halo drive was not found.\n\nSwitch the Xbox off, connect the drive and start again.", NULL);
}

void xenon_stopped_by_maps(int of_a_pc)
{
	static char words[500];

	snprintf(words, sizeof(words), "%s\n\nCopy the .map files of your own Xbox disc into %s folder.\n\n%s",
		of_a_pc ? "The level files are those of the PC version. Halo needs the ones of the first Xbox." : xenon_back_words(XENON_WORDS_NO_LEVELS), of_a_pc ? "the same" : "that", xenon_back_words(XENON_WORDS_OUT));
	stay_with(CANNOT_START, words, NULL);
}

void xenon_stopped_by_level(const char *map_name, const char *messages)
{
	static char words[400];

	snprintf(words, sizeof(words), "The level file %s.map could not be read. It is damaged, is missing, or was not copied whole.\n\n%s\n\n%s",
		map_name, xenon_back_words(XENON_WORDS_LEVEL_AGAIN), xenon_back_words(XENON_WORDS_OUT));
	stay_with(HAS_STOPPED, words, messages);
}

void xenon_stopped_without_font(const char *messages)
{
	static char words[400];

	snprintf(words, sizeof(words), "%s\n\nIf it happens again, copy the level files anew: one of them may be damaged.", xenon_back_words(XENON_WORDS_OUT));
	stay_with(HAS_STOPPED, words, messages);
}

void xenon_stopped_by_quit(int code, const char *messages)
{
	static char words[400];

	snprintf(words, sizeof(words), "%s\n\nIf you want to help: take a picture of this screen and send it with a word about what you were doing. (Code %d)", xenon_back_words(XENON_WORDS_OUT), code);
	stay_with(HAS_STOPPED, words, messages);
}
