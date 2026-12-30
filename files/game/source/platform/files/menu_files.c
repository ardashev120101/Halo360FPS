/*
MENU_FILES.C

The menus' art, for the D3D textures the game made for it, and the menus
written in XML (halo_menus.h).
*/

#include "halo_menus.h"
#include "platform/graphics/hud_hires.h"
#include "menu_files.h"
#include "platform/system/platform.h"
#include "platform/system/port_config.h"
#include "platform/graphics/xgpu.h"

#include <SDL3/SDL.h>
#include <errno.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define MAXIMUM_ART 1024

/* ---------- the files */

struct menu_file
{
	char *path;
	const unsigned char *data;
	unsigned long size;
	int loaded;
};

static struct menu_file *files;
static long file_count;
static char folder[1024];

static long file_find(const char *path)
{
	long index;

	for (index = 0; index < file_count; index++)
	{
		if (!strcmp(files[index].path, path))
			return index;
	}
	return -1;
}

/* the file's index, or -1 when out of memory (and a loaded file's data is
freed) */
static long file_add(const char *path, const unsigned char *data, unsigned long size, int loaded)
{
	long index = file_find(path);

	if (index < 0)
	{
		struct menu_file *grown = realloc(files, (file_count + 1) * sizeof(*files));
		char *name = strdup(path);

		if (!grown || !name)
		{
			platform_log("menus: out of memory for %s", path);
			if (grown)
				files = grown;
			free(name);
			if (loaded)
				free((void *)data);
			return -1;
		}
		files = grown;
		index = file_count++;
		files[index].path = name;
	}
	else if (files[index].loaded)
	{
		free((void *)files[index].data);
	}
	files[index].data = data;
	files[index].size = size;
	files[index].loaded = loaded;
	return index;
}

static unsigned char *file_read(const char *path, unsigned long *size)
{
	size_t length = 0;
	void *loaded = SDL_LoadFile(path, &length);
	unsigned char *data;

	if (!loaded)
		return NULL;
	data = malloc(length + 1);
	if (data)
		memcpy(data, loaded, length);
	SDL_free(loaded);
	*size = (unsigned long)length;
	return data;
}

/* whether a bitmap's path stays inside the menus folder: relative, with no
drive (c:) and no .. (nor Windows' spellings of it, such as ".. ") */
static int path_inside_folder(const char *path)
{
	const char *component = path;

	if (!*path || *path == '/' || *path == '\\' || strchr(path, ':'))
		return 0;
	while (*component)
	{
		size_t length = strcspn(component, "/\\");

		/* (only dots and spaces, but a lone .) */
		if (length && strspn(component, ". ") == length && !(length == 1 && *component == '.'))
			return 0;
		component += length;
		component += strspn(component, "/\\");
	}
	return 1;
}

/* a file's data (a bitmap's PNG, by the path its <bitmap> gives): the
menus folder's, else the embedded one */
static const unsigned char *file_data(const char *path, unsigned long *size)
{
	long index;

	if (!path_inside_folder(path))
	{
		platform_log("menus: %s is not a path inside the menus folder", path);
		return NULL;
	}
	index = file_find(path);
	if (index < 0)
	{
		char full[1200];
		unsigned char *data;

		snprintf(full, sizeof(full), "%s/%s", folder, path);
		data = file_read(full, size);
		if (!data)
			return NULL;
		index = file_add(path, data, *size, 1);
		if (index < 0)
			return NULL;
	}
	*size = files[index].size;
	return files[index].data;
}

/* ---------- public code */

struct halo_menus const *halo_menus_load(void)
{
	static int read;
	/* Halo 360 FPS: on the Xbox 360 the game's own menus. These menus' files are not in its program (5.6 MB of
	memory: scripts/game/embed_assets.py), and their pictures would need OpenGL (menu_art_texture) */
	if (!read)
	{
		read = 1;
		platform_log("menus: the game's own menus on the console");
	}
	return NULL;
}

long halo_menus_utf16(char const *utf8, unsigned short *out, long capacity)
{
	const unsigned char *in = (const unsigned char *)utf8;
	long count = 0;

	while (*in && count < capacity - 1)
	{
		unsigned long code = *in++;

		if (code == '\\' && *in == 'n')
		{
			in++;
			if (count + 2 >= capacity)
				break;
			out[count++] = '\r';
			out[count++] = '\n';
			continue;
		}
		if (code >= 0xC0)
		{
			int more = code >= 0xF0 ? 3 : code >= 0xE0 ? 2 : 1;

			code &= 0x3F >> more;
			while (more-- && (*in & 0xC0) == 0x80)
				code = (code << 6) | (*in++ & 0x3F);
		}
		/* (beyond the 16-bit characters: the game's fonts have none) */
		out[count++] = code < 0x10000 ? (unsigned short)code : '?';
	}
	out[count++] = 0;
	return count;
}

void halo_menus_log(char const *file, long line, char const *message, char const *detail)
{
	platform_log("menus: %s:%ld: %s%s%s", file ? file : "?", line, message, detail ? " " : "", detail ? detail : "");
}

/* ---------- art */

static struct
{
	unsigned long data;
	char *png;
	unsigned int texture;
	unsigned long levels;
	int failed;
} art[MAXIMUM_ART];
static long art_count;
/* a bit of 4096 for each bitmap's Data (art_filter_bit): a texture whose
bit is clear is no menu's, found without searching the bitmaps, as the
renderer asks for each texture it binds */
static unsigned char art_filter[512];

static unsigned long art_filter_bit(unsigned long data)
{
	return (unsigned long)((data * 2654435761UL) & 0xFFFFFFFFUL) >> 20;
}

void halo_menus_art_register(void const *texture, char const *png)
{
	unsigned long data = ((const unsigned long *)texture)[1];
	long index;

	for (index = 0; index < art_count; index++)
	{
		if (art[index].data == data)
			break;
	}
	if (index == art_count)
	{
		if (art_count == MAXIMUM_ART)
		{
			platform_log("menus: more than %d bitmaps; %s is not drawn", MAXIMUM_ART, png);
			return;
		}
		art_count++;
	}
	else if (art[index].png && !strcmp(art[index].png, png))
	{
		return;
	}
	else
	{
		free(art[index].png);
		if (art[index].texture)
		{
			xgpu_gl_texture_deleted(art[index].texture);
			glDeleteTextures(1, &art[index].texture);
		}
	}
	memset(&art[index], 0, sizeof(art[index]));
	art[index].data = data;
	art[index].png = strdup(png);
	art_filter[art_filter_bit(data) >> 3] |= (unsigned char)(1 << (art_filter_bit(data) & 7));
}

void halo_menus_art_forget(void)
{
	long index;

	for (index = 0; index < art_count; index++)
	{
		free(art[index].png);
		if (art[index].texture)
		{
			xgpu_gl_texture_deleted(art[index].texture);
			glDeleteTextures(1, &art[index].texture);
		}
	}
	art_count = 0;
	memset(art_filter, 0, sizeof(art_filter));
}

unsigned int menu_art_texture(unsigned long data, unsigned long *levels)
{
	unsigned long bit = art_filter_bit(data);
	long index;

	if (!(art_filter[bit >> 3] & 1 << (bit & 7)))
		return 0;
	for (index = 0; index < art_count; index++)
	{
		if (art[index].data == data)
			break;
	}
	/* (no png: out of memory registering it) */
	if (index == art_count || art[index].failed || !art[index].png)
		return 0;
	if (!art[index].texture)
	{
		unsigned long size = 0;
		const unsigned char *png = file_data(art[index].png, &size);

		art[index].texture = png ? hud_hires_png_texture(png, size, &art[index].levels) : 0;
		if (!art[index].texture)
		{
			platform_log("menus: could not draw %s", art[index].png);
			art[index].failed = 1;
			return 0;
		}
	}
	*levels = art[index].levels;
	return art[index].texture;
}
