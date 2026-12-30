/*
MENU_FILES.H

The menus' files and the textures made of their pictures (menu_files.c).
*/

#ifndef MENU_FILES_H
#define MENU_FILES_H

/* an embedded file (scripts/game/embed_assets.py). On the PC the menus are in them:
their XML, and the PNGs of their bitmaps (port/assets/menus; Halo 360 FPS: the
Xbox 360 has none of them) */
struct menu_file_embedded
{
	const char *path;
	const unsigned int *data;
	unsigned int size;
};

extern const struct menu_file_embedded menu_files_embedded[];
extern const unsigned int menu_files_embedded_count;

/* the GL texture standing for a menu bitmap's D3D texture (data: its Data),
decoded from its PNG on first use, and its mip levels; 0 if it is none */
unsigned int menu_art_texture(unsigned long data, unsigned long *levels);

#endif
