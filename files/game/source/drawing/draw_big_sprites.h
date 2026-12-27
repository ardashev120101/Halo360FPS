/*
DRAW_BIG_SPRITES.H

Halo 360 FPS (2026-12-21): the sprites that cover more than half the screen, counted by blocks that run beside one another.

build_sprite (source/render/render_sprite.c) keeps the first eleven such sprites of a window and drops the rest: smoke right
before the camera is hundreds of them (390 in c40's fight). One count for the window made the particles' blocks a chain, each
waiting for the one before it, 3.5 to 4.3 ms of a picture. Here each block counts for itself, as if none had come before it in
the window: it keeps at most eleven, among them every one that a single count would keep, as the counts before a block only
make it drop more. When all are done the game's thread goes through what they kept in the window's order and takes back those
past the eleventh: a sprite's four corners are put on one point, so that nothing of it is drawn, and its set's centre, by
which transparent sets are sorted, is worked out again as if it had been dropped when it was made. The picture is the one a
single thread draws, whatever their number.

One block writes a struct big_sprites; the game's thread reads it once the block is done. No game state here.
*/
#ifndef __DRAW_BIG_SPRITES_H
#define __DRAW_BIG_SPRITES_H

#define BIG_SPRITES_KEPT 11            /* (build_sprite's own: the twelfth of a window is dropped) */
#define BIG_SPRITE_SET_GROUPS 8        /* (struct build_sprite_data's) */

struct big_sprite_point { float x, y, z; };

/* a set of sprites (build_sprites_begin to _end) that kept some: its centre's sum and count, and what was handed on for it */
struct big_sprite_set
{
	const void *data;                  /* the set while it is being made; NULL: ended */
	struct big_sprite_point sum;       /* of its sprites' origins, those dropped too, as build_sprite adds them up */
	short sprite_count, taken_back;
	short group_count;
	void *groups[BIG_SPRITE_SET_GROUPS];
};

struct big_sprites
{
	short count;                       /* all of them, from the window's start on */
	short kept_count, set_count;
	struct { struct big_sprite_point *corners[4]; short set; } kept[BIG_SPRITES_KEPT];
	struct big_sprite_set sets[BIG_SPRITES_KEPT];
};

/* a block begins, the window's count when the blocks were handed out in `start` */
void big_sprites_begin(struct big_sprites *big, short start);
/* a sprite over half the screen, its corners' points `stride` bytes apart, of the set `data`: 1 it stays, 0 it is dropped */
int big_sprites_add(struct big_sprites *big, const void *data, void *corners, unsigned long stride);
/* the set ends: NULL when it kept none; else for the caller to fill in: sum, sprite_count, and each group as it is handed on */
struct big_sprite_set *big_sprites_set_end(struct big_sprites *big, const void *data);
/* the game's thread, every block done: `blocks` in the window's order. recentre is called once for each set that lost some
and has others left, with its centre as it is without them (in the space the sum is in). The window's count; *taken: how many
were taken back */
short big_sprites_take_back(struct big_sprites *const *blocks, int block_count, short start,
	void (*recentre)(struct big_sprite_set *set, struct big_sprite_point centre), long *taken);

#endif
