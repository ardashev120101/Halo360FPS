/* xgpu: see xgpu.c. Called from the game (xbox360/graphics/xenon_d3d.inl),
   which is built with another compiler: only plain numbers and pointers
   cross this boundary, never a structure returned by value. */
#ifndef XENON_XGPU_H
#define XENON_XGPU_H
#include <stdint.h>

/* the game's 192 vertex constants, then the renderer's own: viewport scale,
   viewport offset, (point size, screen offset), height fade, depth bias
   */
#define XENON_GPU_VERTEX_CONSTANTS 197
/* the pixel shaders' constants: the colour-mixing stages' two sets of eight,
   the final stage's two, fog colour, fog parameters, alpha reference, four
   bump matrices, four bump luminances, four texture scales */
#define XENON_GPU_PIXEL_CONSTANTS 33

struct xenon_gpu_draw
{
	int shader;                  /* from xenon_gpu_vertex_shader */
	const float *constants;      /* 192 x 4: see constants_extra below */
	unsigned int vertex_offset;  /* from xenon_gpu_vertex_space */
	unsigned int vertex_count;
	unsigned int first_index;    /* from xenon_gpu_index_space */
	unsigned int index_count;    /* 0: not indexed */
	int primitive;               /* libxenon's XE_PRIMTYPE_ number */
	unsigned int primitive_count;
	int end_frame;               /* (used by xgpu.c itself) */
	/* the pixel shader (from xenon_gpu_pixel_shader; 0: the plain one), its
	   constants (XENON_GPU_PIXEL_CONSTANTS x 4) and its four textures (from
	   xenon_gpu_texture; 0: none) with their addressing (libxenon's
	   XE_TEXADDR_ numbers) and filtering: 1 smooth, 0 the nearest texel; in the upper seven bits
	   (2026-12-23) how much smaller (over 0) or larger (under 0) a level than the one that fits is
	   taken, in 1/32 levels: the game's water asks for 0.2 and 0.6 of a level larger */
	int pixel_shader;
	const float *pixel_constants;
	int textures[4];
	unsigned char address_u[4], address_v[4], filter[4];
	/* depth, culling and blending, in libxenon's numbers */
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
	   the HUD drawn with code, whose cell's table follows the game's constants (OpenCE xenon_hudcode.h) */
	unsigned short pixel_constant_count;
	/* (2026-12-21) Only for draws written at once as commands (xenon_gpu_direct_start), not looked at otherwise.
	   constants_new: two words, a bit for each group of four of the 192 `constants` that got another value since the last
	   draw (the caller has compared them; the draw clears the bits). same: what of this description is as in the draw
	   handed over before (XENON_GPU_SAME_*), so that it is not looked at again */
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

struct xenon_gpu_statistics
{
	unsigned int draws, vertices, dropped_full, skipped_no_shader, texture_uploads, textures_refused, constant_groups, textures_freed;
	unsigned int depth_first;   /* draws of the frame whose depth was drawn first (HALO_XENON_DEPTH_FIRST) */
};

/* ---- draws written straight as the GPU's commands (2026-12-21; xgpu_direct.inl says who
   calls what). Before the GPU is started: draws go this way from the first */
void xenon_gpu_direct_start(void);
/* What one thread needs to write draws. The game's thread has the first; every other thread
   that records draws is given its own once (new; NULL: no memory, or six already) and passes it to the calls that take one.
   The other calls of a recorder (shaders, textures, the kept vertices) are made by one thread at a time */
struct xenon_gpu_recorder;
struct xenon_gpu_recorder *xenon_gpu_recorder_new(void);
struct xenon_gpu_recorder *xenon_gpu_recorder_first(void);
/* A part of the frame, recorded by a thread beside others; its items go into a list of its own (xenon_d3d_gpu_item), which
   the hand-off runs at its place in the frame's. start: what a part that begins where `r` is now must be told. begin, end:
   around the part, on its thread. placed: the part's commands come here among those of `r` */
struct xenon_gpu_part { int hiz_live; };
void xenon_gpu_part_start(const struct xenon_gpu_recorder *r, struct xenon_gpu_part *start);
void xenon_gpu_part_begin(struct xenon_gpu_recorder *r, const struct xenon_gpu_part *start);
void xenon_gpu_part_end(struct xenon_gpu_recorder *r);
void xenon_gpu_part_placed(struct xenon_gpu_recorder *r);
int xenon_gpu_room_for_parts(void);
/* the screen's picture, in pixels (a draw's scissor_from and scissor_to are places in it) */
void xenon_gpu_screen_size(unsigned int *width, unsigned int *height);
/* (HALO_XENON_PASS_TIMES=1, a measurement switch, xgpu_pass_times.inl) whether passes are timed; what is drawn from here on
   is timed under this name */
int xenon_gpu_pass_times(void);
void xenon_gpu_pass(struct xenon_gpu_recorder *r, const char *name);
/* before a visibility test: a cut, when depth was written since the last one */
void xenon_gpu_cut_for_depth(struct xenon_gpu_recorder *r);
/* the game's thread, no part being recorded: the frame's end (its number, for its present); the counts to the log */
unsigned int xenon_gpu_frame_recorded(void);
void xenon_gpu_direct_say(void);
/* The hand-off, before a stretch of a frame's list (its front, while the rest is still being recorded, or the rest): what the
   GPU must forget before its first command. frame: the one that ends with it (xenon_gpu_frame_recorded), 0 when it goes on */
void xenon_gpu_list_begins(unsigned int frame);
/* and after a front: the GPU starts on it now */
void xenon_gpu_list_started(void);
/* the hand-off: one of the items xgpu asked room for (xenon_d3d_gpu_item, the caller's); the frame its next present is */
void xenon_gpu_item_run(const void *item);
void xenon_gpu_present_number(unsigned int frame);

/* starts the GPU on first use; 0 when it cannot draw (said once in the log) */
int xenon_gpu_ready(void);
/* the vertex shader with this fingerprint: 0 if there is none; else its
   handle, a bit for each input location it reads, and the bytes of a vertex
   (16 for each input, in the order of the locations) */
int xenon_gpu_vertex_shader(unsigned int hash, unsigned int *inputs, unsigned int *stride);
/* the pixel shader with this fingerprint: its handle, or 0 if there is none */
int xenon_gpu_pixel_shader(unsigned int hash);
/* the loading screen's own two pixel shaders, there whatever the shader file holds (shaders/own/loading_trail.frag) */
#define XENON_GPU_LOADING_TRAIL 0x20u
#define XENON_GPU_LOADING_LIGHT 0x21u
/* a shader the file does not have, compiled by the Mac from its source text
   while the game waits (at most 15 seconds); the handle, or 0. After it, the
   look-ups above find it. Needs HALO_XENON_SHADER_SERVER=<the Mac's address>. */
int xenon_gpu_shader_from_source(unsigned int hash, int stage, const char *source, unsigned int variant, unsigned int kept_as);
/* a texture of 32-bit ARGB pixels: handle 0 makes a new one, another refills
   it (same size). Returns the handle, or 0 when there is no room. */
int xenon_gpu_texture(int handle, unsigned int width, unsigned int height, const unsigned long *argb);
/* gives a texture up: its memory is freed, its handle may be handed out again */
/* the kept vertices' room (xenon_gpu_kept_space) ran out; and emptying it */
int xenon_gpu_kept_full(void);
/* room in it that was used before, to be written again (the GPU is waited for first) */
void *xenon_gpu_kept_again(unsigned int offset);
void xenon_gpu_kept_reset(void);
/* the level is over: the same, and its memory goes back; returns how much (xbox360/graphics/xgpu_kept_pieces.h). And the border no copy lies across */
unsigned int xenon_gpu_kept_level_ends(void);
unsigned int xenon_gpu_kept_border(void);
void xenon_gpu_texture_free(int handle);
/* a cube texture of six square pictures of 32-bit ARGB pixels, in Direct3D's
   order (+X -X +Y -Y +Z -Z). Handles are shared with xenon_gpu_texture's. */
int xenon_gpu_cube_texture(int handle, unsigned int side, const unsigned long *const faces[6]);
/* A texture with its mipmaps in the GPU's own layout (xtexture.c), 2D or
   cube. kind 0: every level as 32-bit ARGB words (decoded on the processor);
   1, 2, 3: DXT1, DXT3, DXT5 blocks exactly as the Xbox's maps hold them, not
   decoded. data[face][level] is that level's rows of texels or blocks, each
   row_bytes[level] apart. Handles are shared with xenon_gpu_texture's.
   Not yet run on the console (2026-12-01): on with HALO_XENON_NATIVE_TEXTURES=1. */
struct xenon_gpu_native_texture
{
	unsigned int kind, width, height, levels, faces;
	const void *data[6][13];
	unsigned int row_bytes[13];
	/* kind 4 (2026-12-04, HUD formats): the GPU's format number, endian and swizzle as given here
	   (xbox360/graphics/xtexture.h); the data as the format's blocks or texels in rows */
	unsigned int format, endian, swizzle;
};
/* (2026-12-21) A texture as the Xbox's maps store it, put into the GPU's form in the memory it was read into, so that no draw
   makes anything (xbox360/graphics/xtexture_form.h). kind 1, 2, 3: DXT1, DXT3, DXT5 blocks; 4: texels of `bytes` bytes (1, 2, 4) in
   the Xbox's order, `format` and `swizzle` the GPU's (xtexture.h) for them, or with a palette (256 ARGB colours, texels of one
   byte) for its 32 bits. Stored: `face_bytes` from one face to the next, `offset` from a face's start to each level. */
struct xenon_gpu_stored_texture
{
	unsigned int kind, bytes, format, swizzle, width, height, levels, faces;
	const unsigned int *palette;
	unsigned int face_bytes, offset[13];
};
/* the memory it takes in the GPU's form, 0 for one this does not do; any thread */
unsigned int xenon_gpu_stored_bytes(const struct xenon_gpu_stored_texture *texture);
/* the texture as stored, at the start of `memory` (on a page of 4 KB, xenon_gpu_stored_bytes long, which the GPU no longer
   reads for anything else): into the GPU's form, there. One thread, the one that read it, before anybody is told that it is
   read. 0: it stays as stored */
int xenon_gpu_stored_place(const struct xenon_gpu_stored_texture *texture, void *memory);
/* a handle that draws from there; the memory stays the caller's (xenon_gpu_texture_free gives back the handle alone) */
int xenon_gpu_texture_placed(int handle, const struct xenon_gpu_stored_texture *texture, void *memory);
/* where a texel of it lies there (a compressed one's block): level, and the texel's place in that level; NULL: no such level */
const void *xenon_gpu_stored_texel(const struct xenon_gpu_stored_texture *texture, const void *memory, unsigned int level,
	unsigned int across, unsigned int down);
/* the game's thread: until the GPU is past every frame handed over (a second at the most): before memory it may still read is
   written */
void xenon_gpu_wait_drawn(void);
/* (2026-12-03) a 3D texture of 32-bit ARGB pixels, one slice after another: its largest level only.
   Handles are shared with xenon_gpu_texture's. */
int xenon_gpu_volume_texture(int handle, unsigned int width, unsigned int height, unsigned int depth, const unsigned long *argb);
int xenon_gpu_texture_native(int handle, const struct xenon_gpu_native_texture *texture);
/* (2026-12-05) rows top to bottom (not included) of the largest level of a kind-4 texture of one face,
   one texel a block, in rows, copied again from source (its rows row_bytes apart), without waiting for
   the GPU: only for rows no draw already handed over reads (the high-res text's atlas). The handle, or 0 */
int xenon_gpu_texture_rows(int handle, unsigned int top, unsigned int bottom, const void *source, unsigned int row_bytes);
/* (2026-12-04, HUD memory techniques) a high-res HUD sheet, levels of
   32-bit ARGB words as for kind 0, stored in the format HALO_XENON_HUD_FORMAT names (a list: each sheet
   takes the first that keeps its channels; unset: dxt5a,dxn,dxt5, the default since 2026-12-05; none: 32-bit). meters: the sheet is one of the
   meters', which stay 32-bit (their red is read exactly). The handle, or 0. */
int xenon_gpu_texture_hud(int handle, const struct xenon_gpu_native_texture *texture, int meters);
/* (2026-12-23) the two halves of that for a thread beside the drawing (the game's maker of pictures nobody knew ahead,
   xenon_hudwork.c); nothing of the GPU's is touched. How such a sheet is kept, by what its largest level's channels hold:
   a kind-4 texture's format and swizzle (format 0: 32-bit words as they are), a block's texels across and its bytes */
struct xenon_gpu_hud_form { unsigned int format, swizzle, block_texels, block_bytes, encoder; };
void xenon_gpu_hud_form(const unsigned long *top, unsigned int width, unsigned int height, int meters, struct xenon_gpu_hud_form *form);
/* rows of a level written that way: a multiple of four, or up to the level's end; the bytes written */
unsigned long xenon_gpu_hud_encode(const struct xenon_gpu_hud_form *form, const unsigned long *words, unsigned int width,
	unsigned int rows, void *out);
/* room in this frame's buffers; NULL when full */
void *xenon_gpu_vertex_space(struct xenon_gpu_recorder *r, unsigned int bytes, unsigned int *offset);
unsigned short *xenon_gpu_index_space(struct xenon_gpu_recorder *r, unsigned int count, unsigned int *first);
/* (xgpu_own_vertices.inl) vertices drawn as the game has them; lot 0: the level's part, 1: the map's models */
struct xvp_layout;
void *xenon_gpu_own_room(int lot, unsigned int bytes);
unsigned int xenon_gpu_own_done(int lot, unsigned int bytes);
unsigned int xenon_gpu_own_kept(const void *at, unsigned int bytes);
const struct xvp_layout *xenon_gpu_own_layout(const unsigned char input[16][4], unsigned int stride_0, unsigned int stride_1);
int xenon_gpu_own_program(int handle, const struct xvp_layout *layout);
/* room for vertices that do not change, kept from frame to frame; NULL when
   full. After filling it: xenon_gpu_kept_done, then draws with vertices_kept. */
void *xenon_gpu_kept_space(unsigned int bytes, unsigned int *offset);
void xenon_gpu_kept_done(unsigned int offset, unsigned int bytes);
unsigned int xenon_gpu_kept_used(void);
void xenon_gpu_draw(struct xenon_gpu_recorder *r, const struct xenon_gpu_draw *draw);
/* a picture the game draws into and then uses as a texture: square, 32 to 128 texels, up to 4
   levels; or any size up to 320 by 240 with a depth of its own (depth), one level. Its handle,
   shared with xenon_gpu_texture's; 0 when there is no room. Draws with target set go into it, in
   the order of the draws. */
int xenon_gpu_target(unsigned int width, unsigned int height, unsigned int levels, int depth);
/* the texture that holds the screen's copy for draws with copy_screen set; 0 when there is no room */
int xenon_gpu_screen_copy(void);
/* the screen as drawn so far into that copy, for the next frame's draws: they read it with copy_screen not set (the loading
   screen's light leaves its trail so; OpenCE xenon_d3d_last.inl). A draw with copy_screen set, in this frame or a later one,
   makes a copy of its own over it. 0: nothing is kept */
int xenon_gpu_screen_keep(struct xenon_gpu_recorder *r);
/* (2026-12-27) the edges of what is on the screen so far smoothed, in the draws' order (EDGE SMOOTHING in the game's VIDEO SETUP; xgpu_smooth.inl):
   between the 3D picture and what is laid over it. from, to: of this part of the screen, as for xenon_gpu_clear_within */
void xenon_gpu_smooth(struct xenon_gpu_recorder *r, unsigned int from, unsigned int to);
/* the next draw into it starts from this colour (its largest level) */
void xenon_gpu_target_clear(struct xenon_gpu_recorder *r, int handle, unsigned int argb);
/* a clear of alpha (to 0), of depth (to far) or of both in the middle of a frame, in the draws' order; from, to: of this part of the
   screen (a draw's scissor_from and scissor_to; to 0: all of it) */
void xenon_gpu_clear_within(struct xenon_gpu_recorder *r, int alpha, int depth, unsigned int from, unsigned int to);
/* the colour one player's view begins with, in his part of the screen: laid there, in the draws' order, where it is not the colour
   the frame began with (the clear at the end of the frame before: xenon_gpu_clear_color) */
void xenon_gpu_clear_view(struct xenon_gpu_recorder *r, unsigned int argb, unsigned int from, unsigned int to);
void xenon_gpu_clear_color(struct xenon_gpu_recorder *r, unsigned int argb);
/* shows the frame after waiting for that many screen refreshes (0: at once);
   save_to, if not NULL, is a file the shown picture is written to */
void xenon_gpu_present(int refreshes, const char *save_to);

void xenon_gpu_note_skipped(void);
/* Visibility tests, counted on the processor in a copy of the frame's depth (xgpu.c). A batch (0 or
   1) is one frame's tests, up to 2048. start: 0 when there is no room. test: the test's rectangle in
   screen pixels, its depth and its stencil test, as a draw would be given (function 7: none), and the player's part of the screen that it lies in
   (from, to: as a draw's scissor has it; to 0: all of it): that part alone is copied for it. frame: the batch of the frame about to be
   ended, or -1. done: 1 counted, -1 given up, 0 not yet. free: the batch may be used again. */
int xenon_gpu_visibility_start(void);
void xenon_gpu_visibility_test(int batch, unsigned int test, float left, float top, float right, float bottom, float z,
	unsigned int stencil_function, unsigned int stencil_reference, unsigned int stencil_mask, unsigned int from, unsigned int to);
void xenon_gpu_visibility_frame(int batch);
int xenon_gpu_visibility_done(int batch);
unsigned int xenon_gpu_visibility_count(int batch, unsigned int test);
void xenon_gpu_visibility_free(int batch);
void xenon_gpu_visibility_cost(unsigned int *microseconds, unsigned int *frames, unsigned int *pixels);

/* The bytes of what is kept (xenon_gpu_kept_space), to be read */
const void *xenon_gpu_kept_bytes(unsigned int offset);

/* ---------- the way of a picture to the screen, for the game's own waits, its counts and the lines of the log (xbox360/graphics/xenon_present_wait.c, xenon_delay.c). Moments and times in ticks of the time base, its lower half */

/* this thread's turn at it: is the picture before done, may the next address be given to the display? From the waits of the drawing layer's thread */
void xenon_gpu_flip_poll(void);
void xenon_gpu_idle_work(void);            /* a list of the frame before that is still to be handed over, from the waits of the thread that has it to do */
extern const uint32_t xenon_gpu_flip_poll_ticks;   /* at most this often */
extern volatile int xenon_gpu_flip_early_on;       /* 1: a picture is given to the display as soon as it is done, not only at the next present */
extern volatile uint32_t xenon_gpu_refresh_ticks;  /* the display's refresh as measured; 0: it was not */
extern volatile uint32_t xenon_gpu_kicked_frames, xenon_gpu_taken_frames;   /* pictures handed to the chip, and taken by the display */
extern volatile uint32_t xenon_gpu_takes_at[8], xenon_gpu_last_take_at;     /* when each of the last eight was taken, by its number; and the last */
extern volatile uint32_t xenon_gpu_tail_ticks, xenon_gpu_tail_count;        /* from the end of a present to that picture's take: all of them added up, and how many */
extern uint32_t xenon_gpu_frame_before[3];         /* the picture before: when the chip could begin on it, when it was seen done, when the display took it */
unsigned int xenon_gpu_ticks(void);                /* the chip's time for it */
void xenon_gpu_note_time(int part, unsigned int ticks);   /* a time of the game's for the ten-second line */
/* a press on its way to the screen (HALO_XENON_LAG, xenon_input.c): called at the steps of a picture, 0 its end begins, 1 it is handed over, 2 it is done, 3 the display has it, at the moment beside */
extern void (*xenon_lag_frame)(int stage);
extern volatile uint32_t xenon_screen_taken_at;

/* the counter's page on the screen: what it shows of the picture about to be presented (the game's struct screen_notes), and whether it is shown */
void xenon_gpu_overlay_screen(const void *screen, unsigned int bytes);
void xenon_gpu_overlay_show(int shown);

/* a test's: the display's line read so many times beside a chip at work; how many came back wrong, and the first of them (HALO_XENON_HAMMER) */
unsigned int xenon_gpu_hammer(unsigned int reads, unsigned int *wrong, unsigned int room);

#endif
