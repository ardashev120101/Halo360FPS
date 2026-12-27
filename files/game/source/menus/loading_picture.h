/* port (Halo 360 FPS): the loading screen's picture for whoever has no maps\loading.tga (loading_picture.c) */
#ifndef __LOADING_PICTURE_H
#define __LOADING_PICTURE_H

/* At the game's start, map_directory as cache_files_map_directory gives it: the picture taken out of the disc's default.xbe, when that lies beside the
level files, and kept as the loading.tga the loading screen reads. Once: afterwards it is there. */
void loading_picture_take(char const *map_directory);
/* Our own picture as the bytes of such a file (320 by 240, 24 bits a pixel, the lowest row first): tga has LOADING_PICTURE_FILE_BYTES. */
#define LOADING_PICTURE_FILE_BYTES (18 + 320 * 240 * 3)
void loading_picture_ours(unsigned char *tga);

#endif
