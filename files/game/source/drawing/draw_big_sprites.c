/*
DRAW_BIG_SPRITES.C: see draw_big_sprites.h.
*/

#include <stddef.h>

#include "draw_big_sprites.h"

void big_sprites_begin(struct big_sprites *big, short start)
{
	big->count = start;
	big->kept_count = big->set_count = 0;
}

int big_sprites_add(struct big_sprites *big, const void *data, void *corners, unsigned long stride)
{
	struct big_sprite_set *set;
	int corner;

	if (big->count++ >= BIG_SPRITES_KEPT)
		return 0;
	set = big->set_count ? &big->sets[big->set_count - 1] : NULL;
	if (!set || set->data != data)
	{
		set = &big->sets[big->set_count++];
		set->data = data;
		set->sprite_count = set->taken_back = set->group_count = 0;
	}
	for (corner = 0; corner < 4; corner++)
		big->kept[big->kept_count].corners[corner] = (struct big_sprite_point *)((char *)corners + corner * stride);
	big->kept[big->kept_count++].set = (short)(big->set_count - 1);
	return 1;
}

struct big_sprite_set *big_sprites_set_end(struct big_sprites *big, const void *data)
{
	struct big_sprite_set *set = big->set_count ? &big->sets[big->set_count - 1] : NULL;

	if (!set || set->data != data)
		return NULL;
	set->data = NULL;
	return set;
}

short big_sprites_take_back(struct big_sprites *const *blocks, int block_count, short start,
	void (*recentre)(struct big_sprite_set *set, struct big_sprite_point centre), long *taken)
{
	short count = start;
	int block, index, corner;

	*taken = 0;
	for (block = 0; block < block_count; block++)
	{
		struct big_sprites *big = blocks[block];

		for (index = 0; index < big->kept_count; index++)
		{
			if (count + index < BIG_SPRITES_KEPT)
				continue;
			for (corner = 1; corner < 4; corner++)
				*big->kept[index].corners[corner] = *big->kept[index].corners[0];
			big->sets[big->kept[index].set].taken_back++;
			++*taken;
		}
		for (index = 0; index < big->set_count; index++)
		{
			struct big_sprite_set *set = &big->sets[index];
			const short left = (short)(set->sprite_count - set->taken_back);
			struct big_sprite_point centre;
			float one_over;

			if (!set->taken_back || left <= 0 || !set->group_count)
				continue;
			one_over = 1.0f / left;
			centre.x = set->sum.x * one_over;
			centre.y = set->sum.y * one_over;
			centre.z = set->sum.z * one_over;
			recentre(set, centre);
		}
		/* (those it dropped itself were counted too) */
		count = (short)(count + big->count - start);
	}
	return count;
}
