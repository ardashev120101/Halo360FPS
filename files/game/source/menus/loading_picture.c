/*
LOADING_PICTURE.C

port (Halo 360 FPS, 2026-12-25): what the light of the loading screen (source/interface/progress_bar.c) goes over when the player has no maps\loading.tga.

No disc has that file: the picture is inside the retail default.xbe, and importing a disc's image writes it beside the maps (game/source/platform/files/xiso.c). To a
console the level files are copied by hand, and nobody makes the file then. The light went over black: a new owner chose a difficulty and saw not one lit
pixel for the 44 seconds in which the first level is unpacked. So:
  - the disc's default.xbe beside the level files is enough: the picture is taken out of it at the next start, and kept;
  - without that a picture of our own is there.
*/

#include "cseries/cseries.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <xtl.h>

#include "loading_picture.h"

#define PICTURE_WIDTH 320
#define PICTURE_HEIGHT 240
#define XBE_BYTES_MOST (16UL * 1024 * 1024)   /* the game's own has 3 or 4 MB */

void platform_log(char const *format, ...);
int xiso_loading_picture(unsigned char const *xbe, unsigned long size, unsigned char *tga);   /* game/source/platform/files/xiso.h */

/* runs of 4-bit greys, the top row first: the grey in the low nibble, the run's length in the high one */
static unsigned char const our_picture[] =
{
#include "loading_picture.inc"
};

void loading_picture_ours(
	unsigned char *tga)
{
	unsigned long run, pixel = 0;

	memset(tga, 0, LOADING_PICTURE_FILE_BYTES);
	tga[2] = 2;
	tga[12] = PICTURE_WIDTH & 0xFF, tga[13] = PICTURE_WIDTH >> 8;
	tga[14] = PICTURE_HEIGHT & 0xFF, tga[15] = PICTURE_HEIGHT >> 8;
	tga[16] = 24;
	for (run = 0; run < sizeof(our_picture); run++)
	{
		int length = our_picture[run] >> 4;

		for (; length && pixel < PICTURE_WIDTH * PICTURE_HEIGHT; length--, pixel++)
			memset(tga + 18 + ((PICTURE_HEIGHT - 1 - pixel / PICTURE_WIDTH) * PICTURE_WIDTH + pixel % PICTURE_WIDTH) * 3, (our_picture[run] & 0x0F) << 4, 3);
	}

	return;
}

/* the whole of a file into memory of its own (freed by the caller), or NULL */
static unsigned char *file_whole(
	char const *path,
	unsigned long *size)
{
	HANDLE file = CreateFileA(path, GENERIC_READ, 0, NULL, OPEN_EXISTING, 0, NULL);
	unsigned char *bytes = NULL;
	unsigned long read = 0;

	if (file == INVALID_HANDLE_VALUE)
		return NULL;
	*size = GetFileSize(file, NULL);
	if (*size && *size <= XBE_BYTES_MOST && (bytes = malloc(*size)) != NULL && (!ReadFile(file, bytes, *size, &read, NULL) || read != *size))
	{
		free(bytes);
		bytes = NULL;
	}
	CloseHandle(file);

	return bytes;
}

/* whole or not at all: one cut short would be refused at every load */
static boolean file_keep(
	char const *path,
	unsigned char const *bytes,
	unsigned long size)
{
	HANDLE file = CreateFileA(path, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, 0, NULL);
	unsigned long written = 0;
	boolean good;

	if (file == INVALID_HANDLE_VALUE)
		return FALSE;
	good = WriteFile(file, bytes, size, &written, NULL) && written == size;
	CloseHandle(file);
	if (!good)
		DeleteFileA(path);

	return good;
}

void loading_picture_take(
	char const *map_directory)
{
	char kept[64], xbe_path[64];
	unsigned char *xbe, *tga;
	unsigned long size = 0;

	snprintf(kept, sizeof(kept), "z%sloading.tga", map_directory + 1);
	if (GetFileAttributesA(kept) != (unsigned long)-1)
		return;
	snprintf(xbe_path, sizeof(xbe_path), "d%sdefault.xbe", map_directory + 1);
	xbe = file_whole(xbe_path, &size);
	if (!xbe)
		return;
	tga = malloc(LOADING_PICTURE_FILE_BYTES);
	if (tga && xiso_loading_picture(xbe, size, tga))
		platform_log("loading screen: its picture is taken out of maps/default.xbe%s", file_keep(kept, tga, LOADING_PICTURE_FILE_BYTES) ? "" : ", but could not be kept");
	else
		platform_log("loading screen: maps/default.xbe has no picture this game knows (%lu bytes)", size);
	free(tga);
	free(xbe);

	return;
}
