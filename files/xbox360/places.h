/* Halo 360 FPS: who lies where in the Xbox 360's memory. What each name means:

  XENON_WINDOW                      where the processor sees the memory: the graphics chip's address P of a byte is seen at XENON_WINDOW + P. All that the
                                    chip reads lies there, one piece without a gap
  XENON_WINDOW_END                  the end of it
  XENON_TAG_CACHE_FIRST, _END       the maps' tag data, 22 MB. Every map file is made for 0x803A6000; a back that cannot give that place gives another,
                                    and the map's addresses are moved as its bytes are turned around (game/source/levels/xbox_map.h, MAC_XBOX_TAGS_MOVED_BY)
  XENON_ARENA_FIRST, _END           the game's own memory (game/source/platform/system/xbox_memory.c): sounds and small blocks, the game state, above it the textures
  XENON_GAME_STATE_FIRST            the game state in it
  XENON_STACK_ADDRESS(at)           may a thread's stack lie there? For a walk up the callers, which must not follow a word that is no address */
#ifndef XENON_PLACES_H
#define XENON_PLACES_H
/* The Xbox's own system lies at the usual places, and gives a program one unbroken piece of memory with pages of 16 MB, which the processor sees at
0xC0000000 + the graphics chip's address. Measured on 2026-12-25, with this game as the program: 424 MB are left to it, 416 of them in one piece from 0x05000000 to 0x1F000000. (To a small program the piece begins at
0x03000000: the first 32 MB hold the game's own code and data.) Ours leaves 16 MB free on either side, so that the program may grow and the system may lie a little differently. In the piece, from the bottom up:

  0xC63A6000  the maps' tag data, 0x46000000 above the place that every map file is made for
  0xC7C00000  the game's own memory: sounds and small blocks, the game state, and above it the textures; all of it 0x33000000 above where it lies without that system
  0xD0C00000  the heap, 204 MB. (The Maw, which needs the most, has 157 in use at its fullest)
  0xDD800000  the screen's two pictures, 4 MB each

The first thread's stack is one of the system's. */
#define XENON_WINDOW 0xC0000000UL
#define XENON_WINDOW_END 0xE0000000UL
#define XENON_PIECE_AT 0x06000000UL          /* as the graphics chip counts */
#define XENON_PIECE_BYTES 0x18000000UL       /* 384 MB; whole pages of 16 */
#define XENON_TAG_CACHE_FIRST 0xC63A6000UL
#define XENON_TAG_CACHE_END 0xC79A6000UL
#define XENON_ARENA_FIRST 0xC7C00000UL
#define XENON_ARENA_END 0xD0C00000UL
#define XENON_GAME_STATE_FIRST 0xC9000000
#define XENON_HEAP_FIRST 0xD0C00000UL        /* the link's heap_begin (scripts/build_game.sh takes it from here) */
#define XENON_HEAP_END 0xDD800000UL
#define XENON_SCREENS_AT 0x1D800000UL        /* as the graphics chip counts (xbox360/graphics, XGPU_SCREENS) */
/* (the system's stacks lie from 0x70000000 on, ours in the heap) */
#define XENON_STACK_ADDRESS(at) (((uintptr_t)(at) >= 0x70000000u && (uintptr_t)(at) < 0x80000000u) || \
	((uintptr_t)(at) >= XENON_WINDOW && (uintptr_t)(at) < XENON_WINDOW_END))
#endif
