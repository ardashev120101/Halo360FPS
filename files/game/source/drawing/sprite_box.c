/*
SPRITE_BOX.C: see sprite_box.h.
*/
#include "cseries.h"
#include "bitmaps/bitmap_group.h"
#include "tag_files/tag_files.h"
#include "tag_files/tag_groups.h"
#include "sprite_box.h"

/* (bitmaps.h's formats: the compressed ones; every particle's texture of the shipped maps but a few is one) */
enum
{
	_format_dxt1 = 14,             /* a colour block; one bit of alpha */
	_format_dxt3,                  /* four bits of alpha a texel, then the colour block */
	_format_dxt5,                  /* two alphas and three bits a texel between them, then the colour block */
};

/* (shader_effect's framebuffer_blend_function: rasterizer_xbox.c's tables) */
enum
{
	_blend_alpha = 0,
	_blend_add = 3,
	_blend_subtract = 4,
	_blend_max = 6,
	_blend_alpha_multiply_add = 7,
};

#define LEVELS 2                       /* the texture's own size and half of it */
#define TEXELS_A_PIXEL_MOST 1.9f       /* (2 is where the third level begins to be mixed in) */
#define ALPHA_STEPS 255                /* the alpha box in bytes, the colour box in half bytes */
#define COLOR_STEPS 15

/* texels, x1 and y1 one past the last; none: x0 > x1 */
struct texel_box
{
	long x0, x1, y0, y1;
};

static const struct texel_box no_texels = { LONG_MAX, LONG_MIN, LONG_MAX, LONG_MIN };

/* the texels of a 4x4 block's rows (bit 4 y + x) into the box */
static void box_add(struct texel_box *box, long x, long y, unsigned int texels)
{
	const unsigned int columns = (texels | texels >> 4 | texels >> 8 | texels >> 12) & 0xF;
	long row, column;

	for (column = 0; column < 4; column++)
	{
		if (columns >> column & 1)
		{
			box->x0 = MIN(box->x0, x + column);
			box->x1 = MAX(box->x1, x + column + 1);
		}
	}
	for (row = 0; row < 4; row++)
	{
		if (texels >> 4 * row & 0xF)
		{
			box->y0 = MIN(box->y0, y + row);
			box->y1 = MAX(box->y1, y + row + 1);
		}
	}
}

/* which texels of a colour block are not black; *clear: those it has without alpha (one-bit alpha's fourth entry). A mixture of
two colours of which one is not black counts as not black */
static unsigned int color_texels(short format, byte const *block, unsigned int *clear)
{
	const unsigned int color0 = block[0] | block[1] << 8, color1 = block[2] | block[3] << 8;
	const boolean one_bit = format == _format_dxt1 && color0 <= color1;
	unsigned int shows = 0, texel;

	*clear = 0;
	for (texel = 0; texel < 16; texel++)
	{
		const unsigned int entry = block[4 + texel / 4] >> 2 * (texel % 4) & 3;

		if (entry == 3 && one_bit)
			*clear |= 1u << texel;
		else if (entry == 0 ? color0 : entry == 1 ? color1 : color0 | color1)
			shows |= 1u << texel;
	}
	return shows;
}

/* which texels of a DXT3 or DXT5 alpha block have any alpha */
static unsigned int alpha_texels(short format, byte const *block)
{
	unsigned int shows = 0, texel;

	if (format == _format_dxt3)
	{
		for (texel = 0; texel < 16; texel++)
			if (block[texel / 2] >> 4 * (texel % 2) & 0xF)
				shows |= 1u << texel;
	}
	else
	{
		const unsigned long long entries = (unsigned long long)block[2] | (unsigned long long)block[3] << 8 |
			(unsigned long long)block[4] << 16 | (unsigned long long)block[5] << 24 | (unsigned long long)block[6] << 32 |
			(unsigned long long)block[7] << 40;

		for (texel = 0; texel < 16; texel++)
		{
			const unsigned int entry = (unsigned int)(entries >> 3 * texel) & 7;

			if (entry == 0 ? block[0] : entry == 1 ? block[1] :
				entry >= 6 && block[0] <= block[1] ? entry == 7 : block[0] | block[1])
			{
				shows |= 1u << texel;
			}
		}
	}
	return shows;
}

/* the boxes round what shows of the texels [x0, x1) by [y0, y1) of one level */
static void level_boxes(short format, byte const *blocks, long blocks_across, struct texel_box const *of, struct texel_box *alpha,
	struct texel_box *color)
{
	const long block_bytes = format == _format_dxt1 ? 8 : 16;
	long across, down;

	*alpha = *color = no_texels;
	for (down = of->y0 / 4; down * 4 < of->y1; down++)
	{
		for (across = of->x0 / 4; across * 4 < of->x1; across++)
		{
			byte const *block = blocks + (down * blocks_across + across) * block_bytes;
			unsigned int within = 0xFFFF, clear, not_black = color_texels(format, block + block_bytes - 8, &clear);
			unsigned int not_clear = format == _format_dxt1 ? ~clear & 0xFFFF : alpha_texels(format, block);
			long edge;

			for (edge = 0; edge < 4; edge++)
			{
				if (across * 4 + edge < of->x0 || across * 4 + edge >= of->x1)
					within &= ~(0x1111u << edge);
				if (down * 4 + edge < of->y0 || down * 4 + edge >= of->y1)
					within &= ~(0xFu << 4 * edge);
			}
			if (not_clear & within)
				box_add(alpha, across * 4, down * 4, not_clear & within);
			if (not_black & within)
				box_add(color, across * 4, down * 4, not_black & within);
		}
	}
}

/* from..to of the sprite's extent [begin, end] (all in texels of the level), widened by the filter's reach, in steps outwards */
static void extent_steps(long from, long to, real begin, real end, long steps, long *low, long *high)
{
	const real scale = steps / (end - begin);
	const real first = ((real)from - 1.0f - begin) * scale, last = ((real)to + 1.0f - begin) * scale;

	*low = MIN(*low, first <= 0.0f ? 0 : (long)first);
	*high = MAX(*high, last >= (real)steps ? steps : (long)last + 1);
}

static const long whole_alpha[4] = { 0, ALPHA_STEPS, 0, ALPHA_STEPS }, whole_color[4] = { 0, COLOR_STEPS, 0, COLOR_STEPS };

/* (each in one store: a thread that draws the sprite meanwhile finds either nothing known or all of it) */
static void sprite_box_keep(struct bitmap_group_sprite *sprite, long const alpha[4], long const color[4])
{
	*(volatile long *)&sprite->unused = (long)((unsigned long)alpha[0] << 24 | alpha[1] << 16 | alpha[2] << 8 | alpha[3]);
	*(volatile short *)&sprite->bitmap_pad = (short)(color[0] << 12 | color[1] << 8 | color[2] << 4 | color[3]);
}

static void sprite_box_make(struct bitmap_data const *bitmap, byte const *texels, struct bitmap_group_sprite *sprite)
{
	const real_rectangle2d *bounds = &sprite->bounds;
	long alpha_box[4] = { ALPHA_STEPS, 0, ALPHA_STEPS, 0 }, color_box[4] = { COLOR_STEPS, 0, COLOR_STEPS, 0 };
	byte const *level_texels = texels;
	long level;

	if (!(bounds->x1 > bounds->x0 && bounds->y1 > bounds->y0))
		return;
	/* (a sprite that reaches past the texture's edge shows the edge again there, or the other side: whole) */
	if (bounds->x0 < 0.0f || bounds->y0 < 0.0f || bounds->x1 > 1.0f || bounds->y1 > 1.0f)
	{
		sprite_box_keep(sprite, whole_alpha, whole_color);
		return;
	}
	for (level = 0; level < LEVELS && level <= bitmap->mipmap_count; level++)
	{
		const long width = MAX(bitmap->width >> level, 1), height = MAX(bitmap->height >> level, 1);
		const long blocks_across = (width + 3) / 4;
		const real x0 = bounds->x0 * width, x1 = bounds->x1 * width, y0 = bounds->y0 * height, y1 = bounds->y1 * height;
		struct texel_box of, alpha, color;

		/* (the filter looks a texel past the sprite's edge too) */
		of.x0 = MAX((long)x0 - 1, 0);
		of.x1 = MIN((long)x1 + 2, width);
		of.y0 = MAX((long)y0 - 1, 0);
		of.y1 = MIN((long)y1 + 2, height);
		level_boxes(bitmap->format, level_texels, blocks_across, &of, &alpha, &color);
		if (alpha.x0 <= alpha.x1)
		{
			extent_steps(alpha.x0, alpha.x1, x0, x1, ALPHA_STEPS, &alpha_box[0], &alpha_box[1]);
			extent_steps(alpha.y0, alpha.y1, y0, y1, ALPHA_STEPS, &alpha_box[2], &alpha_box[3]);
		}
		if (color.x0 <= color.x1)
		{
			extent_steps(color.x0, color.x1, x0, x1, COLOR_STEPS, &color_box[0], &color_box[1]);
			extent_steps(color.y0, color.y1, y0, y1, COLOR_STEPS, &color_box[2], &color_box[3]);
		}
		level_texels += blocks_across * ((height + 3) / 4) * (bitmap->format == _format_dxt1 ? 8 : 16);
	}
	/* (nothing shows at all: a box of no size, which is not "not known") */
	if (alpha_box[0] >= alpha_box[1] || alpha_box[2] >= alpha_box[3])
		alpha_box[0] = alpha_box[1] = alpha_box[2] = alpha_box[3] = 1;
	if (color_box[0] >= color_box[1] || color_box[2] >= color_box[3])
		color_box[0] = color_box[1] = color_box[2] = color_box[3] = 1;
	sprite_box_keep(sprite, alpha_box, color_box);
}

void sprite_boxes_make(struct bitmap_data const *bitmap, byte const *texels)
{
	struct bitmap_group *group;
	long sequence_index, sprite_index, bitmap_index;

	if (bitmap->tag_index == NONE || bitmap->format < _format_dxt1 || bitmap->format > _format_dxt5)
		return;
	group = bitmap_group_get(bitmap->tag_index);
	if (!group || !group->sequences.count)
		return;
	bitmap_index = bitmap - (struct bitmap_data const *)group->bitmaps.address;
	if (bitmap_index < 0 || bitmap_index >= group->bitmaps.count)
		return;
	for (sequence_index = 0; sequence_index < group->sequences.count; sequence_index++)
	{
		struct bitmap_group_sequence *sequence = TAG_BLOCK_GET_ELEMENT(&group->sequences, sequence_index, struct bitmap_group_sequence);

		for (sprite_index = 0; sprite_index < sequence->sprites.count; sprite_index++)
		{
			struct bitmap_group_sprite *sprite = TAG_BLOCK_GET_ELEMENT(&sequence->sprites, sprite_index, struct bitmap_group_sprite);

			if (sprite->bitmap_index == bitmap_index)
				sprite_box_make(bitmap, texels, sprite);
		}
	}
}

/* one edge of the box: `step` of `steps` along the bounds; an edge that is the sprite's own stays that number exactly */
static real box_edge(real begin, real end, long step, long steps)
{
	return step <= 0 ? begin : step >= steps ? end : begin + (end - begin) * ((real)step / (real)steps);
}

boolean sprite_box_shown(struct bitmap_group_sprite const *sprite, short framebuffer_blend_function, real texels_a_pixel,
	real_rectangle2d *shown)
{
	const unsigned long alpha = (unsigned long)sprite->unused, color = (unsigned long)(word)sprite->bitmap_pad;
	const real_rectangle2d bounds = sprite->bounds;
	long box[4], steps = ALPHA_STEPS, side;

	if (!alpha || !color || !(texels_a_pixel <= TEXELS_A_PIXEL_MOST))
		return FALSE;
	for (side = 0; side < 4; side++)
	{
		const long by_alpha = (long)(alpha >> (24 - 8 * side) & 0xFF), by_color = (long)(color >> (12 - 4 * side) & 0xF);

		switch (framebuffer_blend_function)
		{
		case _blend_alpha:
			box[side] = by_alpha;
			break;
		case _blend_add:
		case _blend_subtract:
		case _blend_max:
			box[side] = by_color;
			steps = COLOR_STEPS;
			break;
		case _blend_alpha_multiply_add:
			/* (the colour is added and the alpha takes away: both must be nothing; a colour step is 17 alpha steps) */
			box[side] = side & 1 ? MAX(by_alpha, by_color * (ALPHA_STEPS / COLOR_STEPS)) : MIN(by_alpha, by_color * (ALPHA_STEPS / COLOR_STEPS));
			break;
		default:
			return FALSE;
		}
	}
	if (box[0] <= 0 && box[1] >= steps && box[2] <= 0 && box[3] >= steps)
		return FALSE;
	shown->x0 = box_edge(bounds.x0, bounds.x1, box[0], steps);
	shown->x1 = box_edge(bounds.x0, bounds.x1, box[1], steps);
	shown->y0 = box_edge(bounds.y0, bounds.y1, box[2], steps);
	shown->y1 = box_edge(bounds.y0, bounds.y1, box[3], steps);
	return TRUE;
}
