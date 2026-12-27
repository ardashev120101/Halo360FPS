/*
SPRITE_SET_PIECES.C: see sprite_set_pieces.h.
*/

#include <stddef.h>
#include <string.h>

#include "draw_big_sprites.h"
#include "sprite_set_pieces.h"

long sprite_set_pieces_mean(struct sprite_set_piece const *const *pieces, int piece_count, struct sprite_set_place const *places,
	long place_count, struct sprite_set_place *mean)
{
	struct sprite_set_place sum = { 0.0f, 0.0f, 0.0f, 0.0f };
	long sprites = 0, radii = 0, index;
	int piece;

	for (index = 0; index < place_count; index++)
	{
		sum.x += places[index].x;
		sum.y += places[index].y;
		sum.z += places[index].z;
		sum.radius += places[index].radius;
	}
	for (piece = 0; piece < piece_count; piece++)
	{
		sprites += pieces[piece]->sprite_count - (pieces[piece]->big ? pieces[piece]->big->taken_back : 0);
		radii += pieces[piece]->radius_count;
	}
	/* (build_sprites_end's and render_particles_build's own words for it: the same last bits) */
	mean->radius = radii ? sum.radius / radii : 0.0f;
	if (sprites > 0)
	{
		float const one_over_sprite_count = 1.f / sprites;

		mean->x = sum.x * one_over_sprite_count;
		mean->y = sum.y * one_over_sprite_count;
		mean->z = sum.z * one_over_sprite_count;
	}

	return sprites;
}

int sprite_set_pieces_order(struct sprite_set_piece const *const *pieces, int piece_count, unsigned long bytes, void *room)
{
	void const *textures[SPRITE_SET_MOST_DRAWS];
	void *lie[SPRITE_SET_MOST_DRAWS], *wanted[SPRITE_SET_MOST_DRAWS];
	int texture_count = 0, lie_count = 0, wanted_count = 0, piece, draw, texture, moved = 0;

	if (piece_count > SPRITE_SET_MOST_PIECES)
		return 0;
	for (piece = 0; piece < piece_count; piece++)
	{
		for (draw = 0; draw < pieces[piece]->draw_count; draw++)
		{
			for (texture = 0; texture < texture_count && textures[texture] != pieces[piece]->draws[draw].texture; texture++)
				;
			if (texture == texture_count)
				textures[texture_count++] = pieces[piece]->draws[draw].texture;
			if (pieces[piece]->draws[draw].draw)
				lie[lie_count++] = pieces[piece]->draws[draw].draw;
		}
	}
	if (texture_count < 2)
		return 0;
	for (texture = 0; texture < texture_count; texture++)
		for (piece = 0; piece < piece_count; piece++)
			for (draw = 0; draw < pieces[piece]->draw_count; draw++)
				if (pieces[piece]->draws[draw].texture == textures[texture] && pieces[piece]->draws[draw].draw)
					wanted[wanted_count++] = pieces[piece]->draws[draw].draw;
	for (draw = 0; draw < lie_count; draw++)
		moved += wanted[draw] != lie[draw];
	if (!moved)
		return 0;
	for (draw = 0; draw < lie_count; draw++)
		memcpy((char *)room + draw * bytes, wanted[draw], bytes);
	for (draw = 0; draw < lie_count; draw++)
		memcpy(lie[draw], (char *)room + draw * bytes, bytes);

	return moved;
}
