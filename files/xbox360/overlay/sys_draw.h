/* sys_draw: the system layer's pictures as a list of triangles (2026-12-15). Plain C: src/sys_gpu.c gives the list to the console's GPU, a test draws the same list into a picture on the Mac.

   The method is the launcher's: one shader, which takes
   each vertex's colour times the coverage read from the font sheet (shaders/sys.frag). Solid shapes read the
   sheet's disc in its middle, where it is wholly inside; letters and rounded corners read their own distances.

   Places are in units: the screen is SYS_UNITS_HIGH (540) units high in every mode, as the mockups
   (960x540), and as many wide as its shape gives. */
#ifndef SYS_DRAW_H
#define SYS_DRAW_H

#define SYS_UNITS_HIGH 540.0f
/* the console's room for one picture (sys_gpu.c, two buffers of it): the blade is 12,954 vertices, 44 bytes each */
#define SYS_MOST_VERTICES 14000

struct sys_rgba { float r, g, b, a; };

/* as the shaders read it (shaders/sys.vert): the place in clip space, the colour, and the place on the sheet with
   how many of the screen's pixels its distances' whole range covers */
struct sys_vertex
{
	float x, y, z;
	struct sys_rgba colour;
	float u, v, sharp;
};

struct sys_list
{
	struct sys_vertex *vertices;   /* room given by the caller: the GPU's buffer on the console */
	int count, most;
	int full;                      /* a shape did not fit */
	float width;                   /* the screen's, in units */
	float pixels_per_unit;
};

/* a colour from 0xRRGGBB and an opacity */
struct sys_rgba sys_rgb(unsigned int rgb, float alpha);
struct sys_rgba sys_mix(struct sys_rgba a, struct sys_rgba b, float t);

void sys_draw_begin(struct sys_list *list, struct sys_vertex *room, int most, int screen_width, int screen_height);

/* a solid triangle, a colour at each corner */
void sys_triangle(struct sys_list *list, const float *x, const float *y, const struct sys_rgba *colour);
/* a solid four-sided shape, corners in order round it */
void sys_quad(struct sys_list *list, const float *x, const float *y, const struct sys_rgba *colour);
/* a rectangle, one colour at its top and another at its bottom */
void sys_rect(struct sys_list *list, float left, float top, float width, float height, struct sys_rgba upper,
	struct sys_rgba lower);
/* a rounded rectangle, the colour going from upper at its top to lower at its bottom */
void sys_rounded(struct sys_list *list, float left, float top, float width, float height, float radius,
	struct sys_rgba upper, struct sys_rgba lower);
/* a piece of the font's sheet (its corners in the sheet's pixels) onto four corners in units, in the order top left,
   top right, bottom right, bottom left; scale: units for one sheet pixel */
void sys_sheet_piece(struct sys_list *list, const float *x, const float *y, float sheet_left, float sheet_top,
	float sheet_right, float sheet_bottom, float scale, struct sys_rgba upper, struct sys_rgba lower);
/* A line along points (closed: back to the first). offset moves it sideways (to the right of the way it goes,
   in units); its edges fade over soft units (at least about a pixel, for a smooth edge). */
void sys_stroke(struct sys_list *list, const float *x, const float *y, int count, int closed, float width, float offset,
	float soft, struct sys_rgba colour);
/* an ellipse fading from inner (its middle) through middle (at the share `at` of the way) to nothing at its edge */
void sys_glow(struct sys_list *list, float centre_x, float centre_y, float radius_x, float radius_y,
	struct sys_rgba inner, struct sys_rgba middle, float at);

#endif
