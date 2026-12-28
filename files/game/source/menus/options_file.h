/*
OPTIONS_FILE.H

Halo 360 FPS: what the settings pages keep for the console and not for one
player (his are in his profile): the volumes, whether the performance numbers
are shown and where, whether the picture's edges are smoothed, whether internet games are looked for, and the button
layouts of one's own, as the bytes of a small file on the game's drive (options_store.c reads and writes it). Knows
nothing of the game; the bytes are the same on every byte order.
*/
#ifndef HALO_OPTIONS_FILE_H
#define HALO_OPTIONS_FILE_H

enum
{
	/* one sector: written whole or not at all */
	OPTIONS_FILE_SIZE = 512,
	OPTIONS_FILE_VOLUME_MOST = 10,
	/* the layouts of one's own: their number, their names' letters with the
	end's zero (as a profile's), and the actions a layout gives a button to */
	MAXIMUM_OWN_BUTTON_LAYOUTS = 8,
	OWN_BUTTON_LAYOUT_NAME_LENGTH = 12,
	OWN_BUTTON_LAYOUT_ACTIONS = 10,
	/* their numbers begin after every made layout's */
	FIRST_OWN_BUTTON_LAYOUT = 128
};

struct own_button_layout
{
	/* 128 and up; 0: none */
	unsigned char number;
	unsigned char buttons[OWN_BUTTON_LAYOUT_ACTIONS];
	unsigned short name[OWN_BUTTON_LAYOUT_NAME_LENGTH];
};

struct options_file
{
	unsigned char master, music, effects, counter_shown, counter_everywhere;
	/* games on the internet: off until a player turns them on */
	unsigned char internet;
	/* the edges of the 3D picture smoothed: likewise */
	unsigned char edges_smoothed;
	/* the number the next layout made gets, so that a profile never finds
	another layout under the number of one that is gone */
	unsigned char next_layout;
	struct own_button_layout layouts[MAXIMUM_OWN_BUTTON_LAYOUTS];
};

/* what there is before anything was kept (the numbers: while one plays only) */
void options_file_begin(struct options_file *file, int counter_shown);
void options_file_pack(struct options_file const *file, unsigned char *bytes);
/* FALSE (and nothing changed): not such a file, cut short, or damaged */
int options_file_unpack(struct options_file *file, unsigned char const *bytes, long size);

#endif
