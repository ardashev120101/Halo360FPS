#ifndef INSTALLED_MAPS_H
#define INSTALLED_MAPS_H

/* port (Halo 360 FPS): a level on the console's hard drive that cannot be read (installed_maps.c). map_name: the level that was not loaded.
TRUE: that was the reason, and the player is on the way to the main menu, which says so */
boolean installed_map_load_failed(char const *map_name);
/* the level in play has another part to load, and that could not be read */
boolean installed_map_part_failed(void);
/* the same in a game for several players, inside its own machinery: the menu comes with the next frame */
boolean installed_map_network_load_failed(char const *map_name);

/* The drive with the settings and the saves takes no more writes, or is gone (xenon_files_trouble). The player is told, wherever they are: what is
played from here on is not kept. words: the drive's own sentence. FALSE: it is not on the screen yet, another message may be there: ask again with the next frame */
boolean installed_home_trouble(char const *words);

#endif
