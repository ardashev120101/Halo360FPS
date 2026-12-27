/*
XENON_SETTINGS_GAME.H

Halo 360 FPS: the console's settings that the game's own files ask about
(rasterizer_xbox_decals.c). Off the console every answer is "as the game
always did".

  HALO_XENON_FIX_OFF   picture fixes of 2026-12-03 turned off, to compare
                       (xbox360/graphics/xenon_d3d.inl, xenon_fix_on)
*/
#ifndef __XENON_SETTINGS_GAME_H
#define __XENON_SETTINGS_GAME_H

#ifdef HALO_XENON
enum
{
	/* HALO_XENON_FIX_OFF's bit: decals' two texture coordinates read as the halves of one word, as before
	2026-12-03 (on a big-endian machine they come out swapped) */
	XENON_FIX_DECAL_TEXCOORDS = 64
};

/* whether the picture fix of that bit is on (it is unless HALO_XENON_FIX_OFF has the bit) */
long xenon_fix_on(long bit);

/* a decal's vertices: its texture coordinates as stored (TRUE) or swapped, as before the 2026-12-03 fix */
static __inline__ int xenon_game_decal_texcoords_in_order(void)
{
	return xenon_fix_on(XENON_FIX_DECAL_TEXCOORDS) != 0;
}
#else
static __inline__ int xenon_game_decal_texcoords_in_order(void)
{
	return 1;
}
#endif

#endif
