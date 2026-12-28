/*
OPTIONS_STORE.C

Halo 360 FPS: the console's own settings (options_store.h). The volumes are
the port's settings (audio.volume and the two beside it), which the sound
reads again when one changes; the console has its config.toml in memory only,
so what is kept there is the file here.
*/

#include "cseries.h"
#include "errors.h"
#include "online/internet_games.h"
#include "tag_files/files.h"
#include "options_file.h"
#include "options_pages.h"
#include "options_store.h"
#include "options_writer.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int config_write(char const *name, char const *value);
double config_real(char const *name);
void platform_log(char const *format, ...);

/* ---------- constants */

#define KEPT_FILE "z:\\options.sav"

/* ---------- globals */

static struct
{
	boolean begun;
	/* whether the numbers are shown now, and in films and on the menus' pages
	too, also where a page only tries it; what of it is kept is in the file, as
	with the volumes */
	boolean counter_shown, counter_everywhere;
	/* likewise whether the edges of the 3D picture are smoothed */
	boolean edges_smoothed;
	struct options_file file;
	/* what is kept of the volumes and the numbers; until anything is, what the
	game began with (the file has the loudest volumes then, whatever is set).
	And the screen's size, which is in no file: at each start the game comes up
	in whatever the console is set to, and it puts another on only when a player
	chooses one (2026-12-24) */
	struct options_values kept;
} store;

/* ---------- private code */

/* as the setting has it: 0 to 1, or what a config.toml says beyond */
static unsigned char volume_read(char const *setting)
{
	double volume = config_real(setting) * OPTIONS_VOLUME_MOST + 0.5;

	return (unsigned char)(volume < 0.0 ? 0.0 : volume > OPTIONS_VOLUME_MOST ? OPTIONS_VOLUME_MOST : volume);
}

static void volume_write(char const *setting, unsigned char volume)
{
	char text[8];

	if (volume_read(setting) == volume)
		return;
	snprintf(text, sizeof(text), "%d.%d", volume / OPTIONS_VOLUME_MOST, volume % OPTIONS_VOLUME_MOST);
	config_write(setting, text);
}

static void counter_show(boolean shown)
{
	store.counter_shown = shown != 0;
#ifndef HALO_XENON
	/* (the port's own counter: the console's drawing layer has the panel) */
	{
		int config_boolean(char const *name);
		int config_write_boolean(char const *name, int value);

		if (!config_boolean("display.show_fps") != !shown)
			config_write_boolean("display.show_fps", shown);
	}
#endif
}

static void edges_smooth(boolean smoothed)
{
	store.edges_smoothed = smoothed != 0;
#ifndef HALO_XENON
	/* (the port's own passes: the first of them. The console has one of its own, xbox360/graphics/xenon_d3d_smooth.inl) */
	{
		char const *config_string(char const *name);

		if (!strcmp(config_string("display.anti_aliasing"), "off") == (smoothed != 0))
			config_write("display.anti_aliasing", smoothed ? "fxaa" : "off");
	}
#endif
}

/* (beside the game: options_writer.h) */
static void file_keep(void)
{
	unsigned char bytes[OPTIONS_FILE_SIZE];
	char said[OPTIONS_WRITER_SAID];

	options_file_pack(&store.file, bytes);
	snprintf(said, sizeof(said), "options menu: volumes %d %d %d, the numbers %s, edges %s, internet games %s", store.file.master, store.file.music, store.file.effects,
		!store.file.counter_shown ? "hidden" : store.file.counter_everywhere ? "shown everywhere" : "shown", store.file.edges_smoothed ? "smoothed" : "as they are",
		store.file.internet ? "on" : "off");
	options_writer_write(KEPT_FILE, bytes, sizeof(bytes), said);
}

static boolean file_read_kept(void)
{
	unsigned char bytes[OPTIONS_FILE_SIZE];
	struct file_reference file;
	boolean read = FALSE;

	if (file_reference_create_from_path(&file, KEPT_FILE, FALSE) && file_exists(&file) &&
		file_open(&file, FLAG(_permission_read_bit)))
	{
		read = file_read(&file, sizeof(bytes), bytes);
		file_close(&file);
	}
	return read && options_file_unpack(&store.file, bytes, sizeof(bytes));
}

/* ---------- public code */

void options_store_begin(void)
{
	char const *numbers = getenv("HALO_XENON_OVERLAY"), *smoothed = getenv("HALO_EDGE_SMOOTHING");
	boolean kept;

	if (store.begun)
		return;
	store.begun = TRUE;
	options_file_begin(&store.file, FALSE);
	kept = file_read_kept();
	/* (a run that asks for the numbers, a test's, has them: 1 everywhere, 2 in
	play only; with 0 it begins as a first start does) */
	if (numbers)
	{
		store.file.counter_shown = numbers[0] == '1' || numbers[0] == '2';
		store.file.counter_everywhere = numbers[0] == '1';
	}
	/* (and one that asks for the edges to be smoothed, or left, the same) */
	if (smoothed)
		store.file.edges_smoothed = smoothed[0] == '1';
#ifndef HALO_XENON
	/* (a PC has the choice in display.anti_aliasing, which knows more ways than this row: what that says goes over the file's, and stays as it is) */
	else
	{
		char const *config_string(char const *name);

		store.file.edges_smoothed = strcmp(config_string("display.anti_aliasing"), "off") != 0;
	}
#endif
	store.counter_shown = store.file.counter_shown;
	store.counter_everywhere = store.file.counter_everywhere;
	edges_smooth(store.file.edges_smoothed);
	if (kept)
	{
		volume_write("audio.volume", store.file.master);
		volume_write("audio.music_volume", store.file.music);
		volume_write("audio.effects_volume", store.file.effects);
		counter_show(store.file.counter_shown);
	}
	options_store_read(&store.kept);
	internet_games_begin();
	platform_log("options menu: %s", kept ? "the volumes, the numbers and the layouts are those kept in " KEPT_FILE :
		"nothing kept yet (" KEPT_FILE ")");
}

void options_store_read(struct options_values *values)
{
	values->master = volume_read("audio.volume");
	values->music = volume_read("audio.music_volume");
	values->effects = volume_read("audio.effects_volume");
	values->counter_shown = store.counter_shown;
	values->counter_everywhere = store.counter_everywhere;
	values->edges_smoothed = store.edges_smoothed;
}

struct options_values const *options_store_kept(void)
{
	return &store.kept;
}

void options_store_try(struct options_values const *were, struct options_values const *are)
{
	if (are->master != were->master)
		volume_write("audio.volume", are->master);
	if (are->music != were->music)
		volume_write("audio.music_volume", are->music);
	if (are->effects != were->effects)
		volume_write("audio.effects_volume", are->effects);
	if (are->counter_shown != were->counter_shown)
		counter_show(are->counter_shown);
	if (are->counter_everywhere != were->counter_everywhere)
		store.counter_everywhere = are->counter_everywhere != 0;
	if (are->edges_smoothed != were->edges_smoothed)
		edges_smooth(are->edges_smoothed);
}

void options_store_keep(struct options_values const *were, struct options_values const *are)
{
	if (are->master == were->master && are->music == were->music && are->effects == were->effects && are->counter_shown == were->counter_shown &&
		are->counter_everywhere == were->counter_everywhere && are->edges_smoothed == were->edges_smoothed)
		return;
	options_store_try(were, are);
	if (are->master != were->master)
		store.file.master = store.kept.master = are->master;
	if (are->music != were->music)
		store.file.music = store.kept.music = are->music;
	if (are->effects != were->effects)
		store.file.effects = store.kept.effects = are->effects;
	if (are->counter_shown != were->counter_shown)
		store.file.counter_shown = store.kept.counter_shown = are->counter_shown;
	if (are->counter_everywhere != were->counter_everywhere)
		store.file.counter_everywhere = store.kept.counter_everywhere = are->counter_everywhere;
	if (are->edges_smoothed != were->edges_smoothed)
		store.file.edges_smoothed = store.kept.edges_smoothed = are->edges_smoothed;
	file_keep();
}

struct options_file *options_store_layouts(void)
{
	return &store.file;
}

void options_store_layouts_keep(void)
{
	file_keep();
}

boolean options_counter_shown(void)
{
	return store.counter_shown;
}

boolean options_counter_everywhere(void)
{
	return store.counter_everywhere;
}

boolean options_edges_smoothed(void)
{
	return store.edges_smoothed;
}

boolean options_internet(void)
{
	return store.file.internet != 0;
}

void options_internet_keep(boolean on)
{
	if (!store.file.internet == !on)
		return;
	store.file.internet = on != 0;
	file_keep();
}
