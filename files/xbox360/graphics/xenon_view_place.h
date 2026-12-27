/*
XENON_VIEW_PLACE.H

Halo 360 FPS (2026-12-23): where a player's view lies on the screen. With two to four players at one console the game draws each
one's view into his own half or quarter of the picture, Direct3D's viewport, and on the Xbox that does two things: what is drawn
lands in its place, and what goes past the view's edge is cut off. Here the chip's own viewport is always the whole picture
(xbox360/graphics/xgpu_direct.h, xd_begin). So the last step of every vertex program (nv2a_vsh.c, viewport_scale and
viewport_offset) has to lead from the game's units to the whole picture, not to the view; and the chip has to cut at the view's
edges (a draw's scissor_from and scissor_to). Until this day the step was the view's own: every player's view was drawn over the
whole screen, one on the other.

Arithmetic only, so that the Mac tests it.
*/
#ifndef XENON_VIEW_PLACE_H
#define XENON_VIEW_PLACE_H

struct xenon_view_place
{
	float scale[2], offset[2];   /* the vertex programs' step: (place - offset) / scale runs from -1 to 1 over the picture, y up */
	float across, down;          /* the picture's pixels to one of the game's units */
	int rectangle[4];            /* the view, in the picture's pixels: left, top, the first column and row past it */
	int part;                    /* it is less than the whole picture */
};

/* the pixel edge nearest to a place in the game's units: a view ends where its neighbour begins */
static inline int view_edge(unsigned long place, unsigned long whole, int pixels)
{
	const int edge = (int)((float)place * (float)pixels / (float)whole + 0.5f);

	return edge < pixels ? edge : pixels;
}

/* view: left, top, width, height in the game's units, of a picture of whole_width by whole_height of them, which has width by
height pixels. A view that is the whole gives the numbers Direct3D's own constants have, to the bit */
static inline void view_place_set(struct xenon_view_place *place, const unsigned long view[4], unsigned long whole_width,
	unsigned long whole_height, int width, int height)
{
	place->scale[0] = place->offset[0] = whole_width * 0.5f;
	place->offset[1] = whole_height * 0.5f;
	place->scale[1] = -place->offset[1];
	place->across = width * 0.5f / place->scale[0];
	place->down = height * 0.5f / place->offset[1];
	place->rectangle[0] = view_edge(view[0], whole_width, width);
	place->rectangle[1] = view_edge(view[1], whole_height, height);
	place->rectangle[2] = view_edge(view[0] + view[2], whole_width, width);
	place->rectangle[3] = view_edge(view[1] + view[3], whole_height, height);
	place->part = place->rectangle[0] > 0 || place->rectangle[1] > 0 || place->rectangle[2] < width || place->rectangle[3] < height;
}

/* a rectangle of the picture kept to the view. Nothing of it in the view: the view's first pixel alone, which is as good as none
(a scissor cannot be empty) */
static inline void view_clip(const struct xenon_view_place *place, int rectangle[4])
{
	int axis;

	for (axis = 0; axis < 2; axis++)
	{
		if (rectangle[axis] < place->rectangle[axis])
			rectangle[axis] = place->rectangle[axis];
		if (rectangle[axis + 2] > place->rectangle[axis + 2])
			rectangle[axis + 2] = place->rectangle[axis + 2];
	}
	if (rectangle[0] >= rectangle[2] || rectangle[1] >= rectangle[3])
	{
		rectangle[0] = place->rectangle[0];
		rectangle[1] = place->rectangle[1];
		rectangle[2] = rectangle[0] + 1;
		rectangle[3] = rectangle[1] + 1;
	}
}

/* a square that the game places in the view's own units, from the view's corner (rasterizer_xbox_widgets.c, rasterizer_widget_project_billboard:
a flare's visibility test), in the picture's pixels: left, top, right, bottom. half: xenon_visibility_note's. Until the evening of 2026-12-23 the
view's corner was left out: the tests of players 2 to 4 lay in player 1's part of the screen, were cut off there, and no lamp, no sun and no charged
plasma pistol glowed for them (the pistol was seen in play) */
static inline void view_square(const struct xenon_view_place *place, float left, float top, float right, float bottom, float half, float square[4])
{
	square[0] = (left + half) * place->across - half + (float)place->rectangle[0];
	square[1] = (top + half) * place->down - half + (float)place->rectangle[1];
	square[2] = (right + half) * place->across - half + (float)place->rectangle[0];
	square[3] = (bottom + half) * place->down - half + (float)place->rectangle[1];
}

/* a corner as the draws' scissor has it */
static inline unsigned int view_corner(int across, int down)
{
	return (unsigned int)across | (unsigned int)down << 16;
}

#endif
