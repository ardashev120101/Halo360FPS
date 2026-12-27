/* Halo 360 FPS: Halo cannot begin, or cannot go on, and has no letters of its own to say so: the console's (xenon_stopped.c). None of these returns. */
#ifndef HALO_XENON_STOPPED_H
#define HALO_XENON_STOPPED_H

/* no drive with Halo on it was found (xenon_main.c) */
void xenon_stopped_without_drive(void);
/* its level files are not there, or are a PC's (game/source/platform/system/sdl_platform.c, data_check_maps) */
void xenon_stopped_by_maps(int of_a_pc);
/* one of them could not be read (source/interface/ui_widget.c, display_error_damaged_media). messages: the game's own, the newest last (error_get) */
void xenon_stopped_by_level(const char *map_name, const char *messages);
/* the game has stopped itself before any level's font was in memory (source/main/main.c, halt_and_catch_fire) */
void xenon_stopped_without_font(const char *messages);
/* the published game has quit, which nothing in it asks for (xenon_main.c) */
void xenon_stopped_by_quit(int code, const char *messages);

#endif
