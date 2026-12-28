/*
XENON_D3D.INL

Halo 360 FPS: the Xbox 360's drawing, hung off d3d8_gl.c (which includes this
file under HALO_XENON, just before its draw functions). On the console
d3d8_gl.c has no OpenGL (device.gl_ready stays FALSE) and keeps only its
bookkeeping; where it would draw, these hooks hand the draw to the console's
GPU code (xbox360/graphics/xgpu.c, libxenon's xe driver).

Renderer steps R2 and R3: draws from vertex buffers
with the game's own vertex and pixel shaders, its 2D textures (their largest
level, decoded to 32-bit pixels: xenon_texture_decode in xbox_textures.c),
cube textures, and its depth, culling and blending states. Not yet: mipmaps, 3D
textures, textures that are render targets, render targets other than the
screen, the viewport's depth range, stencil. Immediate mode (the HUD, menus,
effects) and its fixed-function pipeline are drawn from D3DDevice_End's
vertices.

On with HALO_XENON_DRAW=1 (./xenon.txt). HALO_XENON_SHOT=<frame>
writes that frame's picture to ./frame.bin; HALO_XENON_PACE=<n>
waits n screen refreshes a frame (default 2: 30 frames a second).

A vertex shader is found by the fingerprint of the source text the OpenGL
renderer would compile for it (xgpu_dump_shader's hash): the shaders
themselves are made on the Mac from the recorded texts.
*/

#include "xbox360/layer.h"

/* xbox360/graphics/xgpu.h, repeated here: that file is built by another compiler
with other headers */
#define XENON_GPU_VERTEX_CONSTANTS 197
struct xenon_gpu_draw
{
	int shader;
	const float *constants;
	unsigned int vertex_offset;
	unsigned int vertex_count;
	unsigned int first_index;
	unsigned int index_count;
	int primitive;
	unsigned int primitive_count;
	int end_frame;
	int pixel_shader;
	const float *pixel_constants;
	int textures[4];
	unsigned char address_u[4], address_v[4], filter[4];
	unsigned char depth_test, depth_write, depth_function, cull;
	unsigned char blend, blend_source, blend_destination, blend_operation;
	unsigned char keep_color, keep_alpha;  /* the game's colour write mask: channels a draw leaves as they are */
	unsigned char discards;      /* its pixel shader throws pixels away (an alpha test or an alpha kill) */
	int vertices_kept;           /* 1: vertex_offset is in the kept buffer (xenon_gpu_kept_space); 2: own_vertices, below */
	/* (2026-12-01) constants: the game's first 192 registers, where they are
	   kept; constants_extra the five after them; *constants_changed a bit for
	   each group of sixteen of the 192 written since the last draw (cleared
	   by the draw), or NULL: look at all of them */
	const float *constants_extra;
	unsigned int *constants_changed;
	/* (2026-12-03) a small picture the draw goes into, instead of the screen: its texture's handle
	   (xenon_gpu_target), or 0; and which of its levels. stage_levels: how many levels of a texture
	   the game draws into to use (0: all the texture has) */
	int target;
	unsigned char target_level, stage_levels[4];
	/* (2026-12-03) the draw reads the screen as it is now (xenon_gpu_screen_copy's texture): copied first */
	unsigned char copy_screen;
	/* (2026-12-03) the game's stencil test, in the GPU's numbers */
	unsigned char stencil, stencil_function, stencil_fail, stencil_depth_fail, stencil_pass;
	unsigned char stencil_reference, stencil_mask, stencil_write_mask;
	/* (2026-12-03) depth added for a surface's tilt: this times its depth's change across a pixel (0: none) */
	float depth_slope;
	/* (2026-12-04) the game's blend colour (D3DRS_BLENDCOLOR, a D3DCOLOR: alpha, red, green, blue), read by the
	   blend factors 12 to 15 ("constant colour"); the screen flashes of picking up a power-up use it */
	unsigned int blend_color;
	/* (2026-12-05) how many of pixel_constants' registers to hand over: 0 is XENON_GPU_PIXEL_CONSTANTS; more for
	   the HUD drawn with code, whose cell's table follows the game's constants (xenon_hudcode.h) */
	unsigned short pixel_constant_count;
	/* (2026-12-21) constants_new: two words, a bit for each group of four of the 192 `constants` that got another value
	   since the last draw (the draw clears the bits). same: what of this description is as in the draw handed over before
	   (XENON_GPU_SAME_*), so that it is not looked at again */
	unsigned int *constants_new;
	unsigned int same;
	/* (2026-12-21) the part of the screen it may change: left and top, then the first column and row past it, each a word,
	   the row in the upper half. scissor_to 0: all of it */
	unsigned int scissor_from, scissor_to;
	/* (2026-12-21) drawn at the farthest depth there is, whatever its vertices say: the sky, after what hides it */
	unsigned int behind;
	/* (2026-12-22) vertices_kept 2: the game's own vertices, read as the game has them (xbox360/graphics/xgpu_vertex_place.h): how
	   they lie (xenon_gpu_own_layout), and where the draw's first is in each of the two streams, the GPU's addresses (0: not
	   used) */
	const struct xvp_layout *own_layout;
	unsigned int own_vertices[2];
};
enum
{
	XENON_GPU_SAME_SHADERS = 1,           /* shader, pixel_shader */
	XENON_GPU_SAME_PIXEL_CONSTANTS = 2,   /* pixel_constants, pixel_constant_count */
	XENON_GPU_SAME_EXTRA = 4,             /* constants_extra */
	XENON_GPU_SAME_STATE = 8              /* depth, stencil, blend, cull, slope, the channels kept, discards */
};
#define XENON_GPU_PIXEL_CONSTANTS 33
int xenon_gpu_pixel_shader(unsigned int hash);
/* the loading screen's own two (shaders/own/loading_trail.frag, loading_light.frag; xenon_d3d_last.inl) */
#define XENON_GPU_LOADING_TRAIL 0x20u
#define XENON_GPU_LOADING_LIGHT 0x21u
static int loading_screen_shader(const struct nv2a_pixel_shader_key *key);
int xenon_gpu_shader_from_source(unsigned int hash, int stage, const char *source, unsigned int variant, unsigned int kept_as);
int xenon_gpu_texture(int handle, unsigned int width, unsigned int height, const unsigned long *argb);
unsigned long *xenon_texture_decode(const DWORD *resource, const D3DCOLOR *palette,
	struct xgpu_texture_description *description, unsigned long face, unsigned long level);
/* (xbox360/graphics/xgpu.h) */
struct xenon_gpu_native_texture
{
	unsigned int kind, width, height, levels, faces;
	const void *data[6][13];
	unsigned int row_bytes[13];
	/* kind 4: the GPU's format number, endian and swizzle (xbox360/graphics/xtexture.h) */
	unsigned int format, endian, swizzle;
};
int xenon_gpu_texture_native(int handle, const struct xenon_gpu_native_texture *texture);
int xenon_gpu_texture_rows(int handle, unsigned int top, unsigned int bottom, const void *source, unsigned int row_bytes);
int xenon_gpu_volume_texture(int handle, unsigned int width, unsigned int height, unsigned int depth, const unsigned long *argb);
int xenon_gpu_cube_texture(int handle, unsigned int side, const unsigned long *const faces[6]);
int xenon_gpu_ready(void);
/* (draws written straight as the GPU's commands: xbox360/graphics/xgpu_direct.inl) */
void xenon_gpu_direct_start(void);
struct xenon_gpu_recorder;
struct xenon_gpu_recorder *xenon_gpu_recorder_new(void);
struct xenon_gpu_recorder *xenon_gpu_recorder_first(void);
struct xenon_gpu_part { int hiz_live; };
void xenon_gpu_part_start(const struct xenon_gpu_recorder *r, struct xenon_gpu_part *start);
void xenon_gpu_part_begin(struct xenon_gpu_recorder *r, const struct xenon_gpu_part *start);
void xenon_gpu_part_end(struct xenon_gpu_recorder *r);
void xenon_gpu_part_placed(struct xenon_gpu_recorder *r);
void xenon_gpu_screen_size(unsigned int *width, unsigned int *height);
int xenon_gpu_pass_times(void);
void xenon_gpu_pass(struct xenon_gpu_recorder *r, const char *name);
int xenon_gpu_room_for_parts(void);
void xenon_gpu_list_begins(unsigned int frame);
void xenon_gpu_list_started(void);
void xenon_gpu_cut_for_depth(struct xenon_gpu_recorder *r);
unsigned int xenon_gpu_frame_recorded(void);
void xenon_gpu_direct_say(void);
void xenon_gpu_item_run(const void *item);
void xenon_gpu_present_number(unsigned int frame);
int xenon_gpu_vertex_shader(unsigned int hash, unsigned int *inputs, unsigned int *stride);
void *xenon_gpu_vertex_space(struct xenon_gpu_recorder *r, unsigned int bytes, unsigned int *offset);
unsigned short *xenon_gpu_index_space(struct xenon_gpu_recorder *r, unsigned int count, unsigned int *first);
void xenon_gpu_draw(struct xenon_gpu_recorder *r, const struct xenon_gpu_draw *draw);
int xenon_gpu_target(unsigned int width, unsigned int height, unsigned int levels, int depth);
int xenon_gpu_screen_copy(void);
int xenon_gpu_screen_keep(struct xenon_gpu_recorder *r);
void xenon_gpu_smooth(struct xenon_gpu_recorder *r, unsigned int from, unsigned int to);
int xenon_gpu_visibility_start(void);
void xenon_gpu_visibility_test(int batch, unsigned int test, float left, float top, float right, float bottom, float z,
	unsigned int stencil_function, unsigned int stencil_reference, unsigned int stencil_mask, unsigned int from, unsigned int to);
void xenon_gpu_visibility_frame(int batch);
int xenon_gpu_visibility_done(int batch);
unsigned int xenon_gpu_visibility_count(int batch, unsigned int test);
void xenon_gpu_visibility_free(int batch);
void xenon_gpu_visibility_cost(unsigned int *microseconds, unsigned int *frames, unsigned int *pixels);
void xenon_gpu_target_clear(struct xenon_gpu_recorder *r, int handle, unsigned int argb);
void xenon_gpu_clear_color(struct xenon_gpu_recorder *r, unsigned int argb);
void xenon_gpu_clear_within(struct xenon_gpu_recorder *r, int alpha, int depth, unsigned int from, unsigned int to);
void xenon_gpu_clear_view(struct xenon_gpu_recorder *r, unsigned int argb, unsigned int from, unsigned int to);
void xenon_gpu_present(int refreshes, const char *save_to);
void xenon_gpu_note_skipped(void);
void xenon_gpu_overlay_screen(const void *screen, unsigned int bytes);
unsigned int xenon_gpu_ticks(void);
void *xenon_gpu_kept_space(unsigned int bytes, unsigned int *offset);
void xenon_gpu_kept_done(unsigned int offset, unsigned int bytes);
const void *xenon_gpu_kept_bytes(unsigned int offset);
void xenon_gpu_note_time(int part, unsigned int ticks);

/* ---------- what a draw goes into

The hooks below read the game's Direct3D state as it is: device, D3D__RenderState, D3D__TextureState (d3d8_gl.c). Finding
the console's picture for the game's render target takes a search, so it is kept (xenon_look_into, at each call).
(From 2026-12-01 to 2026-12-21 they read everything through a record filled at the call, so that they could run later on
another hardware thread.) */
static RECORDER_LOCAL struct
{
	int target;                  /* the console's picture for the game's render target (xenon_target); 0: the screen */
	unsigned int level;          /* and which of its levels */
	BOOL effect;                 /* it is the hidden picture the screen effects use: the screen itself here */
	unsigned long off_screen;    /* one the console cannot draw into, for the log: width, height and format */
	/* what this was found for (NULL: the screen) */
	const D3DSurface *surface;
	DWORD data, format, size;
	unsigned long known;
} xenon_into;
/* the pictures the game draws into that the console has made one for, counted: what was found before may be out of date */
static unsigned long xenon_targets_known;

#include "xenon_view_place.h"

/* where what is drawn now lies on the screen: a player's view, or all of it. (A picture of its own, a shadow's or the hidden one of
the screen effects, is drawn into in whole: its viewport is the picture) */
static void xenon_view_now(struct xenon_view_place *place)
{
	const D3DVIEWPORT8 *const viewport = &recording.viewport;
	const unsigned long view[4] = { viewport->X, viewport->Y, viewport->Width, viewport->Height };
	const float *const scale = recording.viewport_scale, *const offset = recording.viewport_offset;
	unsigned int width, height;

	xenon_gpu_screen_size(&width, &height);
	view_place_set(place, view, (unsigned long)halo_screen_width(), SCREEN_HEIGHT, (int)width, (int)height);
	if (!recording.render_target || recording.render_target == &device.back_buffer)
		return;
	place->part = 0;
	place->scale[0] = scale[0];
	place->scale[1] = scale[1];
	place->offset[0] = offset[0];
	place->offset[1] = offset[1];
	place->across = scale[0] > 0.0f ? (float)width * 0.5f / scale[0] : 1.0f;
	place->down = scale[1] < 0.0f ? (float)height * -0.5f / scale[1] : 1.0f;
}

/* what is not drawn yet, counted between reports (one log line every 300 frames) */
enum
{
	_xenon_skip_fixed_function, _xenon_skip_off_screen, _xenon_skip_no_program, _xenon_skip_no_shader,
	_xenon_skip_immediate, _xenon_skip_cube_stage, _xenon_skip_target_stage, _xenon_skip_volume_stage,
	NUMBER_OF_XENON_SKIPS
};
/* the hooks' working state, and what they keep from draw to draw */
#include "xenon_d3d_convert.inl"

/* The pictures the game draws into. HALO_XENON_TARGETS, off unless set (with HALO_XENON_HOOK_THREAD
too since 2026-12-04: the hooks' thread finds or makes the picture, xenon_batch_run):
  1  the sea's ripples (128 texels, four levels) and the shadows (128)
  2  and the 64-texel pictures (the motion sensor, the sun's glow)
  3  and the 320x240 one, with a depth of its own (mirrors, active camouflage)
  4  and the screen effects: the hidden picture the size of the screen is the screen itself, and a
     draw that reads the screen, or that hidden picture, reads a copy made just before it. Each pass
     of an effect covers the view and does not blend, so it may write over what it read.
With no room for the copy, the effects' draws are skipped as before. */
static struct
{
	DWORD data;
	unsigned long width, height, texel_bytes, levels;
	int handle;
} xenon_targets[8];
/* HALO_XENON_FIX_OFF: a sum of numbers, each turning one picture fix of 2026-12-03 off, to compare with and
without: 1 the clear colour, 2 3D textures, 4 stencil, 8 clears in the middle of a frame, 16 button pictures,
32 visibility tests (the glows), 64 decals' texture coordinates,
128 the part of a decal's depth bias that grows with a surface's tilt, 256 pixel centres (2026-12-04:
OpenGL's, on halves, as the shaders expect; xbox360/graphics/xgpu.c, viewport_half_pixel), 512 the high-res
HUD (2026-12-04; off anyway unless HALO_XENON_HIRES_HUD=1) */
static BOOL xenon_fix(long bit)
{
	static long off = -1;

	if (off < 0)
	{
		const char *setting = getenv("HALO_XENON_FIX_OFF");

		off = setting ? atol(setting) : 0;
	}
	return (off & bit) == 0;
}

/* (for the game's own files: rasterizer_xbox_decals.c) */
long xenon_fix_on(long bit)
{
	return xenon_fix(bit);
}

static BOOL xenon_threaded(void);
static BOOL xenon_drawing(void);

static int xenon_targets_wanted(void)
{
	static int wanted = -1;

	if (wanted < 0)
	{
		wanted = 4;
		/* (with HALO_XENON_HOOK_THREAD this is first asked by xenon_threaded, before any frame is
		handed over: the screen's copy below is made on the game's thread while no other has the GPU) */
		/* (the screen's copy is asked for at once, not in the middle of a frame) */
		if (wanted >= 4)
			xenon_gpu_screen_copy();
	}
	return wanted;
}

static int xenon_target(struct xenon_cv *cv, const D3DSurface *surface, unsigned int *level)
{
	struct xgpu_texture_description description;
	unsigned long index, one, offset;
	int wanted = xenon_targets_wanted();
	BOOL small;

	if (!wanted || !surface->Data)
		return 0;
	for (index = 0; index < 8 && xenon_targets[index].data; index++)
	{
		offset = 0;
		for (one = 0; one < xenon_targets[index].levels; one++)
		{
			if (surface->Data == xenon_targets[index].data + offset)
			{
				*level = (unsigned int)one;
				return xenon_targets[index].handle;
			}
			offset += (xenon_targets[index].width >> one) * (xenon_targets[index].height >> one) * xenon_targets[index].texel_bytes;
		}
	}
	xgpu_texture_describe(surface->Format, surface->Size, &description);
	small = !description.linear && description.width == description.height &&
		(description.width == 128 ? description.format == D3DFMT_A8R8G8B8 || description.format == D3DFMT_R5G6B5 :
		wanted >= 2 && description.width == 64 && description.format == D3DFMT_A8R8G8B8);
	if (index == 8 || (!small && !(wanted >= 3 && description.linear && description.width == 320 && description.height == 240 &&
		description.format == D3DFMT_LIN_A8R8G8B8)))
	{
		return 0;
	}
	xenon_targets[index].data = surface->Data;
	xenon_targets[index].width = description.width;
	xenon_targets[index].height = description.height;
	xenon_targets[index].texel_bytes = description.format == D3DFMT_R5G6B5 ? 2 : 4;
	xenon_targets[index].levels = small && description.width == 128 && description.format != D3DFMT_R5G6B5 ? 4 : 1;
	xenon_targets[index].handle = xenon_gpu_target((unsigned int)description.width, (unsigned int)description.height,
		(unsigned int)xenon_targets[index].levels, !small);
	xenon_targets_known++;
	*level = 0;
	return xenon_targets[index].handle;
}

/* the console's picture behind a texture the game draws into, or 0 */
static int xenon_target_texture(DWORD data)
{
	unsigned long index;

	for (index = 0; index < 8 && xenon_targets[index].data; index++)
		if (xenon_targets[index].data == data)
			return xenon_targets[index].handle;
	return 0;
}

/* the hidden picture the size of the screen: the depth buffer's memory, as colours. (Never by the
address alone: the depth buffer itself is at the same one) */
static BOOL xenon_hidden_picture(DWORD data, DWORD format, DWORD size)
{
	struct xgpu_texture_description description;

	if (xenon_targets_wanted() < 4 || !data || data != device.depth_buffer.Data)
		return FALSE;
	xgpu_texture_describe(format, size, &description);
	return description.linear && description.format == D3DFMT_LIN_A8R8G8B8;
}

/* Visibility tests, counted in a copy of the frame's depth (2026-12-03; xbox360/graphics/xgpu.c). As the
Mac: the game never waits; a test's count arrives two frames after it, and until then its slot gives
the slot's earlier count. With no batch free the test is dropped, and the glow stays as it was. (The
flares' slots and their "first test" numbers: rasterizer_lights.c.) The tests are not drawn.
The recorder writes each test down (a rectangle, then its end, as two entries of the frame's list); the hand-off puts it in
its batch, and the counts it collects go back in the list's outbox (xenon_outbox), which the recorder copies into the device
once that list is done (xenon_outbox_take). */
#define XENON_VISIBILITY_BATCHES 2
#define XENON_VISIBILITY_TESTS 2048
static struct
{
	unsigned short slots[XENON_VISIBILITY_TESTS];
	ULONGLONG tests[XENON_VISIBILITY_TESTS];
	float areas[XENON_VISIBILITY_TESTS];
	unsigned char drawn[XENON_VISIBILITY_TESTS];
	unsigned long count, sent;   /* (sent: the frame it was handed over in, 0: not yet) */
} xenon_visibility_batches[XENON_VISIBILITY_BATCHES];
static int xenon_visibility_fill;   /* the batch tests go into, or -1 */
static RECORDER_LOCAL BOOL xenon_visibility_active;
static unsigned long xenon_visibility_dropped, xenon_visibility_read, xenon_visibility_seen;
/* (the game's thread's, with HALO_XENON_HOOK_THREAD: the test begun has had its rectangle written down) */
static RECORDER_LOCAL BOOL xenon_main_visibility_drawn;
static unsigned long xenon_main_visibility_lost;

/* What the hand-off gives back with a list it has done: the visibility counts it collected (xenon_d3d_direct.inl). It
writes the outbox while the list is its own, the recorder reads it once the list is back */
struct xenon_outbox
{
	unsigned long visibility_count;
	struct
	{
		unsigned short slot;
		GLuint known;
		ULONGLONG test;
	} visibility[XENON_VISIBILITY_TESTS * XENON_VISIBILITY_BATCHES];
};
/* the outbox of the list the hand-off is doing */
static struct xenon_outbox *xenon_out;

static BOOL xenon_visibility_on(void)
{
	static int state = -1;

	if (state < 0)
	{
		/* (asked first by xenon_lists_ready, before any list is handed over) */
		if (!xenon_fix(32))
			state = 0;
		else if (xenon_drawing())
			state = xenon_gpu_visibility_start() ? 1 : 0;
		else
			return FALSE;
	}
	return state > 0;
}

static void xenon_visibility_begin(void)
{
	if (xenon_visibility_active)
		return;
	xenon_visibility_active = TRUE;
	xenon_main_visibility_drawn = FALSE;
}

/* a test's rectangle, from the game's state at its draw (the game's thread) */
struct xenon_visibility_test
{
	float left, top, right, bottom, depth, area;
	unsigned int function, reference, mask;
	unsigned int from, to;   /* the player's part of the screen that it lies in, as a draw's scissor has it; to 0: all of it */
};

/* the hooks' side: the test into the batch being filled, and to the GPU */
static void xenon_visibility_put(const struct xenon_visibility_test *test, BOOL fresh)
{
	int batch = xenon_visibility_fill;
	unsigned long at;

	if (batch < 0 || xenon_visibility_batches[batch].count >= XENON_VISIBILITY_TESTS)
		return;
	at = xenon_visibility_batches[batch].count;
	/* (fresh: written down by the game's thread, whose begin did not reach this batch) */
	if (fresh)
		xenon_visibility_batches[batch].drawn[at] = 0;
	if (xenon_visibility_batches[batch].drawn[at])
		return;
	xenon_visibility_batches[batch].areas[at] = test->area;
	xenon_visibility_batches[batch].drawn[at] = 1;
	xenon_gpu_visibility_test(batch, (unsigned int)at, test->left, test->top, test->right, test->bottom, test->depth,
		test->function, test->reference, test->mask, test->from, test->to);
}

/* the hooks' side: the test has ended; TRUE when its count will come */
static BOOL xenon_visibility_ended(unsigned long index, ULONGLONG test)
{
	int batch = xenon_visibility_fill;

	if (batch >= 0 && xenon_visibility_batches[batch].count < XENON_VISIBILITY_TESTS &&
		xenon_visibility_batches[batch].drawn[xenon_visibility_batches[batch].count])
	{
		unsigned long at = xenon_visibility_batches[batch].count++;

		xenon_visibility_batches[batch].slots[at] = (unsigned short)index;
		xenon_visibility_batches[batch].tests[at] = test;
		return TRUE;
	}
	xenon_visibility_dropped++;
	return FALSE;
}

static BOOL xenon_visibility_entry(BOOL end, unsigned long index, ULONGLONG number, const struct xenon_visibility_test *rectangle);

/* a test's rectangle is noted and nothing is drawn. The game's one faces the viewer, in game pixels
(rasterizer_xbox_widgets.c): its shader's constants and the conversion to the console's picture leave x
and y as they are, and z turned round when depth is reversed. FALSE: what is drawn now leaves something
in the picture, so it is no test's */
static BOOL xenon_visibility_note(float left, float top, float right, float bottom, float z)
{
	float across, down, depth, half, square[4];
	struct xenon_view_place place;
	/* (a pixel the stencil test rejects is not counted: the gun marks its own, and hides its own lights) */
	BOOL stencil = D3D__RenderState[D3DRS_STENCILENABLE] != 0 && xenon_fix(4);
	struct xenon_visibility_test test;

	if (!xenon_visibility_active || !xenon_visibility_on() || (D3D__RenderState[D3DRS_COLORWRITEENABLE] & 0xFFFFFFFF) ||
		D3D__RenderState[D3DRS_ZWRITEENABLE])
		return FALSE;
	if (xenon_main_visibility_drawn)
		return TRUE;
	if (!(recording.viewport_scale[0] > 0.0f) || !(recording.viewport_scale[1] < 0.0f))
		return TRUE;
	xenon_view_now(&place);
	across = place.across;
	down = place.down;
	depth = xgpu_reversed_depth ? 1.0f - z : z;
	if (xgpu_reversed_depth && D3D__RenderState[D3DRS_SOLIDOFFSETENABLE] && recording.viewport_scale[2] != 0.0f)
		depth += -dword_to_float(D3D__RenderState[D3DRS_POLYGONOFFSETZOFFSET]) / recording.viewport_scale[2];
	/* (2026-12-04) where the GPU draws the square: the shaders add half a game pixel (OpenGL's pixel
	centres) and the viewport takes half a screen pixel back (xgpu.c, viewport_half_pixel) */
	half = xenon_fix(256) ? 0.5f : 0.0f;
	view_square(&place, left + (float)UI_OFFSET, top, right + (float)UI_OFFSET, bottom, half, square);
	test.left = square[0];
	test.top = square[1];
	test.right = square[2];
	test.bottom = square[3];
	/* (what lies past the view's edge is not drawn, so not counted) */
	if (place.part)
	{
		test.left = test.left > (float)place.rectangle[0] ? test.left : (float)place.rectangle[0];
		test.top = test.top > (float)place.rectangle[1] ? test.top : (float)place.rectangle[1];
		test.right = test.right < (float)place.rectangle[2] ? test.right : (float)place.rectangle[2];
		test.bottom = test.bottom < (float)place.rectangle[3] ? test.bottom : (float)place.rectangle[3];
	}
	test.depth = depth;
	test.area = across * down;
	test.function = !stencil ? 7 : D3D__RenderState[D3DRS_STENCILFUNC] ? (unsigned int)(D3D__RenderState[D3DRS_STENCILFUNC] - 0x200) & 7 : 0;
	test.reference = (unsigned int)D3D__RenderState[D3DRS_STENCILREF] & 0xFF;
	test.mask = (unsigned int)D3D__RenderState[D3DRS_STENCILMASK] & 0xFF;
	test.from = place.part ? view_corner(place.rectangle[0], place.rectangle[1]) : 0;
	test.to = place.part ? view_corner(place.rectangle[2], place.rectangle[3]) : 0;
	if (xenon_visibility_entry(FALSE, 0, 0, &test))
		xenon_main_visibility_drawn = TRUE;
	return TRUE;
}

/* a test given as a draw of its rectangle: vertex 0's and vertex 2's position are two opposite corners, packed or whole
(HALO_XENON_LAYER's 1) */
static const float *xenon_immediate_register(unsigned long v, int reg);   /* (xenon_d3d_layer.inl) */
static BOOL xenon_visibility_draw(unsigned long count)
{
	const float *first, *last;

	if (!xenon_visibility_active || count < 4)
		return FALSE;
	first = xenon_immediate_register(0, 0);
	last = xenon_immediate_register(2, 0);
	return xenon_visibility_note(first[0], first[1], last[0], last[1], first[2]);
}

static void xenon_visibility_end(unsigned long index)
{
	ULONGLONG test;

	if (!xenon_visibility_active)
		return;
	xenon_visibility_active = FALSE;
	test = ++device.visibility_ended[index];
	/* (its count is taken to come: if the hand-off's batch has no room, the slot keeps its earlier count) */
	if (xenon_main_visibility_drawn && xenon_visibility_entry(TRUE, index, test, NULL))
		device.query_pending[index] = TRUE;
	else
		xenon_main_visibility_lost++;
	xenon_main_visibility_drawn = FALSE;
}

/* just before a frame's end: its batch goes with it (the hooks' side) */
static void xenon_visibility_seal(unsigned long frame)
{
	int batch = xenon_visibility_fill;

	if (!xenon_visibility_on())
		return;
	if (batch >= 0 && xenon_visibility_batches[batch].count)
	{
		xenon_visibility_batches[batch].sent = frame;
		xenon_visibility_fill = -1;
	}
	else
		batch = -1;
	xenon_gpu_visibility_frame(batch);
}

/* just after it: the counts of the frames before that have come (not of the frame just ended, even
when it has been waited for: as visibility_read_batch), and a free batch for the next frame (the
hooks' side: into the device, or into the outbox of the batch being done) */
/* (HALO_XENON_DRAWFAST's check: the counts by game step, xenon_d3d_drawfast.inl) */
static void xenon_df_visibility_counted(unsigned long frame, unsigned long slot, unsigned int pixels);

static void xenon_visibility_collect(unsigned long frame)
{
	int batch, oldest;

	if (!xenon_visibility_on())
		return;
	for (;;)
	{
		unsigned long test;
		int done;

		oldest = -1;
		for (batch = 0; batch < XENON_VISIBILITY_BATCHES; batch++)
			if (xenon_visibility_batches[batch].sent && (oldest < 0 || xenon_visibility_batches[batch].sent <
				xenon_visibility_batches[oldest].sent))
				oldest = batch;
		if (oldest < 0 || xenon_visibility_batches[oldest].sent >= frame)
			break;
		done = xenon_gpu_visibility_done(oldest);
		if (!done)
		{
			/* (a frame lost on its way to the GPU never comes back) */
			if (frame - xenon_visibility_batches[oldest].sent < 120)
				break;
			platform_log("xenon: a frame's visibility tests never came back");
		}
		for (test = 0; done > 0 && test < xenon_visibility_batches[oldest].count; test++)
		{
			unsigned long slot = xenon_visibility_batches[oldest].slots[test];
			float area = xenon_visibility_batches[oldest].areas[test];
			unsigned int pixels = xenon_gpu_visibility_count(oldest, (unsigned int)test);
			GLuint known = area > 1.0f ? (GLuint)((float)pixels / area + 0.5f) : pixels;

			xenon_df_visibility_counted(xenon_visibility_batches[oldest].sent, slot, pixels);

			if (!xenon_out)
			{
				device.visibility_known[slot] = known;
				device.visibility_counted[slot] = xenon_visibility_batches[oldest].tests[test];
			}
			else if (xenon_out->visibility_count < XENON_VISIBILITY_TESTS * XENON_VISIBILITY_BATCHES)
			{
				xenon_out->visibility[xenon_out->visibility_count].slot = (unsigned short)slot;
				xenon_out->visibility[xenon_out->visibility_count].known = known;
				xenon_out->visibility[xenon_out->visibility_count].test = xenon_visibility_batches[oldest].tests[test];
				xenon_out->visibility_count++;
			}
			xenon_visibility_read++;
			xenon_visibility_seen += pixels != 0;
		}
		xenon_gpu_visibility_free(oldest);
		xenon_visibility_batches[oldest].count = xenon_visibility_batches[oldest].sent = 0;
	}
	for (batch = 0; batch < XENON_VISIBILITY_BATCHES && xenon_visibility_fill < 0; batch++)
		if (!xenon_visibility_batches[batch].sent)
			xenon_visibility_fill = batch;
	if (frame % 300 == 0)
	{
		unsigned int microseconds, frames, pixels;

		xenon_gpu_visibility_cost(&microseconds, &frames, &pixels);
		platform_log("xenon: in 300 frames: %lu visibility tests counted, %lu of them with pixels seen, %lu dropped; counting took "
			"%u us in %u frames, %u pixels", xenon_visibility_read, xenon_visibility_seen, xenon_visibility_dropped, microseconds, frames, pixels);
		xenon_visibility_read = xenon_visibility_seen = xenon_visibility_dropped = 0;
	}
}

extern volatile unsigned long xenon_texture_cache_generation;
extern volatile unsigned long xenon_texture_write_serial;
static BOOL xenon_hires_hud(void);

/* what the next call goes into */
static void xenon_look_into(struct xenon_cv *cv)
{
	const D3DSurface *surface = recording.render_target;

	if (!surface || surface == &device.back_buffer)
	{
		if (xenon_into.surface)
			memset(&xenon_into, 0, sizeof(xenon_into));
		return;
	}
	if (xenon_into.surface == surface && xenon_into.data == surface->Data && xenon_into.format == surface->Format &&
		xenon_into.size == surface->Size && xenon_into.known == xenon_targets_known)
		return;
	xenon_into.level = 0;
	xenon_tables_enter();
	xenon_into.target = xenon_target(cv, surface, &xenon_into.level);
	xenon_tables_leave();
	xenon_into.effect = FALSE;
	xenon_into.off_screen = 0;
	if (!xenon_into.target)
	{
		struct xgpu_texture_description description;

		xenon_into.effect = xenon_hidden_picture(surface->Data, surface->Format, surface->Size) && xenon_gpu_screen_copy() != 0;
		xgpu_texture_describe(surface->Format, surface->Size, &description);
		xenon_into.off_screen = description.width << 20 | description.height << 8 | (description.format & 0xff);
	}
	xenon_into.surface = surface;
	xenon_into.data = surface->Data;
	xenon_into.format = surface->Format;
	xenon_into.size = surface->Size;
	xenon_into.known = xenon_targets_known;
}

/* what xenon_gpu_vertex_shader said of each of the game's vertex programs
(by the program's id; the OpenGL renderer keeps its compiled shaders in the
program too, vertex_shader_object.shader) */
struct xenon_program
{
	const struct vertex_shader_object *program;
	unsigned long packed_mask;
	int shader;
	unsigned int inputs, stride;
	/* a bit for each texture coordinate whose fourth number this vertex
	program writes (the others leave it at 1): for the shortened pixel
	shaders, xenon_pixel_shader_get */
	unsigned int writes_fourth;
};
static struct xenon_program xenon_programs[XENON_PROGRAMS];
static unsigned long xenon_program_count;

/* (2026-12-05) The high-res HUD's meters (shield and health, ammo) kept from their second level, half
each way: on by default (2026-12-05, run "rec":
-8 MB of GPU textures on Blood Gulch, no visible change), HALO_XENON_HUD_METERS=full keeps the largest
level, as before. Said at start, with the drawing (xenon_drawing). */
static int xenon_hud_meters_half(void)
{
	return 1;
}

static BOOL xenon_drawing(void)
{
	static int state;   /* 0 not asked, 1 on, -1 off */

	if (!state)
	{
		const char *setting = getenv("HALO_XENON_DRAW");

		xenon_gpu_direct_start();
		state = setting && setting[0] == '1' && xenon_gpu_ready() ? 1 : -1;
		if (state > 0)
		{
			/* (the recorded shader texts were generated with this on, as the
			OpenGL renderer sets it when it starts) */
			xgpu_reversed_depth = config_boolean("display.reversed_depth");
			platform_log("xenon: drawing on the console's GPU; depth %s", xgpu_reversed_depth ? "reversed" : "as the Xbox's");
			(void)xenon_hud_meters_half();
		}
	}
	return state > 0;
}

/* ---------- missing shaders saved to the data drive (2026-12-06)

When a generated shader's compiled form is not in the shader file (and the Mac's shader server is
not asked, as with the hooks' thread on), its text is saved to the data drive, once a run for each
fingerprint and variant, so that the Mac can put it into the next shader file (which fetches the folder and turns it into the shader server's form):
  ./missing_shaders/<f or v>_<fingerprint>_<variant>.txt
holding the text exactly as generated (its FNV-1a is the fingerprint), variant in hex (0: as
generated). A file already there is left alone, so sessions do not write the same one again.
The thread that finds a shader missing (the hooks' thread, which must not wait for the drive) only
hands its text to a slot here and never waits: a full set of slots drops it, and it is offered again
when it is next looked for. The game's thread writes at most one file a frame
(xenon_shader_save_drain, from xenon_d3d_present), at most XENON_SAVE_MOST a run, through the
drive's lock. HALO_XENON_SAVE_SHADERS=0 turns it off. */
#include <unistd.h>
#define XENON_SAVE_SLOTS 16
#define XENON_SAVE_MOST 64
struct xenon_shader_save
{
	int state;              /* 0 free, 1 being filled, 2 ready for the game's thread */
	int stage;              /* 0 vertex, 1 pixel */
	unsigned int hash, variant;
	char *text;             /* malloc'd: freed by the game's thread */
	char note[192];         /* what the draw that asked for it had, for the log */
};
static struct xenon_shader_save xenon_shader_saves[XENON_SAVE_SLOTS];
static int xenon_shader_saves_off = -1;

/* any thread; never waits. TRUE: the text was taken (and is freed by the drain, not the caller) */
static BOOL xenon_shader_save_offer(int stage, unsigned int hash, unsigned int variant, char *text, const char *note)
{
	int index;

	if (xenon_shader_saves_off < 0)
	{
		const char *setting = getenv("HALO_XENON_SAVE_SHADERS");

		xenon_shader_saves_off = setting && setting[0] == '0';
	}
	if (xenon_shader_saves_off)
		return FALSE;
	for (index = 0; index < XENON_SAVE_SLOTS; index++)
	{
		struct xenon_shader_save *slot = &xenon_shader_saves[index];
		int expected = 0;

		if (!__atomic_compare_exchange_n(&slot->state, &expected, 1, 0, __ATOMIC_ACQUIRE, __ATOMIC_RELAXED))
			continue;
		slot->stage = stage;
		slot->hash = hash;
		slot->variant = variant;
		slot->text = text;
		snprintf(slot->note, sizeof(slot->note), "%s", note ? note : "");
		__atomic_store_n(&slot->state, 2, __ATOMIC_RELEASE);
		return TRUE;
	}
	return FALSE;
}

/* the game's thread, once a frame: at most one file written */
static void xenon_shader_save_drain(void)
{
	static int written, folder_made, said_full;
	int index;

	for (index = 0; index < XENON_SAVE_SLOTS; index++)
	{
		struct xenon_shader_save *slot = &xenon_shader_saves[index];
		char path[96];
		FILE *there;
		BOOL wrote = FALSE;

		if (__atomic_load_n(&slot->state, __ATOMIC_ACQUIRE) != 2)
			continue;
		snprintf(path, sizeof(path), "./missing_shaders/%c_%08x_%x.txt", slot->stage ? 'f' : 'v', slot->hash,
			slot->variant);
		if (written >= XENON_SAVE_MOST)
		{
			if (!said_full)
				platform_log("xenon: %d missing shaders saved in this run, the most: %s and later ones not saved", written, path);
			said_full = 1;
		}
		else if ((there = fopen(path, "rb")) != NULL)
		{
			fclose(there);
			platform_log("xenon: missing %s shader %08x (variant %x) already saved on the drive (%s)%s%s",
				slot->stage ? "pixel" : "vertex", slot->hash, slot->variant, path, slot->note[0] ? "; " : "", slot->note);
		}
		else
		{
			size_t length = strlen(slot->text);
			FILE *file;

			if (!folder_made)
			{
				/* (newlib's, sys/stat.h: the port's own sys/stat.h stands in front of it here) */
				extern int mkdir(const char *path, unsigned int mode);

				mkdir("./missing_shaders", 0777);
				folder_made = 1;
			}
			file = fopen(path, "wb");
			if (file)
			{
				wrote = fwrite(slot->text, 1, length, file) == length;
				if (fclose(file) != 0)
					wrote = FALSE;
			}
			if (wrote)
			{
				written++;
				platform_log("xenon: missing %s shader %08x (variant %x) saved to %s, %lu bytes%s%s",
					slot->stage ? "pixel" : "vertex", slot->hash, slot->variant, path, (unsigned long)length,
					slot->note[0] ? "; " : "", slot->note);
			}
			else
			{
				/* (a half-written file would be taken for a whole one next session) */
				unlink(path);
				platform_log("xenon: missing %s shader %08x (variant %x) could not be saved to %s",
					slot->stage ? "pixel" : "vertex", slot->hash, slot->variant, path);
			}
		}
		free(slot->text);
		slot->text = NULL;
		__atomic_store_n(&slot->state, 0, __ATOMIC_RELEASE);
		if (wrote)
			break;
	}
}

/* program NULL: the fixed-function pipeline's (immediate mode only; its
positions are transformed on the processor, as D3DDevice_End does). immediate:
no vertex layout to report. */
/* ahead: before any draw asks for it (xenon_shaders_prepare): NULL, and no entry, when the shader file does not have it */
static struct xenon_program *xenon_program_make(struct vertex_shader_object *program, unsigned long packed_mask, BOOL immediate, BOOL ahead);

static struct xenon_program *xenon_program_get(struct xenon_cv *cv, struct vertex_shader_object *program, unsigned long packed_mask, BOOL immediate)
{
	struct xenon_program *made;
	unsigned long index, count;

	/* (asked for by every draw: where it was found last, by the program's address) */
	unsigned char *const place = &cv->lately[((unsigned long)program >> 4 ^ (unsigned long)program >> 10 ^ packed_mask) % 64];

	/* (without the tables' lock: an entry is counted once it is filled in, and never changes) */
	count = __atomic_load_n(&xenon_program_count, __ATOMIC_ACQUIRE);
	if (*place < count && xenon_programs[*place].program == program && xenon_programs[*place].packed_mask == packed_mask)
		return &xenon_programs[*place];
	for (index = 0; index < count; index++)
	{
		if (xenon_programs[index].program == program && xenon_programs[index].packed_mask == packed_mask)
		{
			*place = (unsigned char)index;
			return &xenon_programs[index];
		}
	}
	xenon_tables_enter();
	made = xenon_program_make(program, packed_mask, immediate, FALSE);
	xenon_tables_leave();
	return made;
}

/* the first uses of vertex programs and pixel shaders: what each costs the picture it falls in, while every other recorder
waits for the tables' lock (2026-12-21: the longest drawing in c40's and b40's fights are pictures with one). Written with
that lock; the line is the game's thread's, every 300 frames (xenon_first_uses_line) */
static struct
{
	unsigned long count[2], frame, in_frame, most_in_frame;   /* [0] vertex programs, [1] pixel shaders */
	unsigned long text[2], ready[2];                          /* time base ticks: its text made and hashed; the shader made ready */
	unsigned long other_names;                                /* keys whose shader was there under another (xenon_pixel_shader_ask) */
	BOOL ahead;                                               /* (being made before any draw asks: not counted) */
} xenon_first_uses;
static unsigned long xenon_frame_number;

/* the time base's lower half (only differences are used) */
static inline unsigned long xenon_first_use_ticks(void)
{
	unsigned long now;

	__asm__ volatile("mftbl %0" : "=r"(now));
	return now;
}

static void xenon_first_use(int kind, unsigned long from, unsigned long text_done)
{
	unsigned long now = xenon_first_use_ticks();

	if (xenon_first_uses.ahead)
		return;
	xenon_first_uses.count[kind]++;
	xenon_first_uses.text[kind] += text_done - from;
	xenon_first_uses.ready[kind] += now - text_done;
	if (xenon_first_uses.frame != xenon_frame_number)
		xenon_first_uses.frame = xenon_frame_number, xenon_first_uses.in_frame = 0;
	xenon_first_uses.in_frame += (unsigned long)(now - from);
	if (xenon_first_uses.in_frame > xenon_first_uses.most_in_frame)
		xenon_first_uses.most_in_frame = xenon_first_uses.in_frame;
}

static void xenon_first_uses_line(void)
{
	if (xenon_first_uses.count[0] || xenon_first_uses.count[1] || xenon_first_uses.other_names)
		platform_log("xenon: first uses, last 300 frames: %lu vertex programs (their text %.1f ms, made ready %.1f ms), %lu pixel "
			"shaders (%.1f, %.1f), %lu more keys of shaders there were; the most in one picture %.1f ms", xenon_first_uses.count[0],
			xenon_first_uses.text[0] / 49875.0, xenon_first_uses.ready[0] / 49875.0, xenon_first_uses.count[1],
			xenon_first_uses.text[1] / 49875.0, xenon_first_uses.ready[1] / 49875.0, xenon_first_uses.other_names,
			xenon_first_uses.most_in_frame / 49875.0);
	memset(&xenon_first_uses, 0, sizeof(xenon_first_uses));
}

/* the generated text writes a texture coordinate as "oT<n>.<components> = ": <n>'s bit when the fourth number is among them;
after: what follows the "oT" */
static unsigned int xenon_text_fourth(const char *after)
{
	const char *component = after + 2;

	if (after[0] < '0' || after[0] > '3' || after[1] != '.')
		return 0;
	for (; *component == 'x' || *component == 'y' || *component == 'z' || *component == 'w'; component++)
		if (*component == 'w' && !strncmp(component + strspn(component, "xyzw"), " = ", 3))
			return 1u << (after[0] - '0');
	return 0;
}

/* a new entry, with the tables' lock (another recorder may have made it meanwhile) */
static struct xenon_program *xenon_program_make(struct vertex_shader_object *program, unsigned long packed_mask, BOOL immediate, BOOL ahead)
{
	struct xenon_program *entry;
	unsigned long first_use = xenon_first_use_ticks(), text_done;
	unsigned long index, hash = 2166136261UL;
	const unsigned char *c;
	char *source;

	for (index = 0; index < xenon_program_count; index++)
		if (xenon_programs[index].program == program && xenon_programs[index].packed_mask == packed_mask)
			return &xenon_programs[index];
	if (xenon_program_count == XENON_PROGRAMS)
		return NULL;
	entry = &xenon_programs[xenon_program_count];
	entry->program = program;
	entry->packed_mask = packed_mask;
	source = program ? nv2a_vertex_shader_to_glsl(program->instructions, program->instruction_count, packed_mask, NULL) :
		nv2a_fixed_function_glsl();
	/* (the fixed-function pipeline hands its inputs on whole: all four may be set) */
	entry->writes_fourth = program ? 0 : 0xF;
	for (c = (const unsigned char *)source; *c; c++)
	{
		hash = ((hash ^ *c) * 16777619UL) & 0xFFFFFFFFUL;
		if (*c == 'T' && program && c != (const unsigned char *)source && c[-1] == 'o')
			entry->writes_fourth |= xenon_text_fourth((const char *)c + 1);
	}
	text_done = xenon_first_use_ticks();
	entry->shader = xenon_gpu_vertex_shader((unsigned int)hash, &entry->inputs, &entry->stride);
	if (ahead && !entry->shader)
	{
		free(source);
		return NULL;
	}
	/* (not in the shader file: the Mac compiles it from the text, if it is listening) */
	if (!entry->shader && xenon_gpu_shader_from_source((unsigned int)hash, 0, source, 0, 0))
		entry->shader = xenon_gpu_vertex_shader((unsigned int)hash, &entry->inputs, &entry->stride);
	/* (its text to the data drive, for the next shader file) */
	if (!entry->shader)
	{
		char note[64];

		snprintf(note, sizeof(note), "vertex program %lu, packed inputs %lx", program ? program->id : 0, packed_mask);
		if (xenon_shader_save_offer(0, (unsigned int)hash, 0, source, note))
			source = NULL;
	}
	free(source);
	if (!entry->shader)
		platform_log("xenon: no compiled shader for vertex program %lu (fingerprint %08lx, packed inputs %lx%s): "
			"its draws are skipped", program ? program->id : 0, hash, packed_mask, immediate ? ", immediate mode" : "");
	else if (immediate || !(ahead ? program : recording.vertex_shader))
		platform_log("xenon: vertex program %lu (immediate mode) is shader %08lx, inputs %x", program ? program->id : 0, hash,
			entry->inputs);
	else
	{
		/* (and the vertex layout its first draw has, or made ahead its own, which no draw has differed from so far: register,
		stream, type, offset, whether the stream is set) */
		const struct vertex_shader_object *declaration = ahead ? program : recording.vertex_shader;
		char layout[400];
		unsigned long at = 0;

		layout[0] = 0;
		for (index = 0; index < declaration->element_count && at < sizeof(layout) - 40; index++)
		{
			const struct vertex_element *element = &declaration->elements[index];

			at += (unsigned long)snprintf(layout + at, sizeof(layout) - at, " v%u:s%u:t%02x+%u%s", element->reg, element->stream,
				element->type, element->offset, ahead || recording.streams[element->stream].data ? "" : "(unset)");
		}
		platform_log("xenon: vertex program %lu is shader %08lx, inputs %x; layout%s", program->id, hash, entry->inputs, layout);
	}
	__atomic_store_n(&xenon_program_count, xenon_program_count + 1, __ATOMIC_RELEASE);
	if (!ahead)
		xenon_first_use(0, first_use, text_done);
	return entry;
}

/* one input of count vertices, as four floats each, into out (a vertex every out_stride bytes):
xenon_vertex_convert_input (2026-12-05: the kind chosen once for all the vertices, no division,
nothing stored and loaded back; the same bits as before) */
#include "xenon_vertex_convert.h"
#include "xenon_immediate_packed.h"
#include "platform/graphics/xenon_drawfast.h"
#include "platform/graphics/xenon_drawopt.h"
#include "xbox360/system/xenon_waits.h"
#include "xenon_d3d_drawopt.inl"

/* ---------- vertices that do not change, converted once

Converting a frame's vertices took about 200 ms on the console (2026-11-30: 150,000 vertices, most of them the level's and
the models' own, the same bytes every frame). Vertices drawn again and again with the same bytes are converted into memory
that stays, and drawn from there from then on; those whose bytes change are converted each frame as before. A copy belongs
to a vertex buffer (xenon_vertex_spans.h has the rule). It also
holds the values of the registers no stream supplies, which are part of its key: left out of it until 2026-12-01, a model
was kept with the colour its first draw had, for good, and the sky of every level was pale.
A kept copy must hold what the game's memory holds: until 2026-12-01 a range was kept the second time it was drawn with the
same eleven sampled words, and models whose vertices were still arriving from the drive were kept wrong. (Until 2026-12-21
there was a second table, by the range drawn, for HALO_XENON_KEEP_SPANS=0.) */
static unsigned long xenon_frame_number;

/* the sixteen parts' hashes; part >= 0: that part's alone, into out[part] */
static void xenon_vertex_parts(const unsigned long *base, const unsigned long *bytes, int part, unsigned long *out)
{
	unsigned long index, block;
	int stream, one;

	/* (HALO_XENON_DRAWFAST's 2: a sum without multiplies, xenon_drawfast.c) */
	if (xenon_drawfast_on(XENON_DF_PARTS))
	{
		xenon_df_parts_game(base, bytes, part, out);
		return;
	}
	for (one = 0; one < 16; one++)
		if (part < 0 || part == one)
			out[one] = 2166136261UL;
	for (stream = 0; stream < 2; stream++)
	{
		const unsigned long *words = (const unsigned long *)base[stream];
		unsigned long count = bytes[stream] / 4;

		if (part < 0)
		{
			for (index = 0; index < count; index++)
				out[(index >> 6) & 15] = (out[(index >> 6) & 15] ^ words[index]) * 16777619UL;
		}
		else
		{
			for (block = (unsigned long)part << 6; block < count; block += 1024)
				for (index = block; index < block + 64 && index < count; index++)
					out[part] = (out[part] ^ words[index]) * 16777619UL;
		}
	}
}

/* A copy for each vertex buffer, not for each range drawn of it (xenon_vertex_spans.h has the rule and
why). */
static unsigned long xenon_vertex_sample(const unsigned long *base, const unsigned long *bytes);
#include "xenon_vertex_spans.h"
static struct xenon_span xenon_spans[XENON_SPANS];
static struct xenon_span_counts xenon_span_counts;
static struct xenon_room xenon_span_room;
void *xenon_gpu_kept_again(unsigned int offset);

static unsigned long xenon_vertex_sample(const unsigned long *base, const unsigned long *bytes)
{
	unsigned long hash = 2166136261UL, stream, index;

	for (stream = 0; stream < 2; stream++)
	{
		if (!base[stream] || bytes[stream] < 8)
			continue;
		for (index = 0; index < 12; index++)
		{
			DWORD word;

			memcpy(&word, (const unsigned char *)base[stream] + ((bytes[stream] - 4) / 11 * index & ~3UL), 4);
			hash = (hash ^ word) * 16777619UL;
		}
	}
	return hash;
}

static BOOL xenon_vertices_convert(struct xenon_cv *cv, const struct xenon_program *entry, unsigned long first, unsigned long count,
	unsigned char *target);

/* what of a vertex shader's inputs the streams give (struct xenon_supply, xenon_d3d_convert.inl) */
static const struct xenon_supply *xenon_supply_get(struct xenon_cv *cv, const struct xenon_program *entry,
	const struct vertex_shader_object *declaration)
{
	struct xenon_supply *supply = &cv->supplies[entry - xenon_programs];
	unsigned char streams = (unsigned char)((recording.streams[0].data != 0) | (recording.streams[1].data != 0) << 1);
	unsigned int given = 0;
	unsigned long index;

	if (supply->declaration == declaration && supply->streams == streams)
		return supply;
	supply->declaration = declaration;
	supply->streams = streams;
	supply->own_known = 0;
	supply->used = 0;
	for (index = 0; index < declaration->element_count; index++)
	{
		const struct vertex_element *element = &declaration->elements[index];

		if (element->stream >= 2)
			supply->used |= 4;
		else if (element->type != D3DVSDT_NONE && (streams >> element->stream & 1))
		{
			supply->used |= (unsigned char)(1 << element->stream);
			given |= 1u << element->reg;
		}
	}
	supply->missing = entry->inputs & ~given & ((1u << XGPU_VERTEX_ATTRIBUTE_COUNT) - 1);
	return supply;
}

/* (2026-12-21) what converting vertices costs the pictures, for the log: xenon_frame_end adds up the recorders' */
static struct { unsigned long times[2], kilobytes[2], ticks[2], most; } xenon_converted;

static void xenon_vertices_converted(struct xenon_cv *cv, int kept, unsigned long bytes, unsigned long from)
{
	const unsigned long took = xenon_first_use_ticks() - from;

	cv->converted[kept].times++;
	cv->converted[kept].bytes += bytes;
	cv->converted[kept].ticks += took;
	cv->converted_in_frame += took;
}

/* the largest copy asked for since the start, for the log (changed with the tables' lock) */
static unsigned int xenon_span_largest;

/* a copy of the whole interval wanted of a buffer (xenon_span_ask said 2). Called and returns with the tables' lock held, and
lets it go while the vertices are converted (xenon_vertex_spans.h). TRUE: made */
static BOOL xenon_span_copy(struct xenon_cv *cv, const struct xenon_program *entry, struct xenon_span *span)
{
	struct xenon_span_making making;
	unsigned int at = 0, wanted;
	unsigned char *target;
	BOOL made = FALSE;

	xenon_span_making_begin(span, &making);
	wanted = (unsigned int)((making.count * entry->stride + 15) & ~15UL);
	if (wanted > xenon_span_largest)
		xenon_span_largest = wanted;
	/* (room a copy has left, from an earlier frame; else room never used) */
	if (xenon_room_take(&xenon_span_room, wanted, &at))
		target = xenon_gpu_kept_again(at);
	else
		target = xenon_gpu_kept_space(wanted, &at);
	xenon_tables_leave();
	if (target)
	{
		const unsigned long from = xenon_first_use_ticks();

		xenon_span_making_before(&making);
		made = xenon_vertices_convert(cv, entry, making.first, making.count, target) && xenon_span_making_after(&making);
		if (made)
			xenon_gpu_kept_done(at, (unsigned int)(making.count * entry->stride));
		xenon_vertices_converted(cv, 1, making.count * entry->stride, from);
	}
	xenon_tables_enter();
	made = xenon_span_making_end(&making, made, at, entry->stride, xenon_frame_number, &xenon_span_counts);
	/* (room taken and not used after all goes back) */
	if (target && !made)
		xenon_room_give(&xenon_span_room, at, wanted);
	return made;
}

/* the game's thread, no part being recorded */
static void xenon_vertices_converted_frame(void)
{
	unsigned long in_frame = 0;
	int one, kept;

	for (one = 0; one < XENON_RECORDERS; one++)
	{
		struct xenon_cv *cv = xenon_cvs[one];

		if (!cv)
			continue;
		in_frame += cv->converted_in_frame;
		cv->converted_in_frame = 0;
		for (kept = 0; kept < 2; kept++)
		{
			xenon_converted.times[kept] += cv->converted[kept].times;
			xenon_converted.kilobytes[kept] += cv->converted[kept].bytes >> 10;
			xenon_converted.ticks[kept] += cv->converted[kept].ticks;
		}
		memset(cv->converted, 0, sizeof(cv->converted));
	}
	if (in_frame > xenon_converted.most)
		xenon_converted.most = in_frame;
}

/* which vertex programs the vertices still converted for one frame alone belong to, the three with the most: and what keeps them
from being drawn as the game has them (xenon_vertices_own): inputs no stream gives (a bit each), a third stream, or that the
program has no form for them; none of these: they lie in neither of the two lots, as the ones the game makes anew each frame */
static void xenon_converted_programs_line(void)
{
	char text[260];
	int at = 0, shown, one;

	for (shown = 0; shown < 3; shown++)
	{
		const struct xenon_supply *most_of = NULL;
		unsigned long index, most = 0, which = 0;

		for (index = 0; index < xenon_program_count; index++)
		{
			unsigned long sum = 0;
			const struct xenon_supply *of = NULL;

			for (one = 0; one < XENON_RECORDERS; one++)
				if (xenon_cvs[one] && xenon_cvs[one]->supplies[index].converted)
				{
					of = &xenon_cvs[one]->supplies[index];
					sum += of->converted;
				}
			if (sum > most)
				most = sum, which = index, most_of = of;
		}
		if (!most_of)
			break;
		at += snprintf(text + at, sizeof(text) - at, "%s program %lu %lu KB (inputs not given %x, streams %x, %s)", at ? ";" : "",
			(unsigned long)(xenon_programs[which].program ? xenon_programs[which].program->id : 0), most >> 10, most_of->missing,
			most_of->used,
			most_of->own_known ? most_of->own ? "has a form" : "no form" : "never asked");
		for (one = 0; one < XENON_RECORDERS; one++)
			if (xenon_cvs[one])
				xenon_cvs[one]->supplies[which].converted = 0;
	}
	if (at)
		platform_log("xenon: vertices converted for the frame, the most by vertex program:%s", text);
	for (one = 0; one < XENON_RECORDERS; one++)
		if (xenon_cvs[one])
		{
			unsigned long index;

			for (index = 0; index < xenon_program_count; index++)
				xenon_cvs[one]->supplies[index].converted = 0;
		}
}

static void xenon_vertices_converted_line(void)
{
	platform_log("xenon: vertices converted, last 300 frames: %lu times for the frame, %lu KB, %.1f ms; %lu kept copies, %lu KB, "
		"%.1f ms (none of it with the tables' lock); the most in one picture, every thread's together, %.1f ms; the largest kept copy since the start %u KB", xenon_converted.times[0],
		xenon_converted.kilobytes[0], xenon_converted.ticks[0] / 49875.0, xenon_converted.times[1], xenon_converted.kilobytes[1],
		xenon_converted.ticks[1] / 49875.0, xenon_converted.most / 49875.0, xenon_span_largest >> 10);
	memset(&xenon_converted, 0, sizeof(xenon_converted));
	xenon_converted_programs_line();
}

/* a kept copy that holds these vertices: *offset is where the first is. FALSE: none, the draw's are to be converted */
static BOOL xenon_vertices_kept(struct xenon_cv *cv, const struct xenon_program *entry, const unsigned long *base,
	const struct xenon_supply *supply, unsigned long first, unsigned long count, unsigned int *offset)
{
	const struct vertex_shader_object *declaration = recording.vertex_shader;
	unsigned long also = 2166136261UL ^ ((unsigned long)declaration >> 2), data[2], strides[2], index;
	struct xenon_span *span = NULL;
	unsigned int missing;
	int stream, what;

	/* (the registers the shader reads that no stream supplies: their values are in the copy) */
	for (missing = supply->missing; missing; missing &= missing - 1)
	{
		const unsigned long location = (unsigned long)__builtin_ctz(missing);
		unsigned long words[4];

		memcpy(words, recording.attributes[location], 16);
		for (index = 0; index < 4; index++)
			also = (also ^ words[index] ^ (location << 24)) * 16777619UL;
	}
	for (stream = 0; stream < 2; stream++)
	{
		data[stream] = base[stream] ? base[stream] - first * recording.streams[stream].stride : 0;
		strides[stream] = base[stream] ? recording.streams[stream].stride : 0;
	}
	if (xenon_span_quick(xenon_spans, data, strides, declaration, entry, also, first, count, entry->stride, xenon_frame_number,
		offset, &span) && (!span || xenon_span_as_it_was(span, xenon_frame_number)))
	{
		cv->served++;
		return TRUE;
	}
	xenon_tables_enter();
	if (span)
	{
		xenon_span_recheck(span, entry->stride, xenon_frame_number, &xenon_span_counts);
		what = 0;
	}
	else
		what = xenon_span_ask(xenon_spans, data, strides, declaration, entry, also, first, count, entry->stride,
			xenon_frame_number, &xenon_span_counts, offset, &span);
	if (what == 2 && span && xenon_span_copy(cv, entry, span))
	{
		*offset = span->offset + (unsigned int)((first - span->first) * entry->stride);
		what = 1;
	}
	if (span && span->given_bytes)
	{
		xenon_room_give(&xenon_span_room, span->given_offset, span->given_bytes);
		span->given_bytes = 0;
	}
	xenon_tables_leave();
	return what == 1;
}

/* ---------- vertices drawn as the game has them (Halo 360 FPS, 2026-12-22)

The vertices of the part of the level that is in memory do not change until the next part comes, nor those of the map's models
until the next map, and the GPU can read them in the game's own form (xbox360/graphics/xgpu_vertex_place.h: the vertex
programs get a second form for that). They are copied once, whole, when they are loaded, and each draw of them points in there.
Before, they were converted like all others: each of the 100 to 560 materials for each of the six to eight programs that draw
it, four times for the frame it was drawn in and then into a copy to keep, from the moment its surfaces came into view. When a
room of d20 opened (tick 19596) that was 8 MB, and passes that take a third of a millisecond took 5 to 10 ms, for four
pictures. */
void *xenon_gpu_own_room(int lot, unsigned int bytes);
unsigned int xenon_gpu_own_done(int lot, unsigned int bytes);
unsigned int xenon_gpu_own_kept(const void *at, unsigned int bytes);
const struct xvp_layout *xenon_gpu_own_layout(const unsigned char input[16][4], unsigned int stride_0, unsigned int stride_1);
int xenon_gpu_own_program(int handle, const struct xvp_layout *layout);
void state_copy(void *to, void const *from, unsigned long bytes);   /* game/source/levels/state_copy.c */
void const *level_part_ahead_twin(void const *at, unsigned long bytes);   /* game/source/levels/level_part_ahead.c */
static BOOL xenon_checking(void);
static BOOL xenon_lists_ready(void);
static void xenon_kept_level_ends(void);

#define XENON_OWN_LOTS 2                  /* 0: the level's part; 1: the map's models */
static struct
{
	unsigned long from, bytes;            /* where the game has them; bytes 0: there are none */
	unsigned int address;                 /* and the GPU */
} xenon_own_lots[XENON_OWN_LOTS];
static unsigned long xenon_own_draws;     /* of them, for the log */

/* (the game's thread, between two pictures: game/source/drawing/level_vertices.c) a lot of vertices has just been loaded, from this
address of the machine's to the game's address `end`; first 0: they go, or there are none */
void xenon_d3d_own_vertices(int lot, unsigned long first, const void *end)
{
	static int on = -1;
	const unsigned char *const from = PLATFORM_PHYSICAL_TO_VIRTUAL(first & ~15UL);
	const unsigned long bytes = first && (const unsigned char *)end > from ? (unsigned long)((const unsigned char *)end - from) : 0;
	const void *twin;
	unsigned int address;
	void *room;

	xenon_own_lots[lot].bytes = 0;
	/* (the models' go: that is the end of a level) */
	if (!bytes && lot && xenon_drawing())
		xenon_kept_level_ends();
	if (!bytes)
		return;
	if (on < 0)
		on = !(getenv("HALO_XENON_LEVEL_VERTICES") && getenv("HALO_XENON_LEVEL_VERTICES")[0] == '0') && !xenon_checking();
	/* (the same bytes in the memory the part was prepared in, which stays: no copy) */
	twin = on && !lot && xenon_drawing() && xenon_lists_ready() ? level_part_ahead_twin(from, bytes) : NULL;
	address = twin ? xenon_gpu_own_kept(twin, (unsigned int)bytes) : 0;
	if (address)
	{
		xenon_own_lots[lot].address = address;
		xenon_own_lots[lot].from = (unsigned long)from;
		xenon_own_lots[lot].bytes = bytes;
		platform_log("xenon: the level's vertices: %lu KB, drawn as the game has them, from where the part was prepared", bytes >> 10);
		return;
	}
	room = on && xenon_drawing() && xenon_lists_ready() ? xenon_gpu_own_room(lot, (unsigned int)bytes) : NULL;
	if (!room)
	{
		platform_log("xenon: the %s vertices: %lu KB, converted as they come into view%s", lot ? "models'" : "level's", bytes >> 10,
			on ? " (no room for them)" : "");
		return;
	}
	state_copy(room, from, bytes);
	xenon_own_lots[lot].address = xenon_gpu_own_done(lot, (unsigned int)bytes);
	xenon_own_lots[lot].from = (unsigned long)from;
	xenon_own_lots[lot].bytes = bytes;
	platform_log("xenon: the %s vertices: %lu KB, drawn as the game has them", lot ? "models'" : "level's", bytes >> 10);
}

/* a draw whose vertices are all in those lots: TRUE, and the description says where they are and how they lie */
static BOOL xenon_vertices_own(struct xenon_cv *cv, const struct xenon_program *entry, struct xenon_supply *supply, unsigned long first,
	unsigned long count)
{
	unsigned int at[2] = { 0, 0 };
	unsigned long strides[2], index;
	int stream;

	if (!supply->used || (supply->used & 4) || supply->missing)
		return FALSE;
	for (stream = 0; stream < 2; stream++)
	{
		strides[stream] = supply->used >> stream & 1 ? recording.streams[stream].stride : 0;
		if (strides[stream])
		{
			const unsigned long start = (unsigned long)PLATFORM_PHYSICAL_TO_VIRTUAL(recording.streams[stream].data) + first * strides[stream];
			int lot;

			for (lot = 0; lot < XENON_OWN_LOTS; lot++)
			{
				const unsigned long place = start - xenon_own_lots[lot].from;

				if (place < xenon_own_lots[lot].bytes && count * strides[stream] <= xenon_own_lots[lot].bytes - place)
				{
					at[stream] = xenon_own_lots[lot].address + (unsigned int)place;
					break;
				}
			}
			if (lot == XENON_OWN_LOTS)
				return FALSE;
		}
	}
	if (!supply->own_known || supply->own_strides[0] != strides[0] || supply->own_strides[1] != strides[1])
	{
		const struct vertex_shader_object *declaration = supply->declaration;
		unsigned char input[16][4];

		memset(input, 0, sizeof(input));
		for (index = 0; index < declaration->element_count; index++)
		{
			const struct vertex_element *element = &declaration->elements[index];

			if (element->type != D3DVSDT_NONE && element->reg < 16 && !input[element->reg][0] && strides[element->stream & 1])
			{
				input[element->reg][0] = 1;
				input[element->reg][1] = (unsigned char)element->stream;
				input[element->reg][2] = (unsigned char)element->type;
				input[element->reg][3] = (unsigned char)element->offset;
			}
		}
		supply->own = xenon_gpu_own_layout(input, (unsigned int)strides[0], (unsigned int)strides[1]);
		if (!xenon_gpu_own_program(entry->shader, supply->own))
			supply->own = NULL;
		supply->own_strides[0] = strides[0];
		supply->own_strides[1] = strides[1];
		supply->own_known = 1;
	}
	if (!supply->own)
		return FALSE;
	cv->draw.own_layout = supply->own;
	cv->draw.own_vertices[0] = at[0];
	cv->draw.own_vertices[1] = at[1];
	cv->own++;
	return TRUE;
}

/* the vertices [first, first + count) of the streams, as the shader reads them */
static BOOL xenon_vertices(struct xenon_cv *cv, const struct xenon_program *entry, unsigned long first, unsigned long count, unsigned int *offset,
	int *kept)
{
	const struct xenon_supply *supply = xenon_supply_get(cv, entry, recording.vertex_shader);
	unsigned long base[2] = { 0, 0 }, index;
	unsigned char *target;
	static int keeping = -1;

	if (xenon_vertices_own(cv, entry, &cv->supplies[entry - xenon_programs], first, count))
	{
		*offset = 0;
		*kept = 2;
		return TRUE;
	}
	*kept = 0;
	if (keeping < 0)
	{
		const char *setting = getenv("HALO_XENON_KEEP_VERTICES");

		keeping = !(setting && setting[0] == '0');
	}
	/* (a third stream: not kept) */
	if (keeping && count >= 16 && !(supply->used & 4))
	{
		for (index = 0; index < 2; index++)
			if (supply->used & (1u << index))
				base[index] = (unsigned long)PLATFORM_PHYSICAL_TO_VIRTUAL(recording.streams[index].data) + first * recording.streams[index].stride;
		if (xenon_vertices_kept(cv, entry, base, supply, first, count, offset))
		{
			*kept = 1;
			return TRUE;
		}
	}
	target = xenon_gpu_vertex_space(cv->gpu, (unsigned int)(count * entry->stride), offset);
	{
		const unsigned long from = xenon_first_use_ticks();
		const BOOL made = target && xenon_vertices_convert(cv, entry, first, count, target);

		xenon_vertices_converted(cv, 0, count * entry->stride, from);
		cv->supplies[entry - xenon_programs].converted += count * entry->stride;
		return made;
	}
}

static BOOL xenon_vertices_convert(struct xenon_cv *cv, const struct xenon_program *entry, unsigned long first, unsigned long count,
	unsigned char *target)
{
	const struct vertex_shader_object *declaration = recording.vertex_shader;
	unsigned char *out = target;
	unsigned long location, slot = 0, index, vertex;

	if (!target)
		return FALSE;
	for (location = 0; location < XGPU_VERTEX_ATTRIBUTE_COUNT; location++)
	{
		const struct vertex_element *found = NULL;

		if (!(entry->inputs & (1u << location)))
			continue;
		for (index = 0; index < declaration->element_count; index++)
		{
			const struct vertex_element *element = &declaration->elements[index];

			if (element->reg == location && element->type != D3DVSDT_NONE && recording.streams[element->stream].data)
			{
				found = element;
				break;
			}
		}
		if (found)
		{
			unsigned long stride = recording.streams[found->stream].stride;
			const unsigned char *base = PLATFORM_PHYSICAL_TO_VIRTUAL(recording.streams[found->stream].data);

			xenon_vertex_convert_input(found->type, base + first * stride + found->offset, stride, count, out + slot * 16, entry->stride);
		}
		else
		{
			/* (no stream has it: the value last set for the register) */
			for (vertex = 0; vertex < count; vertex++)
				memcpy(out + vertex * entry->stride + slot * 16, recording.attributes[location], 16);
		}
		slot++;
	}
	return TRUE;
}

static BOOL xenon_trace;
static unsigned long xenon_frame_number;

/* the entry of a vertex program the hooks have made one for (NULL: not yet) */
static const struct xenon_program *xenon_main_program(const void *program, unsigned long packed_mask)
{
	unsigned long index;

	for (index = 0; index < xenon_program_count; index++)
		if ((const void *)xenon_programs[index].program == program && xenon_programs[index].packed_mask == packed_mask)
			return &xenon_programs[index];
	return NULL;
}

/* (what is not drawn yet, counted between reports: the converters' skips and xenon_drawn, xenon_d3d_convert.inl) */

/* ---------- textures */

/* The console's copy of each of the game's textures, by where its pixels are
and what they are. The game's texture cache puts other pixels at an address
it used before, and the OpenGL renderer finds that out by write-protecting
the pages (memory_watch.c), which the console does not have: here a few words
spread over the pixels are compared at each use instead. A texture changed
only between those words is missed (not seen so far). */
/* (the table itself, with its search and what is given up when: xenon_texture_table.h) */
#include "xenon_texture_table.h"
/* Counted up by the game's code that writes into a texture of its own after the texture was first
drawn (the character cache: source/rasterizer/rasterizer_text.c). A texture outside the game's
texture cache whose copy is older than the count is made again, whatever its sampled words say. */
volatile unsigned long xenon_texture_write_serial;
static struct xenon_texture xenon_textures[XENON_TEXTURES];
static struct xenon_texture_counts xenon_texture_counts;

/* (2026-12-21) what making the GPU's copies of the game's textures costs, since it is done while a picture waits: a line with the
others, by whether they were compressed (rows copied) or unpacked to 32 bits first, and the most in one picture */
static struct
{
	unsigned long made[2], kilotexels[2];           /* [0 compressed, 1 unpacked] */
	unsigned long placed;                           /* described where the cache holds them (xenon_stored_texture.h) */
	unsigned long level;                            /* counted up as a level's textures go */
	unsigned long long unpack, hand_over[2];         /* (the time base's ticks) */
	unsigned long frame;
	unsigned long long in_frame, most_in_a_frame;
} xenon_texture_times;

static unsigned long long xenon_texture_times_now(void)
{
	struct timespec now;

	clock_gettime(CLOCK_MONOTONIC, &now);
	return (unsigned long long)now.tv_sec * 1000000ull + (unsigned long long)now.tv_nsec / 1000ull;
}

static void xenon_texture_times_note(int unpacked, unsigned long texels, unsigned long long began,
	unsigned long long unpacked_at)
{
	unsigned long long now = xenon_texture_times_now();

	xenon_texture_times.made[unpacked]++;
	xenon_texture_times.kilotexels[unpacked] += texels >> 10;
	xenon_texture_times.unpack += unpacked_at - began;
	xenon_texture_times.hand_over[unpacked] += now - unpacked_at;
	if (xenon_texture_times.frame != xenon_frame_number)
		xenon_texture_times.frame = xenon_frame_number, xenon_texture_times.in_frame = 0;
	xenon_texture_times.in_frame += now - began;
	if (xenon_texture_times.in_frame > xenon_texture_times.most_in_a_frame)
		xenon_texture_times.most_in_a_frame = xenon_texture_times.in_frame;
}

static void xenon_texture_times_line(void)
{
	if (xenon_texture_counts.other_palette)
		platform_log("xenon: FAULT: %lu textures were asked for with a palette that is not the game's: drawn in its colours",
			xenon_texture_counts.other_palette);
	if (xenon_texture_times.placed)
		platform_log("xenon: textures drawn from where the cache holds them, new since the last line: %lu", xenon_texture_times.placed);
	if (xenon_texture_times.made[0] + xenon_texture_times.made[1])
		platform_log("xenon: textures made for the GPU: %lu compressed (%lu thousand texels) in %.1f ms; %lu unpacked (%lu thousand "
			"texels) in %.1f ms and handed over in %.1f ms; the most in one picture %.1f ms", xenon_texture_times.made[0],
			xenon_texture_times.kilotexels[0], xenon_texture_times.hand_over[0] / 1000.0, xenon_texture_times.made[1],
			xenon_texture_times.kilotexels[1], xenon_texture_times.unpack / 1000.0, xenon_texture_times.hand_over[1] / 1000.0,
			xenon_texture_times.most_in_a_frame / 1000.0);
	{
		unsigned long level = xenon_texture_times.level;

		memset(&xenon_texture_times, 0, sizeof(xenon_texture_times));
		xenon_texture_times.level = level;
	}
}

/* (the game's texture cache: a level's textures go) */
void xenon_textures_level_gone(void)
{
	xenon_texture_times.level++;
}
void xenon_gpu_texture_free(int handle);
#include "xenon_stored_texture.h"

/* the game's texture cache (source/cache/xbox_texture_cache.c) */
extern volatile unsigned long xenon_texture_cache_generation;
extern boolean xenon_texture_cache_holds(const void *address);

static unsigned long xenon_texture_sample(const DWORD *resource, const struct xgpu_texture_description *description)
{
	const unsigned char *base = PLATFORM_PHYSICAL_TO_VIRTUAL(resource[1]);
	unsigned long bytes = xgpu_texture_level_offset(description, 1), hash = 2166136261UL, index;

	if (bytes < 64)
		bytes = 64;
	for (index = 0; index < 48; index++)
	{
		DWORD word;

		memcpy(&word, base + ((bytes - 4) / 47 * index & ~3UL), 4);
		hash = (hash ^ word) * 16777619UL;
	}
	return hash;
}

#include "platform/graphics/hud_hires.h"
#include "xenon_hudcode.h"

/* (2026-12-05) The HUD drawn with code: HALO_XENON_HUD_CODE=1, off unless set. The sheets xenon_hudcode.h lists (the meters, the motion sensor's background,
sweep, sweep mask and blip) are not decoded from their PNGs: each gets a 4x4 stand-in texture, and a draw
from one uses its pixel shader's code variant for the sheet's cell under the draw (variant: the cell's code
times 0x200, hud_code), which works the texel out from the sheet's vector
art. The game's own shader, constants and blending stay as they are. */
static int xenon_hud_code(void)
{
	return 0;
}

extern char const *hud_hires_asset_tag(long asset);
extern long hud_hires_asset_bitmap(long asset);

/* the code sheet number (1 to 31) of a high-res HUD asset, or 0 */
static int xenon_hudcode_sheet_of(long asset, unsigned long width, unsigned long height)
{
	unsigned int index;

	if (asset < 0 || !xenon_hud_code() || hud_hires_embedded[asset].ce_only)
		return 0;
	for (index = 0; index < sizeof(xenon_hudcode_cells) / sizeof(xenon_hudcode_cells[0]); index++)
	{
		const struct xenon_hudcode_cell *cell = &xenon_hudcode_cells[index];

		/* (the same bitmap at its own size: a Custom Edition map's bitmap of that name may be laid out otherwise) */
		if (!strcmp(cell->tag, hud_hires_asset_tag(asset)) && cell->bitmap == hud_hires_asset_bitmap(asset) &&
			(unsigned long)cell->width == width && (unsigned long)cell->height == height)
			return (cell->code + 15) >> 4;
	}
	return 0;
}

/* (xenon_hudcode_uv and _known, set by xenon_hook_immediate for the draw it hands on: the middle of its texture coordinates
at stage 0, which says which cell of a code sheet it draws; xenon_hudcode_sheet, set by xenon_textures_bind: the code
sheet at stage 0, or 0. Each the converter's, xenon_d3d_convert.inl) */

/* the cell of a code sheet a draw draws, from its texture coordinates (texture_scale: as the shader takes them) */
static const struct xenon_hudcode_cell *xenon_hudcode_cell(struct xenon_cv *cv, int sheet, const float texture_scale[4])
{
	const struct xenon_hudcode_cell *best = NULL;
	float best_distance = 1e30f;
	unsigned int index;

	for (index = 0; index < sizeof(xenon_hudcode_cells) / sizeof(xenon_hudcode_cells[0]); index++)
	{
		const struct xenon_hudcode_cell *cell = &xenon_hudcode_cells[index];
		float x, y, dx, dy, distance;

		if ((cell->code + 15) >> 4 != sheet)
			continue;
		if (!xenon_hudcode_uv_known)
			return cell;
		x = xenon_hudcode_uv[0] * texture_scale[0] * (float)cell->width;
		y = xenon_hudcode_uv[1] * texture_scale[1] * (float)cell->height;
		if (x >= (float)cell->x0 && x < (float)cell->x1 && y >= (float)cell->y0 && y < (float)cell->y1)
			return cell;
		dx = x - 0.5f * (float)(cell->x0 + cell->x1);
		dy = y - 0.5f * (float)(cell->y0 + cell->y1);
		distance = dx * dx + dy * dy;
		if (distance < best_distance)
		{
			best_distance = distance;
			best = cell;
		}
	}
	return best;
}
#include "platform/graphics/text_hires.h"

/* The high-res HUD on the console: on unless HALO_XENON_HIRES_HUD=0, and then as display.high_res_hud
says (read again only when a setting changes). (2026-12-04) It was off by default for a while, because its
sheets filled the heap ("xenon: the heap is full") on 7 of the 11 test levels, and textures asked for after
that were not drawn. The memory work of the same day
made room: the AI debug array, the kept vertices' room and the frame buffers
sized to their measured peaks, and the sheets keep only the levels the screen reads. */
static BOOL xenon_hires_hud(void)
{
	static unsigned long read_at = (unsigned long)-1;
	static int asked = -1;
	static BOOL enabled;

	if (asked < 0)
	{
		const char *setting = getenv("HALO_XENON_HIRES_HUD");

		/* (memfix, 2026-12-04: on unless HALO_XENON_HIRES_HUD=0, now that it fits; was off unless 1) */
		asked = !(setting && setting[0] == '0');
	}
	if (!asked)
		return FALSE;
	if (read_at != config_changes())
	{
		read_at = config_changes();
		enabled = config_boolean("display.high_res_hud") != 0;
	}
	return enabled;
}

/* (stutter, 2026-12-07) HALO_XENON_HUD_PREMADE: the high-res HUD's sheets from their levels made ahead
(game/assets/hud/console, hud_hires_console_levels): 1, the default, unless a setting changes the levels
kept (HALO_XENON_HUD_SHEETS_FULL, _LOW, _NO_MIPS =1, HALO_XENON_HUD_METERS=full), which they were made
with the defaults of; 0 (=0): each made from its PNG when first drawn, as before; 2 (=check): both, the
levels compared, a line each in the log, and the ones made from the PNG used. Said once in the log. */
static int xenon_hud_premade(void)
{
	return 1;
}

#include "xenon_hudwork.h"
#include "xenon_hudpics.h"

/* (2026-12-14) HALO_XENON_HUD_KEPT: the HUD's pictures kept finished, so that no draw makes one (xenon_hudpics.h): on
unless 0, or unless a setting changes the levels or formats they were made with. Said once in the log. */
static int xenon_hud_kept(void)
{
	static int on = -1;

	if (on < 0)
	{
		const char *setting = getenv("HALO_XENON_HUD_KEPT"), *formats = getenv("HALO_XENON_HUD_FORMAT");

		on = !(setting && setting[0] == '0') && xenon_hud_premade() == 1 && !formats;
		platform_log("xenon: the HUD's pictures are %s (HALO_XENON_HUD_KEPT=%s%s)", on ? "kept finished" :
			"made by the draws that first use them", setting ? setting : "unset", formats ? "; off for HALO_XENON_HUD_FORMAT" : "");
	}
	return on;
}

/* (xenon_hudpics.h: a kept picture is about to be freed; the entries that borrow it look again) */
void xenon_hudpics_gone(int handle)
{
	unsigned long index;

	for (index = 0; index < XENON_TEXTURES; index++)
		if (xenon_textures[index].borrowed && xenon_textures[index].handle == handle)
		{
			xenon_texture_give_up(&xenon_textures[index]);
			xenon_textures[index].cache_generation = 0;
			xenon_textures[index].sample = 0;
			xenon_textures[index].tried_frame = 0;
		}
}

/* (xenon_hudpics.h: a sheet nobody knew ahead, for the other thread) */
struct xenon_hud_sheet_source
{
	const DWORD *resource;
	const D3DCOLOR *palette;
};
static unsigned long *xenon_hud_sheet_decode(void *argument)
{
	const struct xenon_hud_sheet_source *source = argument;
	struct xgpu_texture_description description;

	return xenon_texture_decode(source->resource, source->palette, &description, 0, 0);
}

/* whether a texture is one of the HUD's pictures kept finished, and what there is of it (XENON_HUDPIC_...).
sheets: the high-res HUD is drawn, and the texture is of a kind its sheets are */
static int xenon_hudpic_of(const DWORD *resource, const D3DCOLOR *palette, const struct xgpu_texture_description *description,
	BOOL sheets, struct xenon_hudpic *found)
{
	extern long hud_hires_placeholder_asset(unsigned long data);
	unsigned long address = (unsigned long)PLATFORM_PHYSICAL_TO_VIRTUAL(resource[1]);
	unsigned long largest = description->levels > 1 ? xgpu_texture_level_offset(description, 1) : xgpu_texture_face_size(description);
	struct xenon_hud_sheet_source source = { resource, palette };
	struct xenon_hudpic_sheet sheet;
	long asset;

	asset = xenon_fix(16) ? hud_hires_placeholder_asset(resource[1]) : -1;
	if (asset >= 0)
		return xenon_hudpics_button(asset, found);
	if (!sheets)
		return XENON_HUDPIC_OTHER;
	asset = hud_hires_override_find(address, description->width, description->height, largest);
	if (asset >= 0)
		/* (a sheet drawn with code has its own stand-in: xenon_hudcode.h) */
		return xenon_hudcode_sheet_of(asset, description->width, description->height) ? XENON_HUDPIC_OTHER :
			xenon_hudpics_redraw(asset, description->width, description->height, found);
	sheet.kind = hud_hires_upscale_at(address, (long)description->width, (long)description->height);
	if (!sheet.kind || (description->compressed && sheet.kind != 4) || description->width > (sheet.kind == 4 ? 512UL : 256UL) ||
		description->height > (sheet.kind == 4 ? 512UL : 256UL))
		return XENON_HUDPIC_OTHER;
	sheet.pixels = (const void *)address;
	sheet.bytes = largest;
	sheet.width = description->width;
	sheet.height = description->height;
	sheet.format = description->format;
	return xenon_hudpics_sheet(&sheet, xenon_hud_sheet_decode, &source, found);
}

/* whether an entry that shows the game's own picture while the HUD's is being made should look again */
static BOOL xenon_texture_due(const struct xenon_texture *entry)
{
	return entry->coming && entry->coming_at != xenon_hudpics_changes;
}

/* a palette's 256 colours as one number, for the textures' table: the game changes palettes in place, so every draw of a
texture with one asks (xbox360/graphics/xenon_palette_hash.h; a word at a time it was 3,600 cycles) */
#include "xenon_palette_hash.h"

extern unsigned long global_vector_palette[256];   /* (source/bitmaps/bitmaps.c) */

/* the game's one palette's, as the table's entries have it */
static unsigned long xenon_game_palette_hash(void)
{
	static unsigned long hash;

	if (!hash)
		hash = xenon_palette_hash((const D3DCOLOR *)global_vector_palette);
	return hash;
}

static struct xenon_texture *xenon_texture_get(struct xenon_cv *cv, const DWORD *resource, const D3DCOLOR *palette)
{
	DWORD data = resource[1], format_word = resource[3], size_word = resource[4];
	BOOL palettized = ((format_word & D3DFORMAT_FORMAT_MASK) >> D3DFORMAT_FORMAT_SHIFT) == 0x0b;
	unsigned long palette_hash = 0, index, sample;
	struct xgpu_texture_description description;
	struct xenon_texture *entry = NULL;
	unsigned long *pixels;
	unsigned long generation, noted;
	int freed = 0;
	BOOL original = FALSE;   /* a HUD picture that is not ready: the game's own is drawn */

	if (palettized && palette)
		palette_hash = xenon_palette_hash(palette);
	entry = xenon_texture_table_find(xenon_textures, data, format_word, size_word, palette_hash, xenon_frame_number,
		&xenon_texture_counts, &freed);
	if (freed)
		xenon_gpu_texture_free(freed);
	if (!entry)
		return NULL;
	/* (2026-12-01) A texture in the game's texture cache whose pixels were looked at since the
	cache last changed anything is as it was: no need to read 48 words of it again, for every
	draw that uses it (about 5 ms a frame on the vehicle level, most of this function's time).
	HALO_XENON_TEXTURE_CHECKS=1 looks every time, as before. */
	generation = xenon_texture_cache_generation;
	if (entry->used && entry->handle && entry->cache_generation == generation && generation && !xenon_texture_due(entry))
	{
			return entry;
	}
	xgpu_texture_describe(format_word, size_word, &description);
	sample = xenon_texture_sample(resource, &description);
	cv->memo.counts.looked++;
	cv->memo.counts.looked_data = data;
	cv->memo.counts.looked_format = format_word;
	/* (what the entry's change number becomes once it is known to match the pixels) */
	noted = xenon_texture_cache_holds(PLATFORM_PHYSICAL_TO_VIRTUAL(data)) ? generation : 0;
	/* (a texture whose copy could not be made, for want of memory say, is tried again every two
	seconds or so: until 2026-12-02 it was never tried again) */
	if (entry->used && entry->sample == sample && (noted || entry->write_serial == xenon_texture_write_serial) &&
		(entry->handle || xenon_frame_number - entry->tried_frame < 60) && !xenon_texture_due(entry))
	{
		entry->cache_generation = noted;
		return entry;
	}
	entry->tried_frame = xenon_frame_number;
	/* (2026-12-21) one the loader has put into the GPU's form where it read it: described, nothing made
	(xenon_stored_texture.h). (Its Lock word is read after the "loaded" the caller saw: the barrier) */
	__asm__ volatile("lwsync" : : : "memory");
	if (XENON_TEXTURE_IS_PLACED(resource))
	{
		struct xenon_gpu_stored_texture stored;

		/* (the game has one palette, and the texels were turned into its colours as they arrived) */
		if (palettized && palette_hash != xenon_game_palette_hash())
			xenon_texture_counts.other_palette++;
		if (entry->used && entry->handle)
			xenon_gpu_texture_free(xenon_texture_give_up(entry));
		entry->used = TRUE;
		entry->data = data;
		entry->format_word = format_word;
		entry->size_word = size_word;
		entry->palette_hash = palette_hash;
		entry->width = (unsigned short)description.width;
		entry->height = (unsigned short)description.height;
		entry->linear = FALSE;
		entry->sample = sample;
		entry->cache_generation = noted;
		entry->write_serial = xenon_texture_write_serial;
		entry->hires = 0;
		entry->coming = 0;
		entry->handle = xenon_stored_texture_of(format_word, size_word, global_vector_palette, &stored) ?
			xenon_gpu_texture_placed(0, &stored, PLATFORM_PHYSICAL_TO_VIRTUAL(data)) : 0;
		xenon_texture_times.placed++;
		return entry;
	}
	entry->write_serial = xenon_texture_write_serial;
	entry->hires = 0;
	/* the HUD's pictures kept finished (xenon_hudpics.h): found or asked for, never made here */
	if (xenon_hud_kept())
	{
		struct xenon_hudpic kept;
		int is = xenon_hudpic_of(resource, palette, &description, xenon_fix(512) && !palettized && !description.cube_map &&
			description.depth <= 1 && xenon_hires_hud(), &kept);

		/* (what this entry had is not written over: it may be borrowed) */
		if (is == XENON_HUDPIC_READY || entry->borrowed)
		{
			int own = xenon_texture_give_up(entry);

			if (own)
				xenon_gpu_texture_free(own);
			entry->used = FALSE;   /* (filled in again below, with the size of what is drawn now) */
		}
		original = is == XENON_HUDPIC_COMING || is == XENON_HUDPIC_ORIGINAL;
		entry->coming = original;   /* (one that could not be had is asked for again too: the next map may have room) */
		entry->coming_at = xenon_hudpics_changes;
		if (is == XENON_HUDPIC_READY)
		{
			entry->used = TRUE;
			entry->data = data;
			entry->format_word = format_word;
			entry->size_word = size_word;
			entry->palette_hash = palette_hash;
			entry->width = kept.width;
			entry->height = kept.height;
			entry->linear = FALSE;
			entry->sample = sample;
			entry->cache_generation = noted;
			entry->hires = kept.hires;
			entry->handle = kept.handle;
			entry->borrowed = 1;
			return entry;
		}
	}
	/* (a button's picture, which the game draws from an empty stand-in: game/source/platform/graphics/hud_hires.c) */
	{
		extern unsigned long *hud_hires_placeholder_pixels(unsigned long data, unsigned long *width, unsigned long *height);
		unsigned long width = 0, height = 0;

		pixels = xenon_fix(16) && !original ? hud_hires_placeholder_pixels(data, &width, &height) : NULL;
		if (pixels)
		{
			/* (another size than what this address held before: that copy is given up) */
			if (entry->used && entry->handle && (entry->width != width || entry->height != height))
			{
				xenon_gpu_texture_free(entry->handle);
				entry->handle = 0;
			}
			entry->used = TRUE;
			entry->data = data;
			entry->format_word = format_word;
			entry->size_word = size_word;
			entry->palette_hash = palette_hash;
			entry->width = (unsigned short)width;
			entry->height = (unsigned short)height;
			entry->linear = FALSE;
			entry->sample = sample;
			entry->cache_generation = noted;
			{
				int handle = xenon_gpu_texture(entry->handle, (unsigned int)width, (unsigned int)height, pixels);

				if (handle)
					entry->handle = handle;
			}
			free(pixels);
			return entry;
		}
	}
	/* (2026-12-04) The high-res HUD, as the Mac draws it (game/source/platform/graphics/xbox_textures.c,
	texture_entry_result): a redrawn sheet in place of the map's bitmap (the health, shield and ammo
	meters among them), or a sheet without a redraw four times its size. Until then the console drew the
	map's own, smaller bitmaps, and the meters' shader (f_776e86ca, nv2a_psh.c point_threshold) was never
	asked for. On unless HALO_XENON_HIRES_HUD=0 (xenon_hires_hud above); HALO_XENON_FIX_OFF 512 also
	turns it off. */
	if (!original && xenon_fix(512) && !palettized && !description.cube_map && description.depth <= 1 && xenon_hires_hud())
	{
		extern unsigned long *hud_hires_override_pixels(long asset, unsigned long *width, unsigned long *height);
		extern unsigned long *hud_hires_upscale_argb(const unsigned long *argb, unsigned long width,
			unsigned long height, long kind);
		extern long hud_hires_upscale_at(unsigned long address, long width, long height);
		extern long hud_hires_asset_at(unsigned long address, long width, long height);
		extern char const *hud_hires_asset_tag(long asset);
		extern long hud_hires_asset_bitmap(long asset);
		unsigned long address = (unsigned long)PLATFORM_PHYSICAL_TO_VIRTUAL(data);
		unsigned long level0 = description.levels > 1 ? xgpu_texture_level_offset(&description, 1) :
			xgpu_texture_face_size(&description);
		long asset = hud_hires_override_find(address, description.width, description.height, level0);
		unsigned long width = 0, height = 0;
		unsigned char flags = 0;
		unsigned long made_from, decoded_at = 0, chained_at = 0, handed_at = 0;
		/* (stutter, 2026-12-07: the levels made ahead, xenon_hud_premade) */
		unsigned long *premade_levels[13], premade_width = 0, premade_height = 0;
		unsigned int premade = 0;
		int premade_mode = 0;
		/* (stutter, 2026-12-07: the PNG's inflating and filters, game/source/platform/graphics/hud_hires.c) */
		extern unsigned long hud_hires_png_inflate_ticks, hud_hires_png_filter_ticks;
		unsigned long inflate_from = hud_hires_png_inflate_ticks, filter_from = hud_hires_png_filter_ticks;

		/* (hudtech, 2026-12-04: the time a sheet takes to make, decoding to upload, said in its line) */
		__asm__ volatile("mftbl %0" : "=r"(made_from));
		pixels = NULL;
		if (asset >= 0 && xenon_hudcode_sheet_of(asset, description.width, description.height))
		{
			/* (the HUD drawn with code: a 4x4 stand-in, never read; the sheet's number in the flags' bits 3 to 7) */
			width = height = 4;
			pixels = calloc(16, 4);
			flags = (unsigned char)(1 | (hud_hires_override_coverage(asset) ? 2 : 0) |
				(hud_hires_override_point_threshold(asset) ? 4 : 0) |
				(xenon_hudcode_sheet_of(asset, description.width, description.height) << 3));
		}
		else if (asset >= 0)
		{
			extern unsigned int hud_hires_console_levels(long asset, unsigned long bitmap_width, unsigned long bitmap_height,
				unsigned long *levels[13], unsigned long *width, unsigned long *height);

			premade_mode = xenon_hud_premade();
			if (premade_mode)
				premade = hud_hires_console_levels(asset, description.width, description.height, premade_levels,
					&premade_width, &premade_height);
			if (premade && premade_mode == 1)
			{
				pixels = premade_levels[0];
				width = premade_width;
				height = premade_height;
			}
			else
				pixels = hud_hires_override_pixels(asset, &width, &height);
			flags = 1 | (hud_hires_override_coverage(asset) ? 2 : 0) | (hud_hires_override_point_threshold(asset) ? 4 : 0);
			if (!pixels)
				platform_log("xgpu: high-res hud %s bitmap %ld could not be decoded (%lu bytes of PNG)",
					hud_hires_asset_tag(asset), hud_hires_asset_bitmap(asset),
					(unsigned long)hud_hires_embedded[asset].png_size);
		}
		else
		{
			long kind = hud_hires_upscale_at(address, (long)description.width, (long)description.height);
			/* (a bitmap that has a texture but was not given it: said once each, for the log) */
			long known = hud_hires_asset_at(address, (long)description.width, (long)description.height);
			static unsigned char said[256];

			if (known >= 0 && known < 256 && !said[known])
			{
				said[known] = 1;
				platform_log("xgpu: high-res hud %s bitmap %ld (%lux%lu, first level %lu bytes, format %lu) not drawn high-res",
					hud_hires_asset_tag(known), hud_hires_asset_bitmap(known), description.width, description.height,
					level0, (unsigned long)description.format);
			}
			if (kind && (!description.compressed || kind == 4) && description.width <= (kind == 4 ? 512UL : 256UL) &&
				description.height <= (kind == 4 ? 512UL : 256UL))
			{
				struct xgpu_texture_description again;
				unsigned long *largest = xenon_texture_decode(resource, palette, &again, 0, 0);

				if (largest)
				{
					pixels = hud_hires_upscale_argb(largest, description.width, description.height, kind);
					width = description.width * 4;
					height = description.height * 4;
					flags = 1;
				}
				free(largest);
			}
		}
		/* (the PNG could not be decoded: the levels made ahead for the check let go) */
		if (!pixels && premade)
		{
			unsigned int level;

			for (level = 0; level < premade; level++)
				free(premade_levels[level]);
			premade = 0;
		}
		if (pixels)
		{
			struct xenon_gpu_native_texture given;
			unsigned long *levels[13];
			int handle;

			unsigned int count, skip = 0, made;

			__asm__ volatile("mftbl %0" : "=r"(decoded_at));
			memset(&given, 0, sizeof(given));
			given.kind = 0;
			if (premade && premade_mode == 1)
			{
				/* (made ahead: the levels kept, from the top one; nothing to make or leave out) */
				for (count = 0; count < premade; count++)
					levels[count] = premade_levels[count];
				made = count;
				goto levels_ready;
			}
			count = xenon_mip_chain(pixels, width, height, levels);
			made = count;
			/* (memfix, 2026-12-04) Only the levels the screen can read are kept: from the one at most twice
			the map bitmap's size each way down. The HUD is drawn at about 1.5 pixels across and down for
			each map texel (852x480 shown at 1280x720; 2 across on a 4:3 television, whose grid is 640), so the GPU picks
			its level from these, the same pictures the Mac's full chain has at the same place. Not for the
			meters (flags 2 and 4): their shader reads exact texels of the largest level. The sheets took 22
			to 35 MB of the heap. HALO_XENON_HUD_SHEETS_FULL=1 keeps every level, as before. */
			if (!(flags & 6))
				while (skip + 1 < count && ((width >> skip) > description.width * 2 || (height >> skip) > description.height * 2))
					skip++;
			/* (2026-12-04) HUD memory techniques:
			the meters kept from their second level (twice the map bitmap's size, as the other sheets), on by
			default since 2026-12-05 (HALO_XENON_HUD_METERS=full keeps the largest, as before;
			xenon_hud_meters_half), its red, the segment numbers the shader reads exactly, taken from one
			texel of the level above, not averaged (as the half-size decode does). Tests, off unless set:
			HALO_XENON_HUD_LOW=1 starts the other sheets one level lower (the map bitmap's
			size); HALO_XENON_HUD_NO_MIPS=1 keeps only the first level kept; HALO_XENON_HUD_FORMAT (the GPU
			layer, xenon_gpu_texture_hud) stores them in a smaller format. */
			{
				int meters_half = xenon_hud_meters_half();

				if ((flags & 6) && meters_half && count > 1 && skip == 0)
				{
					unsigned long half_width = width / 2, half_height = height / 2, x, y;

					for (y = 0; y < half_height; y++)
						for (x = 0; x < half_width; x++)
							levels[1][y * half_width + x] = (levels[1][y * half_width + x] & 0xFF00FFFFUL) |
								(levels[0][y * 2 * width + x * 2] & 0x00FF0000UL);
					skip = 1;
				}
			}
			for (index = 1; index < skip; index++)
				free(levels[index]);
			/* (HALO_XENON_HUD_PREMADE=check: the levels made ahead against these, texel for texel) */
			if (premade)
			{
				unsigned int kept = count - skip, level, differ = 0;
				unsigned long kept_width = width >> skip ? width >> skip : 1, kept_height = height >> skip ? height >> skip : 1;

				if (kept != premade || kept_width != premade_width || kept_height != premade_height)
					differ = 1;
				for (level = 0; !differ && level < kept; level++)
				{
					unsigned long level_width = kept_width >> level ? kept_width >> level : 1;
					unsigned long level_height = kept_height >> level ? kept_height >> level : 1;

					if (memcmp(levels[skip + level], premade_levels[level], level_width * level_height * 4))
						differ = level + 2;
				}
				platform_log("xgpu: high-res hud %s %ld: levels made ahead %s (%u of %lux%lu; made now %u of %lux%lu)",
					hud_hires_asset_tag(asset), hud_hires_asset_bitmap(asset),
					!differ ? "EQUAL" : differ == 1 ? "DIFFER in size" : "DIFFER in texels", premade, premade_width,
					premade_height, kept, kept_width, kept_height);
				for (level = 0; level < premade; level++)
					free(premade_levels[level]);
				premade = 0;
			}
		levels_ready:
			__asm__ volatile("mftbl %0" : "=r"(chained_at));
			width = width >> skip ? width >> skip : 1;
			height = height >> skip ? height >> skip : 1;
			given.width = (unsigned int)width;
			given.height = (unsigned int)height;
			given.faces = 1;
			given.levels = count - skip;
			for (index = 0; index < given.levels; index++)
			{
				given.data[0][index] = levels[skip + index];
				given.row_bytes[index] = (unsigned int)((width >> index ? width >> index : 1) * 4);
			}
			if (entry->used && entry->handle && (entry->width != width || entry->height != height))
			{
				xenon_gpu_texture_free(entry->handle);
				entry->handle = 0;
			}
			entry->used = TRUE;
			entry->data = data;
			entry->format_word = format_word;
			entry->size_word = size_word;
			entry->palette_hash = palette_hash;
			entry->width = (unsigned short)width;
			entry->height = (unsigned short)height;
			entry->linear = FALSE;
			entry->sample = sample;
			entry->cache_generation = noted;
			entry->hires = flags;
			{
				extern int xenon_gpu_texture_hud(int handle, const struct xenon_gpu_native_texture *texture, int meters);

				handle = xenon_gpu_texture_hud(entry->handle, &given, (flags & 6) != 0);
				__asm__ volatile("mftbl %0" : "=r"(handed_at));
			}
			if (handle)
				entry->handle = handle;
			for (index = skip ? skip : 1; index < made; index++)
				free(levels[index]);
			free(pixels);
			{
				static unsigned long logged;

				/* (400, not 40: stutter, 2026-12-07, a level's whole HUD and the pick-up pictures) */
				if (logged++ < 400)
					{
						unsigned long now;
						extern char const *hud_hires_upscale_tag(unsigned long address, long width, long height, long *index);
						long upscale_index = -1;
						char const *upscale_tag = asset >= 0 ? NULL : hud_hires_upscale_tag(address,
							(long)description.width, (long)description.height, &upscale_index);

#define XENON_HUD_US(ticks) ((unsigned long)((unsigned long long)(ticks) * 1000ULL / 49875ULL))
						__asm__ volatile("mftbl %0" : "=r"(now));
						platform_log("xgpu: high-res hud %s %lux%lu for the bitmap at %08lx (%lux%lu), %u levels, %s %ld, made in %lu us"
							" (decode %lu: inflate %lu, filters %lu; levels %lu; handed over %lu)",
							asset >= 0 ? "texture" : "upscale", width, height, (unsigned long)data,
							description.width, description.height, given.levels,
							asset >= 0 ? hud_hires_asset_tag(asset) : upscale_tag ? upscale_tag : "(upscaled)",
							asset >= 0 ? hud_hires_asset_bitmap(asset) : upscale_index,
							XENON_HUD_US(now - made_from), XENON_HUD_US(decoded_at - made_from),
							XENON_HUD_US(hud_hires_png_inflate_ticks - inflate_from),
							XENON_HUD_US(hud_hires_png_filter_ticks - filter_from),
							XENON_HUD_US(chained_at - decoded_at), XENON_HUD_US(handed_at - chained_at));
#undef XENON_HUD_US
					}
			}
			return entry;
		}
	}
	/* HALO_XENON_NATIVE_TEXTURES=1: every texture with its mipmaps, in the GPU's
	own layout; the maps' compressed textures handed over as they are, not
	decoded (xbox360/graphics/xtexture.c). Not yet run
	on the console when written (2026-12-01), so off unless asked for. */
	{
		static int native = -1;

		if (native < 0)
		{
			const char *setting = getenv("HALO_XENON_NATIVE_TEXTURES");

			native = setting && setting[0] == '1';
		}
		if (native && description.depth <= 1)
		{
			struct xenon_gpu_native_texture given;
			unsigned long *decoded[6][13];
			unsigned long face, level, faces = description.cube_map ? 6 : 1;
			unsigned long levels = description.levels < 1 ? 1 : description.levels > 13 ? 13 : description.levels;
			int handle;
			unsigned long long began = xenon_texture_times_now(), unpacked;

			memset(&given, 0, sizeof(given));
			memset(decoded, 0, sizeof(decoded));
			given.width = (unsigned int)description.width;
			given.height = (unsigned int)description.height;
			given.faces = (unsigned int)faces;
			if (description.compressed && !description.linear)
			{
				const unsigned char *base = PLATFORM_PHYSICAL_TO_VIRTUAL(data);
				unsigned long face_size = xgpu_texture_face_size(&description);

				given.kind = description.format == D3DFMT_DXT1 ? 1 : description.format == D3DFMT_DXT5 ? 3 : 2;
				for (level = 0; level < levels; level++)
				{
					given.row_bytes[level] = (unsigned int)xgpu_texture_level_pitch(&description, level);
					for (face = 0; face < faces; face++)
						given.data[face][level] = base + face * face_size + xgpu_texture_level_offset(&description, level);
				}
			}
			else
			{
				for (level = 0; level < levels; level++)
				{
					unsigned long width = description.width >> level ? description.width >> level : 1;
					BOOL whole = TRUE;

					given.row_bytes[level] = (unsigned int)(width * 4);
					for (face = 0; face < faces; face++)
					{
						struct xgpu_texture_description again;

						decoded[face][level] = xenon_texture_decode(resource, palette, &again, face, level);
						given.data[face][level] = decoded[face][level];
						whole = whole && decoded[face][level];
					}
					if (!whole)
					{
						/* (a level that could not be decoded: the levels above it only) */
						levels = level;
						break;
					}
				}
			}
			given.levels = (unsigned int)levels;
			{
				extern int memory_log;   /* (HALO_XENON_MEMORY_LOG=1) */

				if (memory_log)
					platform_log("xenon: memory: texture at %08lx %lux%lu format %lu, %lu levels, %lu faces, %s",
						(unsigned long)data, description.width, description.height, (unsigned long)description.format,
						levels, faces, description.compressed && !description.linear ? "as stored" : "decoded");
			}
			if (!entry->used)
			{
				entry->used = TRUE;
				entry->data = data;
				entry->format_word = format_word;
				entry->size_word = size_word;
				entry->palette_hash = palette_hash;
				entry->handle = 0;
				entry->width = (unsigned short)description.width;
				entry->height = (unsigned short)description.height;
				entry->linear = description.linear;
			}
			entry->sample = sample;
			entry->cache_generation = noted;
			unpacked = xenon_texture_times_now();
			handle = levels ? xenon_gpu_texture_native(entry->handle, &given) : 0;
			if (handle)
				entry->handle = handle;
			for (face = 0; face < 6; face++)
				for (level = 0; level < 13; level++)
					free(decoded[face][level]);
			xenon_texture_times_note(!(description.compressed && !description.linear),
				description.width * description.height * faces, began, unpacked);
			/* (which ones a draw still makes, now that the loader leaves a map's in the GPU's form: a level's first hundred) */
			{
				extern char const *xenon_texture_cache_name(const void *address);
				static unsigned long said, said_in;

				if (said_in != xenon_texture_times.level)
					said_in = xenon_texture_times.level, said = 0;
				if (said++ < 100)
					platform_log("xenon: a draw made a texture: %lux%lu, format %lu, %lu levels, %lu faces, %lu us, %s",
						description.width, description.height, (unsigned long)description.format, levels, faces,
						(unsigned long)(xenon_texture_times_now() - began), xenon_texture_cache_name(PLATFORM_PHYSICAL_TO_VIRTUAL(data)));
			}
			return entry;
		}
	}
	if (description.cube_map)
	{
		/* (six faces; made or refilled together) */
		unsigned long *faces[6];
		const unsigned long *const_faces[6];
		unsigned long face;
		BOOL whole = TRUE;

		for (face = 0; face < 6; face++)
		{
			faces[face] = xenon_texture_decode(resource, palette, &description, face, 0);
			const_faces[face] = faces[face];
			whole = whole && faces[face];
		}
		if (!entry->used)
		{
			entry->used = TRUE;
			entry->data = data;
			entry->format_word = format_word;
			entry->size_word = size_word;
			entry->palette_hash = palette_hash;
			entry->handle = 0;
			entry->width = entry->height = (unsigned short)description.width;
			entry->linear = FALSE;
		}
		entry->sample = sample;
		entry->cache_generation = noted;
		if (whole)
		{
			int handle = xenon_gpu_cube_texture(entry->handle, (unsigned int)description.width, const_faces);

			if (handle)
				entry->handle = handle;
		}
		for (face = 0; face < 6; face++)
			free(faces[face]);
		return entry;
	}
	pixels = xenon_texture_decode(resource, palette, &description, 0, 0);
	if (!entry->used)
	{
		entry->used = TRUE;
		entry->data = data;
		entry->format_word = format_word;
		entry->size_word = size_word;
		entry->palette_hash = palette_hash;
		entry->handle = 0;
		entry->width = (unsigned short)description.width;
		entry->height = (unsigned short)description.height;
		entry->linear = description.linear;
		if (!pixels)
			platform_log("xenon: a texture of format %08lx, size %08lx is not drawn (not decoded)", (unsigned long)format_word,
				(unsigned long)size_word);
	}
	entry->sample = sample;
	entry->cache_generation = noted;
	if (pixels)
	{
		int handle;

		if (description.depth > 1)
			handle = xenon_gpu_volume_texture(entry->handle, (unsigned int)description.width, (unsigned int)description.height,
				(unsigned int)description.depth, pixels);
		else
			handle = xenon_gpu_texture(entry->handle, (unsigned int)description.width, (unsigned int)description.height, pixels);

		if (handle)
			entry->handle = handle;
		free(pixels);
	}
	return entry;
}

/* (2026-12-05) The high-res text's atlas (game/source/platform/graphics/text_hires.c), which the game binds as a
placeholder bitmap: here an 8-bit texture of our own (2048x2048, 4 MB), each texel the glyphs' coverage,
drawn as white with that alpha, as the Mac's 32-bit atlas is (16 MB). The rows that have new glyphs are
copied in when the atlas is next drawn (xenon_gpu_texture_rows: they are rows no earlier draw reads, so
nothing waits for the GPU); after the atlas is emptied, all of it, waiting for the GPU. Until
2026-12-05 the console had no font to draw from (scripts/game/embed_assets.py wrote them in the Mac's byte
order) and drew the maps' bitmap fonts. Its handle, or 0: data is not the atlas's, or no room. */
static int xenon_text_atlas(struct xenon_cv *cv, unsigned long data)
{
	static int handle, again;
	/* (the times the atlas was found emptied and copied again: each logged, to learn how often it happens, 2026-12-05, "emptying the high-res text's atlas with T1 on") */
	static unsigned long emptied;
	unsigned long size;
	long from, to;
	int whole;
	const unsigned char *texels;

	texels = text_hires_atlas_rows(data, &size, &from, &to, &whole);

	if (!texels)
		return 0;
	if (!handle || whole || again)
	{
		struct xenon_gpu_native_texture given;
		int made;

		memset(&given, 0, sizeof(given));
		given.kind = 4;
		given.width = given.height = (unsigned int)size;
		given.levels = given.faces = 1;
		given.data[0][0] = texels;
		given.row_bytes[0] = (unsigned int)size;
		/* (k_8, one byte a texel; white, the byte as alpha: xtexture.h's XTEXTURE_8 and XTEXTURE_SWIZZLE) */
		given.format = 2;
		given.endian = 0;
		given.swizzle = 5u | (5u << 3) | (5u << 6) | (0u << 9);
		made = xenon_gpu_texture_native(handle, &given);
		again = !made;
		if (made && handle && whole)
			emptied++;
		platform_log("xenon: high-res text: the glyph atlas %lux%lu, 8 bits a texel, %s (emptied %lu times so far)", size, size,
			made ? (handle ? (whole ? "copied again (emptied)" : "copied again") : "made") :
			"NOT MADE (no room): text not drawn this frame", emptied);
		if (!made)
			return 0;
		handle = made;
	}
	else if (from < to)
		xenon_gpu_texture_rows(handle, (unsigned int)from, (unsigned int)to, texels, (unsigned int)size);
	return handle;
}

static unsigned char xenon_address(DWORD mode)
{
	/* (libxenon's XE_TEXADDR_: wrap 0, mirror 1, clamp 2, border 6) */
	return mode == D3DTADDRESS_MIRROR ? 1 : mode == D3DTADDRESS_CLAMP || mode == D3DTADDRESS_CLAMPTOEDGE ? 2 :
		mode == D3DTADDRESS_BORDER ? 6 : 0;
}

/* the draws to pictures that are still skipped, by what they go into: for the log */
static struct
{
	unsigned long what, count;
} xenon_off_screens[8];

/* the draw goes into a picture that cannot be drawn into (and is counted) */
static BOOL xenon_off_screen(struct xenon_cv *cv)
{
	unsigned long index;

	if (!xenon_into.surface || xenon_into.target || xenon_into.effect)
		return FALSE;
	for (index = 0; index < 8 && xenon_off_screens[index].count && xenon_off_screens[index].what != xenon_into.off_screen; index++)
		;
	if (index < 8)
	{
		xenon_off_screens[index].what = xenon_into.off_screen;
		xenon_off_screens[index].count++;
	}
	return TRUE;
}

/* ---------- pixel shaders */

/* (the table itself, with its search and how it makes room: xenon_shader_table.h) */
#include "xenon_shader_table.h"
int draw_part_missed(void); /* game/source/drawing/draw_parts.c */
static struct xenon_pixel_shader_table xenon_pixel_shaders;

/* with the tables' lock */
static int xenon_pixel_shader_ask(const struct nv2a_pixel_shader_key *key, unsigned int variant, const struct xenon_program *program)
{
	struct xenon_pixel_shader *entry;
	unsigned long first_use, text_done;
	unsigned long hash = 2166136261UL;
	unsigned int kept_as;
	const unsigned char *c;
	char *source;

	entry = xenon_pixel_shader_entry(&xenon_pixel_shaders, key, variant, xenon_frame_number);

	/* (one the Mac could not be asked for is asked for again every 300 frames) */
	if (entry->used && (entry->handle || xenon_frame_number - entry->asked_at < 300))
		return entry->handle;
	/* (2026-12-21) the game leaves states a shader does not depend on as an earlier draw had them: the shader is the one of
	the key without them, made once (nv2a_psh.c, nv2a_pixel_shader_key_reduce), and this key only another name for it */
	{
		struct nv2a_pixel_shader_key least = *key;

		nv2a_pixel_shader_key_reduce(&least);
		if (!words_equal(&least, key, sizeof(least)))
		{
			const int handle = xenon_pixel_shader_ask(&least, variant, program);

			/* (asked for again: the table may have given the entry up for the other's) */
			entry = xenon_pixel_shader_entry(&xenon_pixel_shaders, key, variant, xenon_frame_number);
			entry->used = TRUE;
			entry->asked_at = xenon_frame_number;
			entry->handle = handle;
			xenon_first_uses.other_names++;
			return handle;
		}
	}
	entry->used = TRUE;
	entry->asked_at = xenon_frame_number;
	first_use = xenon_first_use_ticks();
	source = nv2a_pixel_shader_to_glsl(key);
	for (c = (const unsigned char *)source; *c; c++)
		hash = ((hash ^ *c) * 16777619UL) & 0xFFFFFFFFUL;
	text_done = xenon_first_use_ticks();
	kept_as = variant ? (unsigned int)hash ^ (variant * 0x9E3779B1u) : (unsigned int)hash;
	entry->handle = xenon_gpu_pixel_shader(kept_as);
	if (!entry->handle)
		entry->handle = xenon_gpu_shader_from_source((unsigned int)hash, 1, source, variant, kept_as);
	/* (its text to the data drive, for the next shader file, with what the draw has: its vertex
	program, blending, alpha test, and each stage's texture format and size) */
	if (!entry->handle && !entry->saved)
	{
		const DWORD *rs = D3D__RenderState;
		char note[192];
		int used, stage;

		used = snprintf(note, sizeof(note), "program %lu, blend %lu %lu/%lu, alpha test %lu, z write %lu, textures",
			program && program->program ? program->program->id : 0, (unsigned long)rs[D3DRS_ALPHABLENDENABLE],
			(unsigned long)rs[D3DRS_SRCBLEND], (unsigned long)rs[D3DRS_DESTBLEND],
			(unsigned long)(rs[D3DRS_ALPHATESTENABLE] ? rs[D3DRS_ALPHAFUNC] : 0), (unsigned long)rs[D3DRS_ZWRITEENABLE]);
		for (stage = 0; stage < D3DTSS_MAXSTAGES && used > 0 && used < (int)sizeof(note); stage++)
		{
			D3DBaseTexture *texture = recording.textures[stage];
			struct xgpu_texture_description description;

			if (!texture || !texture->Data)
			{
				used += snprintf(note + used, sizeof(note) - (size_t)used, " -");
				continue;
			}
			xgpu_texture_describe(texture->Format, texture->Size, &description);
			used += snprintf(note + used, sizeof(note) - (size_t)used, " %lux%lu fmt %lx%s", description.width,
				description.height, (unsigned long)description.format, description.cube_map ? " cube" : "");
		}
		if (xenon_shader_save_offer(1, (unsigned int)hash, variant, source, note))
		{
			entry->saved = TRUE;
			source = NULL;
		}
	}
	free(source);
	xenon_first_use(1, first_use, text_done);
	if (!entry->handle)
		platform_log("xenon: no compiled pixel shader with fingerprint %08lx (variant %x): %s", hash, variant, draw_part_missed() ?
			"asked for in a piece of the picture that is recorded again, its texture being loaded" : "its draws use the plain one for now");
	return entry->handle;
}

static int xenon_pixel_shader_get(const struct nv2a_pixel_shader_key *key, unsigned int variant, const struct xenon_program *program)
{
	int handle;

	xenon_tables_enter();
	handle = xenon_pixel_shader_ask(key, variant, program);
	xenon_tables_leave();
	return handle;
}

#include "platform/graphics/xenon_shader_keys.h"

/* (2026-12-21) every vertex program the game has made, and every pixel shader its levels use, ready before a draw asks: the
game's thread, as its first level is set up (source/rasterizer/common/rasterizer_common.c); once. Until then the first draws in
a new place made up to 33 of them, 10 ms in one picture */
void xenon_shaders_prepare(void)
{
	static BOOL done;
	const unsigned long from = xenon_first_use_ticks();
	unsigned long index, programs = 0, shaders = 0;

	if (done || !xenon_drawing())
		return;
	done = TRUE;
	xenon_tables_enter();
	xenon_first_uses.ahead = TRUE;
	/* (each with its own declaration's packed inputs, and with none: how the immediate mode draws. One the shader file does
	not have is no draw's) */
	for (index = 0; index < vertex_shaders_known_count; index++)
	{
		struct vertex_shader_object *program = vertex_shaders_known[index];

		if (!program->instructions)
			continue;
		programs += xenon_program_make(program, program->packed_mask, FALSE, TRUE) != NULL;
		if (program->packed_mask)
			programs += xenon_program_make(program, 0, TRUE, TRUE) != NULL;
	}
	programs += xenon_program_make(NULL, 0, TRUE, TRUE) != NULL;
	for (index = 0; index < xenon_shader_key_count; index++)
		shaders += xenon_pixel_shader_ask(&xenon_shader_keys[index].key, xenon_shader_keys[index].variant, NULL) != 0;
	xenon_first_uses.ahead = FALSE;
	xenon_tables_leave();
	platform_log("xenon: shaders made ready before the first picture: %lu vertex programs, %lu of %u pixel shaders, %.1f ms", programs,
		shaders, xenon_shader_key_count, (xenon_first_use_ticks() - from) / 49875.0);
}

/* a draw's state from the game's: only what changed since the last draw is made again */
#include "xenon_d3d_memo.inl"

/* the console's primitive kind and count for the Xbox's (libxenon's XE_PRIMTYPE_ numbers); FALSE: nothing to draw */
static BOOL xenon_primitive(D3DPRIMITIVETYPE primitive_type, unsigned long count, struct xenon_gpu_draw *draw)
{
	switch (primitive_type)
	{
	case D3DPT_POINTLIST: draw->primitive = 1; draw->primitive_count = count; break;
	case D3DPT_LINELIST: draw->primitive = 2; draw->primitive_count = count / 2; break;
	case D3DPT_LINESTRIP: draw->primitive = 3; draw->primitive_count = count - 1; break;
	case D3DPT_TRIANGLELIST: draw->primitive = 4; draw->primitive_count = count / 3; break;
	case D3DPT_TRIANGLEFAN: case D3DPT_POLYGON: draw->primitive = 5; draw->primitive_count = count - 2; break;
	case D3DPT_TRIANGLESTRIP: case D3DPT_QUADSTRIP: draw->primitive = 6; draw->primitive_count = count - 2; break;
	case D3DPT_QUADLIST: draw->primitive = 13; draw->primitive_count = count / 4; break;
	default: return FALSE;
	}
	return draw->primitive_count && count >= 2 && draw->primitive_count <= 0x100000;
}

static __inline__ void xenon_df_index_range_pick(const WORD *indices, unsigned long count, unsigned long *smallest,
	unsigned long *largest);   /* (xenon_d3d_drawfast.inl) */

/* a draw from the vertex streams; indices NULL when it is not indexed.
TRUE: the console's GPU has it (drawn or skipped), and d3d8_gl.c does no more */
static BOOL xenon_hook_draw(struct xenon_cv *cv, D3DPRIMITIVETYPE primitive_type, unsigned long first, unsigned long count, const WORD *indices)
{
	struct vertex_shader_object *program;
	struct xenon_program *entry;
	struct xenon_gpu_draw *draw = &cv->draw;

	/* (the screen only, until there are render targets) */
	if (recording.fixed_function || !recording.vertex_shader || xenon_off_screen(cv))
	{
		xenon_skips[xenon_into.surface && !xenon_into.target && !xenon_into.effect ? _xenon_skip_off_screen : _xenon_skip_fixed_function]++;
		return TRUE;
	}
	program = current_program();
	if (!program || !program->instructions)
	{
		xenon_skips[_xenon_skip_no_program]++;
		return TRUE;
	}
	entry = xenon_program_get(cv, program, recording.vertex_shader->packed_mask, FALSE);
	if (!entry || !entry->shader || !entry->stride)
	{
		xenon_gpu_note_skipped();
		xenon_skips[_xenon_skip_no_shader]++;
		return TRUE;
	}
	if (!xenon_primitive(primitive_type, count, draw))
		return TRUE;
	draw->index_count = draw->first_index = 0;
	draw->vertex_count = (unsigned int)count;
	if (indices)
	{
		unsigned long minimum, maximum;
		unsigned short *out = xenon_gpu_index_space(cv->gpu, (unsigned int)count, &draw->first_index);

		if (!out)
			return TRUE;
		xenon_df_index_range_pick(indices, count, &minimum, &maximum);
		xenon_do_rebase(out, indices, count, minimum);
		if (xenon_drawopt_on(XENON_DO_CHECK))
			xenon_drawopt_check_rebase(out, indices, count, minimum, maximum, TRUE);
		draw->index_count = (unsigned int)count;
		draw->vertex_count = (unsigned int)(maximum - minimum + 1);
		first = recording.base_vertex_index + minimum;
	}
	if (!xenon_vertices(cv, entry, first, draw->vertex_count, &draw->vertex_offset, &draw->vertices_kept))
		return TRUE;
	xenon_submit(cv, entry, program->id);
	return TRUE;
}

/* an immediate-mode draw (the HUD, the menus, some effects): count vertices. packed: as they were packed for this vertex
shader while they were given (xenon_d3d_layer.inl); NULL: sixteen registers of four floats each, in
recording.immediate_vertices. TRUE: the console's GPU has it, and D3DDevice_End does no more. */
static BOOL xenon_hook_immediate(struct xenon_cv *cv, D3DPRIMITIVETYPE primitive_type, unsigned long count, const struct xenon_ip *packed)
{
	struct vertex_shader_object *program = NULL;
	struct xenon_program *entry;
	struct xenon_gpu_draw *draw = &cv->draw;
	unsigned long location, slot = 0, vertex;
	unsigned char *out;

	if (xenon_off_screen(cv))
	{
		xenon_skips[_xenon_skip_off_screen]++;
		return TRUE;
	}
	if (!recording.fixed_function)
	{
		program = current_program();
		if (!program || !program->instructions)
		{
			xenon_skips[_xenon_skip_no_program]++;
			return TRUE;
		}
	}
	entry = xenon_program_get(cv, program, 0, TRUE);
	if (!entry || !entry->shader || !entry->stride || !xenon_primitive(primitive_type, count, draw) ||
		(packed && (entry->inputs != packed->inputs || entry->stride != packed->stride)))
	{
		xenon_skips[_xenon_skip_immediate]++;
		return TRUE;
	}
	/* (the fixed-function pipeline's: positions into clip space, as D3DDevice_End) */
	if (!packed && recording.fixed_function)
		for (vertex = 0; vertex < count; vertex++)
			fixed_function_transform(recording.immediate_vertices + vertex * XGPU_VERTEX_ATTRIBUTE_COUNT * 4);
	out = xenon_gpu_vertex_space(cv->gpu, (unsigned int)(count * entry->stride), &draw->vertex_offset);
	if (!out)
		return TRUE;
	if (packed)
		memcpy(out, packed->vertices, count * entry->stride);
	else
		for (location = 0; location < XGPU_VERTEX_ATTRIBUTE_COUNT; location++)
		{
			if (!(entry->inputs & (1u << location)))
				continue;
			for (vertex = 0; vertex < count; vertex++)
				memcpy(out + vertex * entry->stride + slot * 16,
					recording.immediate_vertices + (vertex * XGPU_VERTEX_ATTRIBUTE_COUNT + location) * 4, 16);
			slot++;
		}
	draw->index_count = draw->first_index = 0;
	draw->vertex_count = (unsigned int)count;
	draw->vertices_kept = 0;
	/* (the HUD drawn with code: which cell of its sheet this draws, from the middle of its texture
	coordinates, register 4: rasterizer_xbox_dynavobgeom.c, _screen_geometry_vertex_register_texcoord) */
	xenon_hudcode_uv_known = 0;
	if (xenon_hud_code() && count)
	{
		float sum[2] = { 0.0f, 0.0f };
		/* (packed: register 4 is input slot "inputs below 4", xenon_ip_on_begin made sure it is an input) */
		unsigned long step = packed ? packed->stride / 4 : XGPU_VERTEX_ATTRIBUTE_COUNT * 4;
		const float *reg4 = packed ? packed->vertices + xenon_ip_popcount(packed->inputs & 15u) * 4 :
			recording.immediate_vertices + 4 * 4;

		for (vertex = 0; vertex < count; vertex++)
		{
			sum[0] += reg4[vertex * step];
			sum[1] += reg4[vertex * step + 1];
		}
		xenon_hudcode_uv[0] = sum[0] / (float)count;
		xenon_hudcode_uv[1] = sum[1] / (float)count;
		xenon_hudcode_uv_known = 1;
	}
	xenon_submit(cv, entry, program ? program->id : 0);
	xenon_hudcode_uv_known = 0;
	return TRUE;
}

static void xenon_hook_clear(struct xenon_cv *cv, DWORD flags, D3DCOLOR color)
{
	unsigned int from = 0, to = 0;

	/* (a player's half or quarter of the screen: only that is cleared, as Direct3D does. Its colour is laid under the view where
	it is not the one the picture began with; the depth of all of them is clear from the picture's start) */
	if (!xenon_into.surface)
	{
		struct xenon_view_place place;

		xenon_view_now(&place);
		if (place.part)
		{
			from = view_corner(place.rectangle[0], place.rectangle[1]);
			to = view_corner(place.rectangle[2], place.rectangle[3]);
		}
	}
	/* (the console's GPU clears when a frame is shown: the colour of the
	screen's last clear is the one it uses) */
	/* (D3DCLEAR_TARGET is four bits, a channel each. A clear of alpha alone, as the fog screen's in the
	middle of a frame, is not the picture's colour: taken for it, the next frame began black, and the
	fog-coloured background of 343 Guilty Spark was black, 2026-12-03) */
	if ((flags & (xenon_fix(1) ? D3DCLEAR_TARGET_R | D3DCLEAR_TARGET_G | D3DCLEAR_TARGET_B : D3DCLEAR_TARGET)) && !xenon_into.surface)
	{
		xenon_gpu_clear_color(cv->gpu, (unsigned int)color | 0xFF000000u);
		if (to)
			xenon_gpu_clear_view(cv->gpu, (unsigned int)color | 0xFF000000u, from, to);
	}
	else if (xenon_fix(8) && !xenon_into.surface && (flags & (D3DCLEAR_TARGET_A | D3DCLEAR_ZBUFFER)))
		xenon_gpu_clear_within(cv->gpu, (flags & D3DCLEAR_TARGET_A) != 0, (flags & D3DCLEAR_ZBUFFER) != 0, from, to);
	else if ((flags & D3DCLEAR_TARGET) && xenon_into.target && xenon_into.level == 0)
		xenon_gpu_target_clear(cv->gpu, xenon_into.target, (unsigned int)color);
}

int xenon_gpu_kept_full(void);
void xenon_gpu_kept_reset(void);
unsigned int xenon_gpu_kept_level_ends(void);
unsigned int xenon_gpu_kept_border(void);

/* the kept vertices' room has run out: it is emptied, once the frames that read it are drawn (xenon_gpu_kept_reset), and
everything forgotten; what is being drawn is kept afresh over the next few frames. (Nothing was ever given back before
2026-12-02, and a full room cost more than no room: see xenon_gpu_kept_full.) */
static void xenon_kept_forget(long frame)
{
	unsigned long index, counts[5] = { 0, 0, 0, 0, 0 };

	for (index = 0; index < XENON_SPANS; index++)
		counts[xenon_spans[index].state < 5 ? xenon_spans[index].state : 0]++;
	xenon_gpu_kept_reset();
	memset(xenon_spans, 0, sizeof(xenon_spans));
	memset(&xenon_span_room, 0, sizeof(xenon_span_room));
	platform_log("xenon: the kept vertices' room was full at frame %ld and is emptied: %lu buffers were kept, %lu watched, "
		"%lu taken for changing", frame, counts[2], counts[1], counts[3]);
}

/* (the game's thread, between two pictures) the level is over: its vertices are gone, and the room its copies lay in goes back */
static void xenon_kept_level_ends(void)
{
	const unsigned int bytes = xenon_gpu_kept_level_ends();
	unsigned long index, kept = 0;

	for (index = 0; index < XENON_SPANS; index++)
		kept += xenon_spans[index].state == 2;
	memset(xenon_spans, 0, sizeof(xenon_spans));
	memset(&xenon_span_room, 0, sizeof(xenon_span_room));
	if (bytes)
		platform_log("xenon: the level is over: %lu kept copies of its vertices forgotten, %u MB of memory given back", kept, bytes >> 20);
}

/* the recorder's end of a frame: what the hooks keep looked after. frame: its number; trace: log every draw of the frame
after this one (HALO_XENON_SHOT's) */
static void xenon_frame_end(struct xenon_cv *cv, long frame, BOOL trace)
{
	xenon_frame_number = (unsigned long)frame;
	{ extern void xenon_stands_picture(void); xenon_stands_picture(); }
	text_hires_picture_done();
	xenon_vertices_converted_frame();
	xenon_trace = trace;
	/* (the HUD's pictures kept finished: a new map's, or one made beside the game) */
	if (xenon_hud_kept() && xenon_hires_hud())
		xenon_hudpics_frame();
	/* (room given back: usable again once no unfinished frame reads it, xenon_vertex_spans.h) */
	xenon_span_room.border = xenon_gpu_kept_border();
	xenon_room_frame(&xenon_span_room);
	xenon_texture_counts.in_frame = 0;
	if (frame % 300 == 0)
	{
		int one;

		/* (every recorder's counts, in the game's thread's) */
		for (one = 1; one < XENON_RECORDERS; one++)
		{
			struct xenon_cv *other = xenon_cvs[one];
			int skip;

			if (!other)
				continue;
			for (skip = 0; skip < NUMBER_OF_XENON_SKIPS; skip++)
				cv->skips[skip] += other->skips[skip];
			cv->drawn += other->drawn;
			cv->served += other->served;
			cv->own += other->own;
			memset(other->skips, 0, sizeof(other->skips));
			other->drawn = other->served = other->own = 0;
		}
		xenon_span_counts.served += cv->served;
		cv->served = 0;
		xenon_own_draws += cv->own;
		cv->own = 0;
		platform_log("xenon: in 300 frames: %lu draws drawn; not drawn: %lu off-screen target, %lu fixed-function, %lu no program, "
			"%lu no shader, %lu immediate-mode; texture stages left empty: %lu cube, %lu drawn-into; 3D textures used %lu",
			xenon_drawn, xenon_skips[_xenon_skip_off_screen], xenon_skips[_xenon_skip_fixed_function],
			xenon_skips[_xenon_skip_no_program], xenon_skips[_xenon_skip_no_shader], xenon_skips[_xenon_skip_immediate],
			xenon_skips[_xenon_skip_cube_stage], xenon_skips[_xenon_skip_target_stage], xenon_skips[_xenon_skip_volume_stage]);
		{
			unsigned long one;

			for (one = 0; one < 8 && xenon_off_screens[one].count; one++)
				platform_log("xenon: skipped into a %lux%lu picture of format %lx: %lu draws", xenon_off_screens[one].what >> 20,
					xenon_off_screens[one].what >> 8 & 0xfff, xenon_off_screens[one].what & 0xff, xenon_off_screens[one].count);
			memset(xenon_off_screens, 0, sizeof(xenon_off_screens));
		}
		memset(xenon_skips, 0, sizeof(xenon_skips));
		xenon_drawn = 0;
		/* (the texture table: copies not drawn for a minute of frames are given up, so the copies
		in memory are those of what is being drawn, not of everything ever drawn) */
		{
			unsigned long cursor = 0;
			int handle;

			while ((handle = xenon_texture_table_stale(xenon_textures, &cursor, xenon_frame_number, 1800, &xenon_texture_counts)) != 0)
				xenon_gpu_texture_free(handle);
			if (xenon_span_counts.served + xenon_span_counts.made)
				platform_log("xenon: kept vertices by buffer so far: %lu draws from a copy, %lu converted for the frame, %lu copies "
					"made (%lu of them regrown), %lu dropped stale, %lu KB of room left by copies and %lu KB of it used again, "
					"%lu draws with no place in the table",
					xenon_span_counts.served, xenon_span_counts.converted, xenon_span_counts.made, xenon_span_counts.regrown,
					xenon_span_counts.stale, xenon_span_counts.left_behind >> 10, xenon_span_room.reused_bytes >> 10,
					xenon_span_counts.no_place);
			if (xenon_own_draws)
				platform_log("xenon: vertices drawn as the game has them, last 300 frames: %lu draws", xenon_own_draws);
			xenon_own_draws = 0;
			xenon_texture_times_line();
			platform_log("xenon: textures so far: %lu lookups found no place (drawn with no texture), %lu addresses reused, "
				"%lu given up for room, %lu given up unused", xenon_texture_counts.no_room, xenon_texture_counts.reused,
				xenon_texture_counts.evicted, xenon_texture_counts.stale);
			platform_log("xenon: pixel shaders so far: %lu in the table, %lu given up for room", xenon_pixel_shaders.count,
				xenon_pixel_shaders.given_up);
			xenon_first_uses_line();
			xenon_vertices_converted_line();
			text_hires_times_line();
			platform_log("xenon: the tables' lock, last 300 frames: waited for %lu times, %lu us in all, %lu us at most",
				xenon_tables_waits.waits, xenon_tables_waits.wait_ticks * 1000ul / 49875ul, xenon_tables_waits.longest * 1000ul / 49875ul);
			memset(&xenon_tables_waits, 0, sizeof(xenon_tables_waits));
		}
	}
}

/* (Halo 360 FPS drawfast: an indexed draw's range; the visibility tests' counts by game step) */
#include "xenon_d3d_drawfast.inl"
/* the recorder, the hand-off, and the list between them */
#include "xenon_d3d_direct.inl"
/* the picture shown last, for the loading screen */
#include "xenon_d3d_last.inl"
/* the edges of a window's 3D view smoothed, before the HUD */
#include "xenon_d3d_smooth.inl"
