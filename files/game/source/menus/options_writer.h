/*
OPTIONS_WRITER.H

Halo 360 FPS: the small file of the settings pages, written beside the game.
The drive's first write after a rest takes some 90 ms, and the picture stood
still for as long when a page was left (2026-12-24; the player's profile has
had a writer of its own since the original). The game gives the bytes and goes
on; when it gives others before the first are on the drive, the newest are
written after them.
*/
#ifndef HALO_OPTIONS_WRITER_H
#define HALO_OPTIONS_WRITER_H

#define OPTIONS_WRITER_MOST 1024
#define OPTIONS_WRITER_SAID 200

/* the game's thread: path, whole, is to hold these bytes. said: what the log is
told once they are there, or could not be written. Without a thread for it they
are written here, before this returns */
void options_writer_write(char const *path, void const *bytes, long size, char const *said);

#endif
