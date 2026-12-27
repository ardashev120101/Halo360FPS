/*
SPRITE_SET_PIECES.H

Halo 360 FPS (2026-12-25): one large set of sprites built by several blocks.

The particles of one kind in one room are a set (source/render/render_particles.c): a draw for each of its textures, put among the
see-through things by the set's centre. A set was one block's work, and where vehicles burn that is one thread's alone: in front of the
Control Room's door 2,399 of 2,904 particles were one smoke, 4.4 ms on one thread, and the game's own stood there waiting, with four
others idle (b40, halo_dd148a: 29 late pictures, half of the whole campaign's).

So a large set is cut (cut_even.h) and each piece is built by another block, as a set of its own with draws of its own.
When all are done the game's thread makes them one set again:
  - every draw gets the centre of the whole set. A single thread adds up its sprites' places one by one; so does this, from the list the
    pieces left behind, for a sum of the pieces' sums would differ in its last bits;
  - the mean radius that the set's shader is given, in the same way;
  - the draws go by their texture, then by piece: in the order of a single thread's sprites. Nearly every set has one texture, and then they
    lie so already.
Sprites over half the screen past the window's eleventh are taken back before that (draw_big_sprites.h).

No game state here.
*/
#ifndef __SPRITE_SET_PIECES_H
#define __SPRITE_SET_PIECES_H

struct big_sprite_set;

#define SPRITE_SET_TEXTURES 8          /* (struct build_sprite_data's groups) */
#define SPRITE_SET_MOST_PIECES 8
#define SPRITE_SET_MOST_DRAWS (SPRITE_SET_MOST_PIECES * SPRITE_SET_TEXTURES)

/* what one particle adds to its set: where its sprite was placed, in the viewer's space, and its radius; noughts for what it does not add */
struct sprite_set_place { float x, y, z, radius; };

/* a block's piece of a set. The block writes it; the game's thread reads it once the block is done */
struct sprite_set_piece
{
	short set;                         /* which one: the particles' group */
	short sprite_count;                /* that are drawn */
	short radius_count;                /* that added their radius */
	short draw_count;
	struct big_sprite_set const *big;  /* of those over half the screen (draw_big_sprites.h); NULL: it has none */
	struct { void const *texture; void *draw; } draws[SPRITE_SET_TEXTURES];   /* (draw NULL: nothing was drawn with it) */
};

/* all pieces of one set, in its order, and its particles' places: the set's centre, in the viewer's space, and mean radius, as a single
thread works them out; how many sprites it has (0: nothing to centre) */
long sprite_set_pieces_mean(struct sprite_set_piece const *const *pieces, int piece_count, struct sprite_set_place const *places,
	long place_count, struct sprite_set_place *mean);

/* the pieces' draws, `bytes` long each and lying in the pieces' order, put in the order a single thread makes them in; `room`: for
all of them once more, SPRITE_SET_MOST_DRAWS at the most. How many had to be moved */
int sprite_set_pieces_order(struct sprite_set_piece const *const *pieces, int piece_count, unsigned long bytes, void *room);

/* (source/rasterizer/xbox/rasterizer_xbox_dynavobgeom.c, which knows what a draw is) both for the pieces' draws: the centre of the whole
set, in the world, and the order */
union real_point3d;
void rasterizer_dynamic_unlit_geometry_pieces_join(struct sprite_set_piece const *const *pieces, int piece_count,
	union real_point3d const *centroid);

#endif
