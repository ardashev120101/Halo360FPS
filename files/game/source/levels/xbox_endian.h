/* Halo 360 FPS: the Xbox maps' byte order on a big-endian build (xbox_endian.c).
   Each is called right after the loader reads the data, before anything
   checks or reads it. On a little-endian build they change nothing (unless
   HALO_MAC_XBOX_SELFTEST=1, which checks the conversion on a copy). */
#ifndef HALO_XBOX_ENDIAN_H
#define HALO_XBOX_ENDIAN_H

/* a map's 0x800-byte header read from a file: to the host's order */
void xbox_endian_header_from_disk(void *header);
/* a header in the host's order, as the file holds it, into disk (0x800 bytes) */
void xbox_endian_header_to_disk(void const *header, void *disk);

/* the tag data just read to the tag cache; FALSE refuses the map */
boolean xbox_endian_tags_read(void *tag_data, long tag_data_size, long tag_data_offset, long file_length,
	char const *map_name);
/* a structure bsp just read to its address; FALSE refuses it */
boolean xbox_endian_bsp_read(void *bsp_data, long file_offset, long size, char const *map_name);
/* the same for a bsp read to a place it will not stay in (level_part_ahead.c), whose own place is `place`: converted, its
addresses made to point into where it is now; and, when all is done there, back to its place. On any thread, one bsp at a time,
never beside xbox_endian_bsp_read; `breathe` as it goes. FALSE: not one the level has, or damaged (nothing is said) */
boolean xbox_endian_bsp_read_ahead(void *at, long file_offset, long size, void const *place, void (*breathe)(void));
boolean xbox_endian_bsp_move(void *at, long size, void const *place, void (*breathe)(void));

#endif
