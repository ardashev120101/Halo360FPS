/*
OPTIONS_FILE.C

Halo 360 FPS: the settings pages' file (options_file.h).

  0  "HOPT", the version (1), three bytes free (the builds of 2026-12-24 had
     the screen's size here and behind the sixteenth: nobody reads it any more)
  8  master, music and effects volume, the numbers shown, the next layout's
     number, how many layouts, the numbers shown in films and on the menus
     too, "I" if internet games are looked for (some builds of 2026-12-24 had
     the screen's size here, 0 to 6: that is no "I", so off)
  16 the layouts: number, ten buttons, a byte free, twelve letters of two
     bytes, the higher first
  304 1 if the edges of the 3D picture are smoothed (2026-12-27; nothing before)
  508 a sum over all before it

A later version may put more after the layouts: this one reads what it knows.
*/

#include "options_file.h"

#include <string.h>

/* ---------- constants */

enum
{
	VERSION = 1,
	HEAD = 8,
	LAYOUTS_AT = 16,
	LAYOUT_SIZE = 2 + OWN_BUTTON_LAYOUT_ACTIONS + 2 * OWN_BUTTON_LAYOUT_NAME_LENGTH,
	EDGES_AT = LAYOUTS_AT + MAXIMUM_OWN_BUTTON_LAYOUTS * LAYOUT_SIZE,
	SUM_AT = OPTIONS_FILE_SIZE - 4,
	INTERNET_ON = 'I'
};

static char const magic[] = "HOPT";

typedef char verify_options_file_holds_the_layouts[
	EDGES_AT == 304 && EDGES_AT < SUM_AT ? 1 : -1];

/* ---------- private code */

/* (Fletcher's: bytes changed round give another sum too) */
static unsigned long sum(unsigned char const *bytes, long size)
{
	unsigned long a = 1, b = 0;
	long index;

	for (index = 0; index < size; index++)
	{
		a = (a + bytes[index]) % 65521;
		b = (b + a) % 65521;
	}
	return b << 16 | a;
}

/* ten different buttons that there are, and a name */
static int layout_is_sound(struct own_button_layout const *layout)
{
	unsigned long seen = 0;
	short action;

	if (layout->number < FIRST_OWN_BUTTON_LAYOUT || !layout->name[0] || layout->name[OWN_BUTTON_LAYOUT_NAME_LENGTH - 1])
		return 0;
	for (action = 0; action < OWN_BUTTON_LAYOUT_ACTIONS; action++)
	{
		unsigned char button = layout->buttons[action];

		if ((button > 7 && button != 14 && button != 15) || seen & 1UL << button)
			return 0;
		seen |= 1UL << button;
	}
	return 1;
}

/* ---------- public code */

void options_file_begin(struct options_file *file, int counter_shown)
{
	memset(file, 0, sizeof(*file));
	file->master = file->music = file->effects = OPTIONS_FILE_VOLUME_MOST;
	file->counter_shown = counter_shown != 0;
	file->next_layout = FIRST_OWN_BUTTON_LAYOUT;
}

void options_file_pack(struct options_file const *file, unsigned char *bytes)
{
	unsigned char *out = bytes + LAYOUTS_AT;
	unsigned long check;
	short index, letter;
	unsigned char count = 0;

	memset(bytes, 0, OPTIONS_FILE_SIZE);
	memcpy(bytes, magic, 4);
	bytes[4] = VERSION;
	bytes[8] = file->master;
	bytes[9] = file->music;
	bytes[10] = file->effects;
	bytes[11] = file->counter_shown;
	bytes[12] = file->next_layout;
	for (index = 0; index < MAXIMUM_OWN_BUTTON_LAYOUTS; index++)
	{
		struct own_button_layout const *layout = &file->layouts[index];

		if (!layout->number)
			continue;
		out[0] = layout->number;
		memcpy(out + 1, layout->buttons, OWN_BUTTON_LAYOUT_ACTIONS);
		for (letter = 0; letter < OWN_BUTTON_LAYOUT_NAME_LENGTH; letter++)
		{
			out[2 + OWN_BUTTON_LAYOUT_ACTIONS + 2 * letter] = (unsigned char)(layout->name[letter] >> 8);
			out[3 + OWN_BUTTON_LAYOUT_ACTIONS + 2 * letter] = (unsigned char)(layout->name[letter] & 0xff);
		}
		out += LAYOUT_SIZE;
		count++;
	}
	bytes[13] = count;
	bytes[14] = file->counter_everywhere;
	bytes[15] = file->internet ? INTERNET_ON : 0;
	bytes[EDGES_AT] = file->edges_smoothed != 0;
	check = sum(bytes, SUM_AT);
	for (index = 0; index < 4; index++)
		bytes[SUM_AT + index] = (unsigned char)(check >> (24 - 8 * index));
}

int options_file_unpack(struct options_file *file, unsigned char const *bytes, long size)
{
	struct options_file read;
	unsigned char const *in = bytes + LAYOUTS_AT;
	unsigned long check = 0;
	short index, letter, kept = 0;

	if (size < OPTIONS_FILE_SIZE || memcmp(bytes, magic, 4) || bytes[4] < VERSION)
		return 0;
	for (index = 0; index < 4; index++)
		check = check << 8 | bytes[SUM_AT + index];
	if (check != sum(bytes, SUM_AT))
		return 0;
	options_file_begin(&read, bytes[11]);
	/* (sound as a whole, so its values are what a build wrote: but another
	build may know more of them) */
	if (bytes[8] <= OPTIONS_FILE_VOLUME_MOST) read.master = bytes[8];
	if (bytes[9] <= OPTIONS_FILE_VOLUME_MOST) read.music = bytes[9];
	if (bytes[10] <= OPTIONS_FILE_VOLUME_MOST) read.effects = bytes[10];
	if (bytes[12] >= FIRST_OWN_BUTTON_LAYOUT) read.next_layout = bytes[12];
	/* (nothing there in a file from before 2026-12-24) */
	read.counter_everywhere = bytes[14] != 0;
	read.internet = bytes[15] == INTERNET_ON;
	read.edges_smoothed = bytes[EDGES_AT] == 1;
	for (index = 0; index < bytes[13] && index < MAXIMUM_OWN_BUTTON_LAYOUTS; index++, in += LAYOUT_SIZE)
	{
		struct own_button_layout *layout = &read.layouts[kept];

		layout->number = in[0];
		memcpy(layout->buttons, in + 1, OWN_BUTTON_LAYOUT_ACTIONS);
		for (letter = 0; letter < OWN_BUTTON_LAYOUT_NAME_LENGTH; letter++)
			layout->name[letter] = (unsigned short)(in[2 + OWN_BUTTON_LAYOUT_ACTIONS + 2 * letter] << 8 | in[3 + OWN_BUTTON_LAYOUT_ACTIONS + 2 * letter]);
		if (layout_is_sound(layout))
			kept++;
		else
			memset(layout, 0, sizeof(*layout));
	}
	*file = read;
	return 1;
}
