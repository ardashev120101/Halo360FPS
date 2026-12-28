/* xgpu: the game's drawing on the console's GPU (milestone 5, step R2).

   OpenCE's renderer (game/source/platform/graphics/d3d8_gl.c) keeps all its bookkeeping on
   the console but draws nothing there (no OpenGL). Where it would draw, the
   console's hooks (xbox360/graphics/xenon_d3d.inl) call this file,
   which drives libxenon's xe driver.

   Shaders are made on the Mac (shaders/shader_build.py) and read at start from
   ./halo_shaders.bin; a shader is found by the fingerprint of the
   source text the game generates for it.

   Vertices: one large buffer, refilled every frame. The hooks turn each
   draw's vertices into plain numbers (four floats for each input the vertex
   shader reads, in the order of the inputs' locations) straight into it.
   (decision D13: correctness first.)

   Step R2 draws every pixel with one plain shader (shaders/own/plain.frag):
   no textures yet. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <malloc.h>
#include <stdint.h>
#include <xenos/xenos.h>
#include <xenos/xe.h>
#include <xenos/edram.h>
#include <xenos/xe_internal.h>   /* (rput32: a word into the GPU's command buffer, for hiz_clear) */
void Xe_pAlign(struct XenosDevice *xe);   /* (libxenon's, not in its headers: xgpu_lean.h) */
#include "xgpu_lean.h"   /* (Halo 360 FPS drawing-layer check mode, HALO_XENON_LAYER's 8) */
#include <ppc/timebase.h>
#include <time/time.h>
#include "xbox360/system/netlog.h"
#include "flip_own.h"
#include "xgpu.h"
#include "xtexture.h"
#include "xvisible.h"
#include "xgpu_vertex_place.h"
#include "chip_address.h"

/* (2026-12-04, memfix) The frame's vertex and index buffers, two of each, and the kept vertices' room:
   their sizes are settings, sized from the true peaks measured on whole levels. When a frame's buffer is full, the draws noted so far are handed to the GPU, it
   is waited for, and the buffer is used again from its start (frame_buffer_wrap): before, the draw was
   dropped. HALO_XENON_FRAME_VERTEX_MB (1 to 24), HALO_XENON_FRAME_INDEX_K (indices in thousands of
   1024, 64 to 4096), HALO_XENON_FRAME_WRAP=0 (drop as before). Defaults from the peaks on whole levels
   (tours of every cutscene flag and camera point, d40 driving, Blood Gulch with 3 bots, the menu): frame
   vertices at most 11.4 MB (a30), so 16 MB (24 before); indices filled the 2M buffer on a30 and a10 (87
   batches a frame, each rounded up to 32,768 indices), so 3M (2M before). */
static unsigned int vertex_bytes = 16u * 1024 * 1024;
#define VERTEX_BYTES vertex_bytes
/* vertices that do not change, converted once and kept (xenon_gpu_kept_space) */
/* (the kept vertices' room: 32 MB unless HALO_XENON_KEPT_MB says otherwise, 4 to 96. When it runs out it is emptied and filled
   again: xenon_gpu_kept_reset. 68 MB until 2026-12-22, from the time when the level's and the models' vertices were converted
   and kept here (50 MB at the most, a10's tour); they are drawn as the game has them since (xgpu_own_vertices.inl), and on five
   whole levels nothing was kept, on a30 18.8 MB, while the heap was full to its end at 233 MB and the level part expected next
   had no memory: 0.3 to 0.8 s of standstill when d20's third part was entered, halo_dd80. Since 2026-12-23 that is the most it may
   become: it is taken in pieces, xgpu_kept_pieces.h) */
static unsigned int kept_bytes = 32u * 1024 * 1024;
#define KEPT_BYTES kept_bytes
static unsigned int index_count = 3u * 1024 * 1024;
#define INDEX_COUNT index_count
/* (HALO_XENON_MEMORY_LOG=1: the rooms' high points since the start, and how often each ran out, with
   the frame line every 10 s) */
static struct
{
	unsigned int vertex_bytes, indices, flushes, kept_bytes, texture_bytes;
	unsigned int vertex_full, index_full, wraps, kept_resets;
} peaks;
static unsigned int frame_flushes;
static int memory_log_on;
static int frame_buffer_wrap(int vertex);
#define MAXIMUM_SHADERS 4096 /* (2,048 until 2026-12-04: the shader file for all levels holds 2,385; one over the limit is refused whole) */
#define MAXIMUM_LITERALS 64   /* (32 until 2026-12-05: the game's shaders have at most 10; the HUD drawn with code up to 31) */
#define MAXIMUM_TEXTURES 4096
#define PLAIN_PIXEL_SHADER 0x00000001u    /* (the fingerprint of plain.frag) */

struct shader
{
	uint32_t hash, stage;
	const unsigned char *blob;
	uint32_t blob_bytes;
	const unsigned char *literals;
	uint32_t literal_count;
	struct XenosShader *loaded;
	uint32_t inputs;      /* vertex: a bit for each input location it reads */
	uint32_t stride;      /* vertex: bytes a vertex */
	int failed;
	/* (2026-12-01) a shader of a trimmed pair (draw_shaders): 0x8000 and a bit for each of the
	   nine values handed from vertex to pixel shader that the pair keeps; base, for a vertex
	   shader of one, is the whole shader it was cut from, whose vertex layout it reads */
	uint32_t handed;
	struct shader *base;
	/* (2026-12-22) a vertex shader that draws the game's own vertices: how they lie, for the second form of it
	   (shader_phys[1], xgpu_own_vertices.inl); NULL: there is none yet */
	const struct xvp_layout *own_layout;
	/* (2026-12-22) a pixel shader that gives its pixels a depth of their own (sets_depth): where its twin is in the list, from 1, which
	   compares that depth with the level's itself and gives none (TESTED_MIX below); the twin: it reads the level's depth */
	unsigned short tested;
	unsigned char reads_depth;
};

static struct XenosDevice device, *xe = &device;
static struct shader shaders[MAXIMUM_SHADERS];
static unsigned int shader_count;
#include "shader_index.h"
#include "loading_shaders.h"
static struct shader_index shader_index;            /* (where a fingerprint's shaders are in the list) */
static struct shader *plain;
static struct XenosVertexBuffer *vertices;
#include "xgpu_kept_pieces.h"
static struct XenosVertexBuffer kept_pieces[KEPT_PIECES_MOST];   /* (base NULL: not taken) */
static inline struct XenosVertexBuffer *kept_piece(unsigned int place)
{
	return &kept_pieces[place / KEPT_PIECE_BYTES];
}
static unsigned int kept_used;
static struct XenosIndexBuffer *indices;
static unsigned int vertex_used, index_used;
/* (a second set of the frame's two buffers, used in turn with the first: see two_buffers, by gpu_finish_frame) */
static struct XenosVertexBuffer *vertices_other;
static struct XenosIndexBuffer *indices_other;
static int two_buffers;
static int emit_thread;   /* (a frame's draws are handed to the GPU by another thread: see job_run) */
static struct XenosSurface *textures[MAXIMUM_TEXTURES];
static unsigned char texture_is_cube[MAXIMUM_TEXTURES];
/* (a texture in the GPU's own layout, xenon_gpu_texture_native: textures[] is NULL for it) */
struct native_texture
{
	struct xtexture layout;
	void *base, *mips;
	unsigned int depth;   /* slices of a 3D texture (xenon_gpu_volume_texture); 0: not one */
	int target;   /* (one the game draws into: tiled, as the GPU's copies are; 2: with a depth of its own; 3: the screen's copy) */
	int placed;   /* (its memory is the game's texture cache's, xenon_gpu_texture_placed: not this layer's to free) */
};
static struct native_texture *natives[MAXIMUM_TEXTURES];
/* libxenon's (xe.c; not in its header): the GPU keeps a cache of memory it has read */
void Xe_pInvalidateGpuCache(struct XenosDevice *xe, int base, int size);
static unsigned int texture_count, texture_bytes;
/* (handles given back by xenon_gpu_texture_free, to be handed out again) */
static int free_handles[MAXIMUM_TEXTURES];
static unsigned int free_handle_count;
static int state;     /* 0 not started, 1 drawing, -1 cannot draw */
static uint32_t clear_color = 0xFF000000u;
static struct xenon_gpu_statistics statistics;
static uint64_t hook_ticks[6];
/* (this frame's, for the profiler's record of each frame: handing draws to the
   GPU, waiting for the GPU, waiting for the screen, the hooks' vertices, pixel state, whole) */
static uint32_t frame_ticks[6];
static int frame_ticks_depth;
static uint32_t frame_gpu_ticks;   /* the GPU's time on the frame last waited for */
/* (the time base's lower half) that frame's: when the GPU could begin on it, when it was seen done, when the display took it.
   For the session log, read on this thread at the present's end */
uint32_t xenon_gpu_frame_before[3];
void xenon_profile_frame(uint32_t frame, uint64_t begin, uint64_t end, const uint32_t *values) __attribute__((weak));
static uint64_t draw_ticks;   /* time base ticks inside xenon_gpu_draw since the last report */

/* GPU marks (2026-12-04; HALO_XENON_GPU_MARKS=<n>, off unless set). What the GPU is doing
   inside a frame, measured by the GPU itself: at chosen places in the command stream the command
   processor copies its clock (RBBM_PERFCOUNTER1, 498.75 MHz, ten times the time base; libraries/xsdk/
   docs/HARDWARE.md, "A clock the GPU and the CPU both read" and "Queries and events") into memory
   with PM4_REG_TO_MEM: the time it reached that place. Where pixels must be finished first it is
   told to wait until idle before (the resolves wait so anyway). Every n-th frame each draw gets
   one too, and a PM4_EVENT_WRITE_SHD time stamp (PS_DONE_TS with bit 31: the time its pixels
   were done, on a clock of the same rate from another start, set against the first at the
   frame's end, where both are written once the GPU is idle). The marks come back when the frame
   is waited for (gpu_finish_frame) and go, with the frame's numbers (command words, constants
   uploaded, shader changes, resolves), to the profiler (xenon_profile_gpu)
   and so to ./calls.bin. Off,
   every place below costs one test of a variable. Not with HALO_XENON_EMIT_THREAD. */
#define MARK_ROOM 4096u
#define MARK_FRAME_WORDS 32u
enum
{
	MARK_START = 1,         /* the first commands after the frame before was handed over */
	MARK_FLUSH = 2,         /* a batch of noted draws begins */
	MARK_UNLOCKED = 3,      /* its vertices and indices made visible to the GPU */
	MARK_DRAW = 4,          /* after a draw (every n-th frame); arg: its index in the batch */
	MARK_DRAWS_DONE = 5,    /* a batch's draws all handed on */
	MARK_RESOLVE_IDLE = 6,  /* before a copy out of the GPU's fast memory, everything before it finished; arg: which */
	MARK_RESOLVE_DONE = 7,  /* the copy done */
	MARK_FRAME_IDLE = 8,    /* the frame's last command, the GPU idle */
	MARK_TEST = 9
};
/* (which copy: 1 drawing into a texture ends, 2 the screen copied for an effect, 3 depth copied for
   visibility tests, 4 a texture filled, 5 the small picture, 6 the frame to the screen) */
extern int stat_alu_uploaded;   /* (libxenon, xe.c: words of constants put in the commands) */
void xenon_profile_gpu(const uint32_t *frame, const uint32_t *marks, unsigned int count) __attribute__((weak));
void Xe_pStep(struct XenosDevice *xe, int x);
void Xe_pBlockUntilIdle(struct XenosDevice *xe);
#include <ppc/cache.h>

/* the frame's own counts (words of mark_frame) */
#define MARK_COUNT(word) ((void)0)
#define MARK_ADD(word, value) ((void)0)

/* GPU counters (2026-12-04, helper gpucounters; HALO_XENON_GPU_COUNTERS=1, off unless set). What
   share of the GPU's time goes to vertex work and what to pixel work, counted by the GPU's own
   performance counters (register numbers from Xenia's
   register_table.inc, select values from the 360's GPUPERFEVENT_* names). At each frame's end, once the GPU is
   idle (Xe_pBlockUntilIdle above it), the command processor copies every counter into memory
   (PM4_REG_TO_MEM, as the GPU marks copy the clock); the processor reads them when the frame has
   been waited for (gpu_finish_frame) and logs the change since the frame before:
       xgpu: gc <frame> <set> <draws> <value> ...
   The four shader-unit counters take turns between counter sets, one set a frame (written after the
   frame's copies, with the GPU idle). In timed batches (HALO_XENON_DRAW_TIMES) each draw's counts
   are read too, by the processor after each draw's wait: "xgpu: tc <batch>.<index> <set> <values>".
   Off, every place below costs one test of a variable. */

/* which inputs a vertex shader reads, from its list of vertex fetches (as
   libxenon's Xe_ShaderApplyVFetchPatches reads it), and the vertex format
   for them: four floats each, in the order of their locations. xost numbers
   an input by its location: 0 POSITION, 1 COLOR, 2 and on TEXCOORD 0 and on. */
/* (nothing of a frame is on another thread from here on: defined with xenon_gpu_draw) */
static void job_wait(void);

/* Drawing below the screen's size (2026-12-01, HALO_XENON_RENDER_SIZE=<width>x<height>,
   for example 960x540; a thing many Xbox 360 games did). The
   GPU's time in a frame is mostly filling pixels, and a smaller picture has
   fewer. The game's frame is drawn into a texture of that size, and at the
   frame's end one rectangle with that texture, smoothed, is drawn over the
   whole screen. OFF unless the setting is there: the picture is softer, and
   the requirement is 720p until a size has passed a blind test.
   Not together with HALO_XENON_DEFER_DRAWS (its remembered constants do not
   know of the rectangle's). */
#include "blit_shaders.h"
static struct XenosSurface *screen, *small;

/* Two screen buffers, and a wait for the refresh that reads the display right (2026-12-04; on by
   default, HALO_XENON_DOUBLE_BUFFER=0 goes back to one buffer).
   With one buffer the frame's copy went into the picture the TV was being sent, and the picture
   tore: rows 288 to 308 of 720 in a capture of Blood Gulch. With two, each frame is copied into the buffer not shown, and the display
   is given its address only after gpu_finish_frame has seen the GPU finish it (screen_wait, at the
   next frame's end).
   When the display takes a new address (Linux radeon r500_reg.h and rs600.c, rs600_page_flip):
   AVIVO_D1GRPH_FLIP_CONTROL 0x6148 bit 0 is AVIVO_D1GRPH_SURFACE_UPDATE_H_RETRACE_EN, "flip at
   hsync"; rs600_page_flip writes it for an immediate flip and 0 for one at the vertical blank,
   holding AVIVO_D1GRPH_UPDATE_LOCK (0x6144 bit 16) around the address write until
   AVIVO_D1GRPH_SURFACE_UPDATE_PENDING (0x6144 bit 2) goes high. libxenon writes 1 (xenos.c,
   xenos_set_mode_f2). Measured on the console (2026-12-04): with flip
   control 0 the pending bit goes high at the write and clears at line 722, the start of the
   vertical blank, wherever the write was (lines 100 to 660); with 1 it clears 42 us after the
   write, on the same line. The lock bit changes nothing seen. So the address is written with flip
   control 0, and the old buffer is copied over only once pending has cleared.
   Reading the display: some reads of its registers are wrong while the game runs (in the bench's
   loop the line, 0x6530, read 65535, and libxenon's vertical-blank bit, 0x6534 bit 12, came on
   150 to 270 us after the wait began, so frames went out about every 12 ms and the flips and
   copies landed anywhere). display_read takes a read only when the line read around it is a real
   one. The bit itself is read right: it comes on at line 720 and stays on to about line 302, so
   it is not a blank flag; only its rising edge is used. Captured
   at 60 frames a second and checked by following the
   moving bar: with libxenon's reads one
   buffer split 360 of 434 frames, two buffers 177 of 440; with display_read one buffer 599 of
   614 (all at rows 146 to 150), two buffers 1 of 614, at the bench's own switch to the next mode.
   The second buffer: physical 0x1E400000, above libxenon's (FB_BASE 0x1E000000, xenos.c), in the
   top 32 MB that the heap (ending at the stack's top, 0x9E000000)
   and the link map leave unused. Not from the heap, which
   is full on some levels. libxenon's edram_init copies a picture to
   0x1F923000 (edram.c), well above it. */
#define SCREEN_SECOND (XGPU_SCREENS + 0x400000u)   /* (inside the Xbox's own system both lie at the end of our piece of memory: xbox360/places.h in the game's tree) */
#define FLIP_CONTROL (0x6148 / 4)
#define GRPH_UPDATE (0x6144 / 4)
#define GRPH_ADDRESS (0x6110 / 4)
#define DISPLAY_LINE (0x6530 / 4)
#define DISPLAY_STATUS (0x6534 / 4)
#define UPDATE_PENDING 4u
#define UPDATE_LOCK 0x10000u
static int double_buffer;
/* (HALO_XENON_FLIP_CHECK, debug, off by default; 2026-12-07, the top-of-screen band.
   1: the display line at which each new screen address is seen taken; one taken before line 700 (the
   blank begins at 720) is said, and counted in the 10-second line. 2: also a sum of one word in every
   2 KB of a screen buffer, read from memory, when it is given to the display, once the display has
   taken it, and at the next frame's end, while it is still shown; a sum that changed means the buffer
   was written after the GPU was seen finished, or while it was being shown. Each sum costs about a
   millisecond. On a10's fast turns: none of about 9,000 flips taken before line 700, none of about
   4,800 buffers changed) */
static uint32_t screen_address[2];   /* libxenon's, then the second */
static int screen_ready;             /* the GPU has a picture in screen->ptr not yet shown */
/* the time base's rate, a hardware fact: the processor's clock, 3.192 GHz, over 64 */
#define TIMEBASE_TICKS_A_SECOND 49875000ull
/* Halo 360 FPS (2026-12-15): the display as measured (display_timing.h, display_measure); its refresh for OpenCE
xenon_present_gate.c, 0 when not measured */
static struct display_timing measured_display;
volatile uint32_t xenon_gpu_refresh_ticks;
/* (flip_poll looks at the GPU and the display at most this often: each look is a few microseconds of register reads,
so about 1% of the drawing layer's thread; the gate counts it in its margin: a picture is given at most this late) */
#define FLIP_POLL_TICKS (TIMEBASE_TICKS_A_SECOND / 4000)
const uint32_t xenon_gpu_flip_poll_ticks = FLIP_POLL_TICKS;
/* Halo 360 FPS (2026-12-14): the early flip, HALO_XENON_FLIP_OWN (flip_early_* below) */
static int flip_early = -1;           /* the setting: -1 not read yet */
static int flip_early_frame;          /* the frame kicked last may be given to the display before the next present */
static int screen_asked;              /* screen->ptr's address is written, the display has not been seen to take it */
static int screen_taken_seen;         /* ...and it has been seen taken (the buffers are swapped at the next present) */
static uint64_t screen_asked_at, screen_taken_at, flip_polled_at;
static uint32_t screen_asked_line;
static uint32_t frame_batch_began;    /* the drawing layer's thread began the batch of the frame being presented */
static uint64_t frame_take_wait;      /* the present's wait for the take of the picture before, of the frame kicked last */
static int frame_path_noted;          /* that frame's path is in xenon_gpu_tail_ticks */
static unsigned int flips_early;      /* pictures given to the display before their next present, in 10 s */
/* (read by xbox360/graphics/xenon_present_gate.c, on the game's thread) */
volatile uint32_t xenon_gpu_kicked_frames, xenon_gpu_taken_frames;
/* when each of the last eight takes was, by its number counted from 0 (OpenCE xenon_present_wait.c, which pictures came late) */
volatile uint32_t xenon_gpu_takes_at[8];
volatile uint32_t xenon_gpu_last_take_at;   /* the time base's lower half at the last take seen */
volatile uint32_t xenon_gpu_tail_ticks, xenon_gpu_tail_count;
volatile int xenon_gpu_flip_early_on;
/* (xbox360/graphics/xenon_d3d.inl, the drawing layer's thread: when it began the batch now run; 0 elsewhere) */
extern volatile uint32_t xenon_batch_began_ticks __attribute__((weak));
/* (when the display took the picture of the last stage-3 call of xenon_lag_frame: OpenCE xenon_delay.c) */
volatile uint32_t xenon_screen_taken_at;
static unsigned int flips, flips_held, flips_late, flips_misread, flip_wait_ticks_max, display_bad_reads, display_gave_up;
static uint32_t update_rest;          /* GRPH_UPDATE's other bits, read at the start */

/* (HALO_XENON_PLACE, on unless 0, the coarse split of 2026-12-07: a wait for the display or the GPU
   drops this hardware thread to low priority for a moment each turn, as xenon_threads.c's waits do,
   so the thread it shares a core with (the loader, 5) gets the issue slots; before, these waits spun at
   normal priority, taking half of them for nothing) */
static int wait_low = -1;

/* a display register, read until the line read before and after it is a real one (at most 1124,
   the last line number of a 1125-line mode, 1080p's); after 1000 tries the last value, counted
   and said (display_give_up) */
static void display_give_up(const char *what);

static void display_measure(void);

static struct XenosShader *blit_vertex, *blit_pixel, *blit_flat;
static struct XenosVertexBuffer *blit_vertices;

/* The performance overlay (2026-12-21: the frames a second and each thread's use at the bottom left, in place of
   the line of numbers there since 2026-12-01). overlay_graph.h, xgpu_overlay.inl. Where it is on
   each screen (2026-12-22): overlay_place.h.
   The threads: the share of a quarter of a second a hardware thread was not waiting (OpenCE xenon_threads.c).
   The GPU: the share in which anything in it worked, by its own counter (xgpu_overlay.inl). Until 2026-12-24 a wait was work but
   for the naps in it, and the GPU had all the time from a frame's first piece to its last: on a menu nearly all there is. */
#include "xbox360/overlay/overlay_graph.h"
#include "xbox360/overlay/overlay_ping.h"
#include "xbox360/overlay/overlay_ping_shaders.h"
#include "xbox360/overlay/sys_gpu.h"
#include "xbox360/overlay/sys_slide.h"
static int overlay_on, overlay_hidden, overlay_everywhere = 1;   /* (the pause menu's setting, from the game's side: put away; in films and on the
                                            menus' pages too, not in play alone) */
static struct sys_over overlay_picture;
static struct sys_over overlay_light;    /* the rectangle its ping's light is drawn on, */
static struct og_ping overlay_ping;      /* what the ping's programs measure by, */
static struct XenosShader *overlay_ping_vertex, *overlay_ping_pixel[2];   /* the programs, */
static int overlay_pings;                /* and whether they are there */
static struct og_state overlay_state;
static struct og_place overlay_place;
static struct og_screen overlay_screen;  /* what the frame being presented shows, as the game says it, */
static int overlay_told;                 /* if it does */
/* the frame handed over: when the GPU could begin on it, and when it was first seen finished (0: not yet), for the profiler */
static uint64_t overlay_submitted;
static uint64_t overlay_done;
static uint64_t gpu_handed_at;           /* (direct draws) when the GPU could begin on the frame being presented */

static void small_forget_constants(void);

/* The hierarchical depth test (2026-12-01; on unless HALO_XENON_HIZ=0). This GPU tests depth after the pixel shader, so a hidden pixel costs what a shown one
   does (7 hidden layers of the game's wall shader 40.6 ms). Its only test before
   the shader is a coarse one, register 0x2203 (RB_HIZCONTROL), which libxenon leaves 0: with it
   the same 7 layers cost 0.22 ms. What the bits do and what keeps its buffer right is from the
   xsdk project's hardware notes (github.com/xenosworks/xsdk, docs/HARDWARE.md, "Hierarchical
   depth, milestone 30"; MIT), measured there on a console:
     - bit 0 writes the buffer, bit 1 tests it, bit 4 turns the test to greater-than (the game's
       depth is reversed: 1 near, 0 far, cleared to 0);
     - the buffer is set only by a depth clear done with bit 0, from register 0x231C (the top 11
       bits of the clear's depth). libxenon's clear has the register at 0, so the buffer kept
       the frame before's nearest depths and threw nearly everything away (the first try here:
       a black picture). hiz_clear is libxenon's clear (xe.c, Xe_ResolveInto as Xe_Clear calls
       it) with those two registers set;
     - after a clear the next draw's first block tests old values, unless a whole-screen draw
       that the buffer rejects comes first: hiz_settle;
     - the test ignores the draw's own depth compare: it is on only for compares on the clear's
       side (greater, greater-equal, equal, never), and a draw that writes depth with any other
       compare may push depth past the buffer's bound, so the test is off from there to the
       frame's end;
     - pixels a shader discards, and draws that do not write depth, leave the buffer alone;
     - the test knows only the polygon's depth, not one the pixel shader sets: such draws go without it
       (sets_depth, hiz_for_draw). */
void Xe_pSetSurfaceClip(struct XenosDevice *xe, int offset_x, int offset_y, int sc_left, int sc_top, int sc_right, int sc_bottom);
void Xe_pSetEDRAMLayout(struct XenosDevice *xe);
void Xe_pSetClearValues(struct XenosDevice *xe);
static int hiz_wanted = -1, hiz_live;
static struct XenosVertexBuffer *hiz_square;

#include "xe_hiz.h"

static void small_forget_constants(void);

/* Halo 360 FPS (2026-12-15): the system layer (xbox360/overlay/sys_gpu.h, linked in): its guide blade and power menu are drawn over the frame, as its last draw before
   the resolve to the screen, by whichever thread resolves (the game's, or T1's job_run). It draws only while one is
   open, and then leaves the GPU's constants changed: system_forget_constants. */
static void system_forget_constants(void);

/* the frame's end: its picture to the screen, everything cleared for the next */
static void small_resolve(void);

static void small_forget_constants(void);

static void hud_formats_get(void);   /* (the high-res HUD's formats, said at start; below) */
static int hud_formats_read;

/* The end of a frame (2026-12-01). libxenon's Xe_Sync hands the frame to the
   GPU and then spins until the GPU has drawn it: the processor idles for
   that long (29 to 44 ms a frame in the game, after the shader and texture
   work), and only then does the game's next tick start. Instead the frame
   is handed over and the wait is left for later (HALO_XENON_LATE_SYNC=0
   puts the wait back at the frame's end; measured on the console the same
   day: 106 to 132 frames in 10 s on the first level, about 93 to 110 on the
   vehicle level, the same ticks and the same pictures to the pixel). The
   wait is done by the first call that next needs the GPU or memory the
   GPU reads (a draw, vertex or index room, a texture, the next frame's end),
   so the GPU draws while the game works out its next tick. What the wait
   does is libxenon's own (xe.c, Xe_pDebugSync and Xe_Sync): the GPU writes a
   frame number to memory when it reaches the end of the frame's commands.
   Every wait on the console has a time limit: 5 seconds, then a line in the
   log, and the program goes on. */
void Xe_pStep(struct XenosDevice *xe, int x);
void Xe_pBlockUntilIdle(struct XenosDevice *xe);
void Xe_pSyncFromDevice(struct XenosDevice *xe, volatile void *data, int len);
static int frame_pending;
static unsigned int gpu_wait_ms;
/* Two sets of frame buffers (2026-12-01, HALO_XENON_TWO_BUFFERS=1, only with
   HALO_XENON_DEFER_DRAWS=1). With one set, the frame's vertices and indices
   are written where the GPU may still be reading the frame before, so the
   first write of a frame has to wait for the GPU: on the first level 16 ms of
   every frame were still spent there. With two sets used in turn, a frame is
   written beside the one being drawn, and the wait is left to the frame's
   end, when its draws are handed over: the GPU then has the whole of the
   processor's next frame to draw in. Still waited for at once: a texture
   that exists being written again (the GPU may be reading it). */
extern void (*xenon_lag_frame)(int stage);
static void gpu_finish_frame(void);
static void visibility_finished(int finished);

static void flip_poll(void);

/* (OpenCE xenon_d3d.inl xenon_d3d_idle_work: the drawing layer's thread waits for its next batch) */
static uint32_t present_thread = 0xFFFFFFFFu;   /* the hardware thread of the last present */

/* (draws that were put off go to the GPU first: further down, with xenon_gpu_draw) */
static void flush_deferred(void);

/* (2026-12-04, speed12 D: HALO_XENON_TEXTURE_LOG=1 says every handle made and given back, with the
   caller's address and the frame, to find why two runs number their textures differently) */

/* ---------- a shader the file does not have, from the Mac

   The game generated a shader text whose compiled form is not in the shader
   file. With HALO_XENON_SHADER_SERVER set (to anything but 0), the console
   says so on the network (a broadcast, UDP port 7364, twice a second) and a server on the Mac connects
   to the console (TCP port 7363),
   takes the text, compiles it and answers on the same connection with the
   shader; the Mac keeps the text for the next shader file. The Mac connects
   to the console and not the other way round because on this network only
   connections the Mac starts get through (its address has a mask that sends
   its answers by way of the router; seen 2026-11-30). The wait is bounded
   (15 seconds), and after two failures in a row no more are tried in this
   run. Runs on the first hardware thread, as all the network does. With the
   game's hooks on another thread (HALO_XENON_HOOK_THREAD, the default) it is
   never asked; the game saves a missing shader's text to the data drive
   instead (OpenCE xenon_d3d.inl, xenon_shader_save_offer). */

/* (2026-12-04) HUD memory techniques: a high-res HUD sheet in a
   smaller format, encoded here (xbox360/graphics/hudformat.h, the same encoder as on the Mac).
   HALO_XENON_HUD_FORMAT is a list of format names (hudformat.h,
   hudfmt_names), each sheet taking the first that keeps its channels: class G (red, green, blue and
   alpha equal) and W (white where seen) need one, LA (grey and alpha) two, C (colour) four. The
   meters' sheets stay 32-bit: their shader reads their red exactly. Unset: dxt5a,dxn,dxt5, the default
   since 2026-12-05 (run "rec" of the doc); HALO_XENON_HUD_FORMAT=none keeps every sheet 32-bit,
   as before. Said at start (start, below). */
#include "hudformat.h"

static unsigned int hud_formats[4], hud_format_count;
static int hud_formats_read;

/* The kept vertices' room ran out since it was last emptied. (Until 2026-12-02 it was never
   emptied: about 80 seconds into the first level's opening it was full, and from then on every
   range that would have been kept was hashed whole and converted every frame: 123 ms of vertex work
   a frame, 7 to 12 frames a second.) */
static int kept_full;
static unsigned int kept_resets;

/* Shader constants (2026-12-01). libxenon keeps the GPU's constant registers
   in memory and, at a draw, sends the GPU every group of sixteen that was
   written since the last one, changed or not. The game's draws set 197
   vertex constants, 33 pixel constants and each shader's literal constants
   every time, so nearly all of it was copied three times and sent for every
   draw: 300 MB of copying and comparing every ten seconds on the vehicle
   level. Here is what each register was last
   given; set_constants hands libxenon only the registers whose value
   differs, in runs. Everything that sets a constant goes through it, in the
   order the old code set them, so a literal written over a game constant's
   register (or the other way round) is seen like any other change. */
static float constants_given[2][256][4];       /* [0] vertex, [1] pixel */
/* 0: the next draw looks at every vertex constant of the game, not only at the groups marked as changed */
static int all_given;
static unsigned char constants_known[2][256];

/* Draws put off to the end of the frame (2026-12-01, HALO_XENON_DEFER_DRAWS=1).
   libxenon's buffer unlock tells the GPU to forget what it has read of that
   memory and then makes the GPU wait until it has (xe.c, Xe_pUnlock,
   Xe_pInvalidateGpuCache), and a draw's vertices and indices were unlocked
   just before it: 300 to 600 of those waits a frame, in the GPU's own time.
   With this on, a draw is only noted: what it is, and which constants it
   changes (set_constants writes them down instead of handing them on). At
   the frame's end, or before anything that would change what a noted draw
   must see (a texture being written), the frame's vertices and indices are
   unlocked once and the noted draws are handed over in their order, each
   with its changes of constants. What the GPU is given is the same; only
   when the buffers are unlocked differs. */
#define DEFERRED_DRAWS 4096
#define DEFERRED_CONSTANTS 65536
struct deferred_draw
{
	struct xenon_gpu_draw draw;
	unsigned int first_constant, constant_count;
};
struct deferred_constant { unsigned char pixel, reg; float value[4]; };
/* (two sets: one being noted into, and, with HALO_XENON_EMIT_THREAD, one being handed to the GPU by another thread) */
/* (3.8 MB, only where draws are not written straight as commands: start()) */
static struct deferred_draw *deferred_sets[2], *deferred;
static struct deferred_constant *deferred_constant_sets[2], *deferred_constants;
static unsigned int deferred_count, deferred_constant_count;
/* (2026-12-04, HUD memory techniques) which of a batch's deferred draws are the HUD's: OpenCE's
   xenon_hud_time (HALO_XENON_HUD_TIME=1, off unless set) notes the count at hud_draw_screen's start
   and end; a batch timed draw by draw (HALO_XENON_DRAW_TIMES) says them in an "xgpu: thud" line, so
   tools' sums can take the HUD's GPU time apart */

/* what a draw being handed to the GPU reads its buffers and noted constants from (the current ones, or a frame job's) */
static struct XenosVertexBuffer *emit_vertices;
static struct XenosIndexBuffer *emit_indices;
static const struct deferred_constant *emit_constants;
static unsigned int vertex_synced, index_synced;   /* how far the frame's buffers have been unlocked for the GPU */

static unsigned int gpu_sync_us(void);
static int recording;                              /* set_constants notes instead of handing on */

/* Trimmed pairs (2026-12-01; HALO_XENON_TRIM=0 turns them off). Every one of the game's vertex
   shaders hands nine values on to the pixel shader (the original console's fixed set: two
   colours, two back colours, four texture coordinates, fog), and the GPU pays for each of them
   at every pixel whether the pixel shader reads it or not: on the bench a whole-screen layer
   with one texture sample took 2.33 ms with nine handed on and 0.51 ms with two. The shader
   file (shaders/shader_build.py) holds, beside each pixel shader, one that declares only the
   values it reads, and for each vertex shader one that writes only those: a pair must agree
   exactly, so the two are looked up together and used together, or not at all. */
#define TRIM_MIX 0x7F4A7C15u
#define VERTEX_TRIM_MIX 0x85EBCA6Bu
/* Smoke that stands in the level (2026-12-22). A puff of it has a map of heights, and its pixel shader gave every pixel a depth
   made of that. A shader that gives a depth draws a fifth of the pixels a clock: in Two Betrayals' closing film one cloud took
   14.3 ms so and 2.7 with the depth left out. So the shader file has a twin for each of the four (shaders/pairs), which
   compares the depth with the level's itself and throws the pixel away where the level hides it. It reads the level's depth
   from a copy of it: the one made for the lamps' tests (xgpu_visibility.inl) where nothing has written depth since, else one
   made for it. The chip's own test lets everything through meanwhile. The twin is used where that is the same: a draw on the
   screen that is tested "as near or nearer" and writes no depth. HALO_XENON_SMOKE_DEPTH=0, for a test: each gives its depth, as before */
#define TESTED_MIX 0x3C6EF372u
#define DEPTH_SLOT 8u                     /* the copy's place among the chip's 32 textures: the game's draws have the first four */
/* (a table looked through from a pair's own place onward until the pair or an empty place is
   found. The first form had one place a pair and no looking further: two pairs with the same
   place threw each other out at every draw, and each time the whole shader list was searched
   again; a played first level counted 10,000 "pairs" in three minutes) */
#define PAIR_PLACES 4096u
static struct { unsigned short vertex, pixel, vertex_trimmed, pixel_trimmed; } pairs[PAIR_PLACES];
static unsigned int pairs_found, pairs_missing, pairs_own;   /* (own: of those missing, the loading screen's) */
/* what the pairs' first draws have cost since the last line about them (time base ticks), with the lock that others wait for */
static struct { unsigned int count, ticks, longest; } pairs_new;

/* recorded NULL: the draw goes to the GPU now, with its vertices and indices
   unlocked just before it. Otherwise it is one that was put off: its buffers
   are unlocked already (flush_deferred) and its constants are the noted ones. */
/* Small pictures the game draws into: the sea's ripples and the characters' shadows (2026-12-03).
   Until now every such draw was skipped (xbox360/graphics/xenon_d3d.inl). The screen's depth
   and colour take the first 1440 of the GPU's 2048 tiles of fast memory (libxenon's
   Xe_SetRenderTarget, 1280x720); a small picture is drawn in the free ones after them, so the
   screen's picture stays where it is, and is copied into its texture before the next draw that
   goes anywhere else. No depth test there. The copy leaves the GPU's tiled layout. A 16x16 level
   is the right half of a 32x32 piece (xtexture.c, packed levels). Tested in a small
   program first (passes 2026-12-03). */
#define TARGET_FIRST_TILE 1440
static int target_now;             /* the handle of the picture being drawn into; 0: the screen */
static unsigned int target_now_level;

static int screen_copy_handle;
static int screen_copy_stale = 1;  /* something has been drawn on the screen since it was last copied */

/* Visibility tests (2026-12-03). The game asks how much of a light can be seen by drawing an
   invisible rectangle at its place and having its pixels counted. The GPU's counter hangs, so
   the tests are not drawn: the frame's depth is copied to memory where the first of them comes
   in the draws' order, and their rectangles are counted there on the processor when the frame is
   finished (gpu_finish_frame waits for that anyway). Two copies, as the GPU may be on one frame
   while the next is noted. A batch is one frame's tests. */
#define VISIBILITY_BATCHES 2
#define VISIBILITY_TESTS 2048
static struct
{
	unsigned char *copy;
	volatile int done;
	unsigned int test_count, copies;
	struct xvisible_test tests[VISIBILITY_TESTS];
	unsigned int counts[VISIBILITY_TESTS];
} visibility[VISIBILITY_BATCHES];
static int visibility_started;
static int visibility_next = -1;      /* the batch of the frame about to be ended */
static int visibility_pending = -1;   /* the batch of the frame the GPU is on */
static int visibility_copy_stale = 1; /* depth has been written since the last test was noted */
static unsigned int visibility_from, visibility_to;   /* and that one's part of the screen: another player's has a copy of its own */
/* the level's depth for shaders that read it (TESTED_MIX): the last copy made, by the lamps' tests or into depth_read_own, and whether
   depth has been written since. (The hand-off's) */
static unsigned char *depth_read_own;
static uint32_t depth_read_at;        /* the GPU's address */
static int depth_read_stale = 1;
static unsigned long depth_read_given, depth_read_made;
static unsigned int visibility_us, visibility_frames, visibility_pixels;

/* A draw with a depth bias that grows with the surface's tilt (2026-12-03).
   libxenon's draw calls write 0 to the GPU's polygon offset first (xe.c, Xe_pStuff), so draw_game
   below is the same calls with the offset instead. The register counts sixteenths of a pixel. */
void Xe_pSetState(struct XenosDevice *xe);
void Xe_pSetIndexOffset(struct XenosDevice *xe, int offset);
void Xe_pDrawNonIndexed(struct XenosDevice *xe, int cnt, int primtype);
void Xe_pDrawIndexedPrimitive(struct XenosDevice *xe, int primtype, int num_points, u32 indexbuffer, u32 indexbuffer_size, int indextype);
int Xe_pCalcVtxCount(struct XenosDevice *xe, int primtype, int primcnt);

/* Pixel centres (2026-12-04). libxenon sets the GPU's pixel centres on whole numbers
   (PA_SU_VTX_CNTL = 4, xe.c Xe_pGInit0; libraries/xsdk/docs/HARDWARE.md, "Pixel centres sit on whole
   coordinates"), but the game's shaders are made for OpenGL's, on halves: they add half a pixel
   (game/source/platform/graphics/nv2a_vsh.c, "Direct3D 8 puts pixel centres..."). So every edge and every
   letter came out half a pixel right of and below the Mac's. The game's draws move the viewport
   half a pixel up and left instead (PA_CL_VPORT_XOFFSET and _YOFFSET, 0x2110 and 0x2112). libxenon
   writes its own values only when its state changed, so they are written after its state, at
   every game draw; libxenon's own draws (resolves, the frame's overlay) keep whole-number centres.
   HALO_XENON_FIX_OFF 256 turns this off. */
static int half_pixel = -1;

/* the noted draws to the GPU: the frame's vertices and indices written since
   the last time are unlocked once, then each draw in its order */
/* The end of a frame on a borrowed thread (2026-12-01,
   HALO_XENON_EMIT_THREAD=<hardware thread, 1 to 5>, with the two settings
   above). Handing a frame's noted draws to the GPU is libxenon's work, about
   5 ms a frame, and then the GPU is waited for; none of it needs the game.
   All six hardware threads are taken (the game starts five besides its
   first), so no thread is started: one of the game's own, which waits nearly
   always, does a posted frame from inside its wait (OpenCE
   xbox360/system/xenon_threads.c calls xenon_gpu_idle_work there). The
   game's thread posts the frame and goes on to its next tick.
   Rules that keep it safe: only one thread at a time touches libxenon or
   anything a frame job reads (job_wait at every entry that does); a posted
   job nobody has started is done by whoever needs it gone, so nothing
   depends on the borrowed thread coming round; a frame that is to be saved
   is done the old way, on the game's thread. */
static struct
{
	struct deferred_draw *draws;
	const struct deferred_constant *constants;
	unsigned int draw_count;
	struct XenosVertexBuffer *vertices;
	struct XenosIndexBuffer *indices;
	unsigned int vertex_from, vertex_to, index_from, index_to;
	int refreshes;
	unsigned int clear_color;
	int visibility;
} job;
static volatile int job_state;   /* 0 none, 1 posted, 2 being done */

/* A depth-first pass (2026-12-01, HALO_XENON_DEPTH_FIRST=1; off unless set, until its pictures
   are checked). The GPU shades every pixel that passes the coarse hierarchical test, whatever is
   drawn over it later; the game draws in an order of its own, so much of a frame is shaded and
   then covered (the numbers on the screen had the GPU at 99%). In a bench eight layers
   of the game's wall shader drawn far to near cost 46.4 ms; with their depth drawn first in the
   GPU's depth-only mode, which runs no pixel shader, 7.1 ms: 1.1 ms for the eight layers' depth,
   and the shading of the nearest alone.
   Before a batch of noted draws goes to the GPU, the ones that are plain solid surfaces are
   drawn once in that mode: depth tested and written with the compare "nearer or as near", no
   blending, no pixel thrown away by its shader. Then every draw goes out as before; a solid
   surface passes its own depth again ("as near") where it is the nearest and is thrown away by
   the hierarchical test nearly everywhere else.
   The vertex constants noted with each draw are handed on in the first pass as in the second,
   so the first leaves them as the batch's end has them; they are put back to the batch's start
   before the second. Only for draws handed over by the thread that noted them (not with
   HALO_XENON_EMIT_THREAD), and only while the hierarchical test is on. */
static float depth_first_start[256][4];   /* the vertex constants as given when the batch's first draw was noted */

/* What the GPU spends on each draw of a frame (2026-12-01, HALO_XENON_DRAW_TIMES=<n>: every
   n-th batch of draws; a measuring tool, off unless set). The GPU is handed one draw at a time
   and waited for, as libxenon's Xe_Sync does in the middle of a frame, so the frame itself is
   slow; what is learned is which draws its time goes to. The lines come out four a frame over
   the next frames (the log loses lines sent in a burst). */

/* Which draw changes a pixel (2026-12-03, HALO_XENON_PROBE=x,y,x,y...; a looking tool, off unless
   set). In a frame that is saved the GPU is handed one draw at a time, and after each the colour,
   depth and stencil at each place are read back; a draw that changed one is said in the log. */

static void flush_deferred_body(void);

/* (HALO_XENON_LAG, xenon_input.c: told when a frame's end begins (0), when it has been
   handed to the GPU (1), when the GPU has finished it (2) and, with two screen buffers, when the
   display has taken the last finished frame's buffer at the vertical blank (3, screen_wait)) */
void (*xenon_lag_frame)(int stage);

/* (Halo 360 FPS drawing-layer check mode, HALO_XENON_LAYER's 8, off unless set: the command buffer read back after each
   draw's Xe_pSetState and compared with libxenon's arrays, xgpu_lean.h) */
static struct xgpu_lean_check lean_check;
static unsigned long lean_flushes;
static int lean_said;   /* (the check's first differences said) */
#define LEAN_CHECK() ((xgpu_lean_setting() & 8) != 0)
static int lean_check_draw;

/* Halo 360 FPS (2026-12-17): what writing a draw's commands changes, behind one pointer.
The main emitter is the drawing layer's own (libxenon's device and this file's variables, as before); a recorder's
(xgpu_direct.inl) has its own copies of what changes. Only the main emitter switches targets, makes copies, waits for
the GPU or writes the textures' shared descriptions. */
struct emitter
{
	struct XenosDevice *xe;
	int *lean_check_draw;
	int *hiz_live;
	int *screen_copy_stale;
	struct xenon_gpu_statistics *statistics;
	uint64_t *draw_ticks;
	int main;
};
static struct emitter main_emitter = { &device, &lean_check_draw, &hiz_live, &screen_copy_stale, &statistics,
	&draw_ticks, 1 };
static int emit_began;   /* (a frame's first draw handed on has set up libxenon's state: draw_emit) */

/* ---- functions of the included files (console/xgpu/xgpu_<job>.inl) ---- */
static int frame_wrap_on(void);
static uint32_t red_low(uint32_t argb);
static __attribute__((no_instrument_function)) uint32_t mark_now(void);
static __attribute__((no_instrument_function)) void mark_put(unsigned int kind, unsigned int arg, int idle, int event);
static __attribute__((no_instrument_function)) void mark_calibrate(uint32_t *tb, uint32_t *gpu, uint32_t *gpu_high);
static void marks_start(void);
static void marks_handed_over(unsigned int frame, uint32_t present_begin, uint32_t kick_begin, uint32_t kick_end, uint32_t dwords);
static void marks_finished(uint32_t wait_begin, uint32_t wait_end, int finished);
static void counters_start(void);
static void counters_frame_end(uint32_t frame);
static void counters_finished(int finished);
static void resolve_into(struct XenosSurface *surface, int source, int clear, int why);
static uint32_t be32(const unsigned char *p);
static int read_pack(const char *path);
static void loading_shaders_add(void);
static int load(struct shader *shader);
static void take_seen(uint64_t at);
static void wait_turn(void);
static void waited_since(uint64_t began);
static uint32_t display_read(unsigned int index);
static int display_in_blank(void);
static void display_give_up(const char *what);
static void screen_setup(void);
static int screen_address_write(uint32_t address);
static void screen_show(uint32_t address);
static uint64_t display_measure_limit(void);
static int display_measure_wraps(void);
static int display_measure_take(int first);
static void display_measure(void);
static uint64_t take_wait_limit(void);
static uint64_t take_time(uint64_t asked_at, uint32_t line, uint64_t now);
static void screen_wait(int refreshes);
static int setting_defer(void);
static int setting_two_buffers(void);
static void stream_source(struct XenosDevice *xe, struct XenosVertexBuffer *vb, unsigned int offset, unsigned int stride);
static void blit_load(void);
static void small_start(void);
void xenon_gpu_overlay_show(int shown);
static void overlay_start(void);
static void overlay_take(uint64_t at);
static void overlay_draw(int saved);
static void overlay_black_frame(void);
static void hiz_settle(void);
static void hiz_frame(void);
static void system_draw(void);
static void frame_resolve(int drawn);
static void small_resolve(void);
static int screen_values_sane(uint32_t address, uint32_t pitch, uint32_t width, uint32_t height);
static void screen_values_check(struct XenosSurface *surface);
static int start(void);
static void gpu_before_frame_write(void);
static void gpu_peek(void);
static void frame_path_note(uint64_t done);
static void gpu_finish_frame(void);
static void flip_poll(void);
static uint32_t hardware_thread_now(void);
static void direct_enter(void);
static void direct_leave(void);
void xenon_gpu_flip_poll(void);
static int flip_early_read(void);
int xenon_gpu_ready(void);
int xenon_gpu_vertex_shader(unsigned int hash, unsigned int *inputs, unsigned int *stride);
int xenon_gpu_pixel_shader(unsigned int hash);
static __attribute__((noinline)) int texture_handle_new(void);
static int texture_handle_left(void);
void xenon_gpu_texture_free(int handle);
int xenon_gpu_texture(int handle, unsigned int width, unsigned int height, const unsigned long *argb);
int xenon_gpu_shader_from_source(unsigned int hash, int stage, const char *source, unsigned int variant, unsigned int kept_as);
static void texture_memory_changed(void *start, unsigned int bytes);
int xenon_gpu_texture_native(int handle, const struct xenon_gpu_native_texture *texture);
int xenon_gpu_texture_rows(int handle, unsigned int top, unsigned int bottom, const void *source, unsigned int row_bytes);
static void hud_formats_get(void);
static unsigned int hud_sheet_class(const uint32_t *top, unsigned int texels);
static void hud_class_form(unsigned int klass, int meters, struct xenon_gpu_hud_form *form);
void xenon_gpu_hud_form(const unsigned long *top, unsigned int width, unsigned int height, int meters, struct xenon_gpu_hud_form *form);
unsigned long xenon_gpu_hud_encode(const struct xenon_gpu_hud_form *form, const unsigned long *words, unsigned int width,
	unsigned int rows, void *out);
int xenon_gpu_texture_hud(int handle, const struct xenon_gpu_native_texture *texture, int meters);
int xenon_gpu_volume_texture(int handle, unsigned int width, unsigned int height, unsigned int depth, const unsigned long *argb);
int xenon_gpu_cube_texture(int handle, unsigned int side, const unsigned long *const faces[6]);
void *xenon_gpu_vertex_space(struct xenon_gpu_recorder *r, unsigned int bytes, unsigned int *offset);
int xenon_gpu_kept_full(void);
void xenon_gpu_kept_reset(void);
unsigned int xenon_gpu_kept_level_ends(void);
unsigned int xenon_gpu_kept_border(void);
void *xenon_gpu_kept_space(unsigned int bytes, unsigned int *offset);
void *xenon_gpu_kept_again(unsigned int offset);
void xenon_gpu_kept_done(unsigned int offset, unsigned int bytes);
const void *xenon_gpu_kept_bytes(unsigned int offset);
unsigned int xenon_gpu_kept_used(void);
unsigned int xenon_gpu_kept_capacity(void);
unsigned short *xenon_gpu_index_space(struct xenon_gpu_recorder *r, unsigned int count, unsigned int *first);
static void small_forget_constants(void);
static void system_forget_constants(void);
void xenon_gpu_hud_mark(int begin);
static int frame_buffer_wrap(int vertex);
static void set_constants(int pixel, unsigned int first, const float *values, unsigned int count);
static void set_literals(const struct shader *shader, int pixel);
static struct shader *draw_pixel_shader(const struct xenon_gpu_draw *draw);
static int sets_depth(const struct shader *pixel);
static void draw_shaders(const struct xenon_gpu_draw *draw, struct shader **vertex, struct shader **pixel);
static void draw_constants(const struct xenon_gpu_draw *draw, const struct shader *shader, const struct shader *pixel);
static unsigned int target_across(const struct native_texture *native, unsigned int level);
static unsigned int target_down(const struct native_texture *native, unsigned int level);
static int target_has_depth(int handle);
static void target_switch(int handle, unsigned int level);
static int target_new(unsigned int width, unsigned int height, unsigned int levels, int kind);
int xenon_gpu_target(unsigned int width, unsigned int height, unsigned int levels, int depth);
int xenon_gpu_screen_copy(void);
static void screen_copy_make(void);
int xenon_gpu_visibility_start(void);
void xenon_gpu_visibility_test(int batch, unsigned int test, float left, float top, float right, float bottom, float z,
	unsigned int stencil_function, unsigned int stencil_reference, unsigned int stencil_mask, unsigned int from, unsigned int to);
static void depth_copy_make(int batch, unsigned int from, unsigned int to);
static void depth_copy_into(unsigned char *copy, unsigned int from, unsigned int to);
static void visibility_finished(int finished);
void xenon_gpu_visibility_frame(int batch);
int xenon_gpu_visibility_done(int batch);
unsigned int xenon_gpu_visibility_count(int batch, unsigned int test);
void xenon_gpu_visibility_free(int batch);
void xenon_gpu_visibility_cost(unsigned int *microseconds, unsigned int *frames, unsigned int *pixels);
static void target_fill(unsigned int argb);
void xenon_gpu_target_clear(struct xenon_gpu_recorder *r, int handle, unsigned int argb);
void xenon_gpu_clear_within(struct xenon_gpu_recorder *r, int alpha, int depth, unsigned int from, unsigned int to);
static void clear_within(const struct xenon_gpu_draw *draw);
static void smooth_within(unsigned int from, unsigned int to);
static void viewport_half_pixel(struct emitter *em);
static void draw_game(struct emitter *em, const struct xenon_gpu_draw *draw);
static int hiz_on_side(int greater, int function);
static u32 hiz_for_draw(struct emitter *em, const struct xenon_gpu_draw *draw, const struct shader *pixel);
static void draw_stencil(struct XenosDevice *xe, const struct xenon_gpu_draw *draw);
static void draw_emit(struct emitter *em, const struct xenon_gpu_draw *draw, const struct deferred_draw *recorded);
static void job_run(void);
static void job_take(void);
void xenon_gpu_idle_work(void);
static void job_wait(void);
static void depth_first(void);
static unsigned int gpu_sync_us(void);
static void flush_deferred(void);
static void flush_deferred_body(void);
void xenon_gpu_draw(struct xenon_gpu_recorder *r, const struct xenon_gpu_draw *draw);
void xenon_gpu_clear_color(struct xenon_gpu_recorder *r, unsigned int argb);
static void shot_frame(void);
static void save_frame(const char *path);
static void lag_timed_screen_wait(int refreshes);
void xenon_gpu_present(int refreshes, const char *save_to);
unsigned int xenon_gpu_ticks(void);
void xenon_gpu_note_time(int part, unsigned int ticks);
void xenon_gpu_note_skipped(void);
static int ring_turning(void);
static unsigned int ring_ms(void);
static int ring_start(void);
static void ring_start_done(void);
static void ring_black_draw(float alpha);
static void ring_before_resolve(int drawn);
static int ring_lets_show(void);
static void tell_delay_start(void);   /* (xgpu_direct.inl: when the GPU takes a new end of its ring) */
static int direct_on;   /* (xgpu_direct.inl: draws written straight as commands by the thread that records them) */
static int direct_setup(void);
static void hiz_prepare(void);
/* ---- end of the functions of the included files ---- */

/* ---- start-up and the settings read once ---- */

static int frame_wrap_on(void)
{
	static int on = -1;

	if (on < 0)
		on = !(getenv("HALO_XENON_FRAME_WRAP") && getenv("HALO_XENON_FRAME_WRAP")[0] == '0');
	return on;
}

/* Draws handed to the GPU at the frame's end, from two sets of frame buffers used in turn: on
   unless HALO_XENON_DEFER_DRAWS=0 or HALO_XENON_TWO_BUFFERS=0 says otherwise (the default since
   2026-12-01: on the console the first level went from 153 frames in 10 s to 210 with both, the
   vehicle level stayed at 163, ticks and pictures the same). Off with HALO_XENON_RENDER_SIZE, whose stretch does not know the remembered constants. */
static int setting_defer(void)
{
	const char *setting = getenv("HALO_XENON_DEFER_DRAWS"), *size = getenv("HALO_XENON_RENDER_SIZE");

	return !(setting && setting[0] == '0') && !(size && size[0]);
}

static int setting_two_buffers(void)
{
	const char *setting = getenv("HALO_XENON_TWO_BUFFERS");

	return setting_defer() && !(setting && setting[0] == '0');
}

/* The screen as libxenon's Xe_Init took it (2026-12-05, crashhunt): its address, pitch, width and
   height come from one read each of the display's registers 0x6110, 0x6120, 0x6134 and 0x6138
   (libxenon xe.c, Xe_Init), and reads of the display's registers come back wrong at times
   (display_read above; a crash report once read 0x6110 as 0xffffffff). With a wrong pitch or height every frame's copy to the screen, cleared to
   opaque black, would land in rows across memory, and a wrong address sends it anywhere; that is a
   guess for the start crashes of 2026-12-05 that left 0xFF000000 in heap blocks and thread stacks.
   So the four values are said over the network every start, read again through display_read, and
   insane ones are replaced (the read-again value if that one is sane, else libxenon's own screen:
   FB_BASE 0x1E000000, xenos.c), loudly. Sane: an address below 512 MB on a 4 KB boundary, a width
   of 320 to 1920, a height of 240 to 1080, a pitch of 4 bytes a pixel or more, at most 8192, on a
   256-byte boundary. screen_setup sizes the second screen buffer from these values. */
static int screen_values_sane(uint32_t address, uint32_t pitch, uint32_t width, uint32_t height)
{
	return address < 0x20000000u && !(address & 0xFFFu) && width >= 320 && width <= 1920 && height >= 240 &&
		height <= 1080 && pitch >= width * 4 && pitch <= 8192 && !(pitch & 255u);
}

static void screen_values_check(struct XenosSurface *surface)
{
	uint32_t address = (uint32_t)surface->ptr, pitch = (uint32_t)surface->wpitch;
	uint32_t width = (uint32_t)surface->width, height = (uint32_t)surface->height;
	uint32_t again_address = display_read(0x6110 / 4), again_pitch = display_read(0x6120 / 4) * 4;
	uint32_t again_width = display_read(0x6134 / 4), again_height = display_read(0x6138 / 4);

	printf("error: xgpu: the screen as libxenon read it: address %08x, pitch %u bytes, %ux%u; read again: %08x, %u, %ux%u\n",
		(unsigned int)address, (unsigned int)pitch, (unsigned int)width, (unsigned int)height, (unsigned int)again_address,
		(unsigned int)again_pitch, (unsigned int)again_width, (unsigned int)again_height);
	if (screen_values_sane(address, pitch, width, height))
		return;
	if (screen_values_sane(again_address, again_pitch, again_width, again_height))
	{
		address = again_address;
		pitch = again_pitch;
		width = again_width;
		height = again_height;
	}
	else
	{
		address = 0x1E000000u;
		pitch = 1280 * 4;
		width = 1280;
		height = 720;
	}
	printf("error: xgpu: SCREEN VALUES WRONG: libxenon read address %08x, pitch %u, %ux%u; using %08x, %u, %ux%u\n",
		(unsigned int)surface->ptr, (unsigned int)surface->wpitch, (unsigned int)surface->width, (unsigned int)surface->height,
		(unsigned int)address, (unsigned int)pitch, (unsigned int)width, (unsigned int)height);
	surface->ptr = address;
	surface->base = (void *)(long)address;
	surface->wpitch = (int)pitch;
	surface->width = (int)width;
	surface->height = (int)height;
	xe->default_fb.ptr = address;
	xe->default_fb.base = (void *)(long)address;
	xe->default_fb.wpitch = (int)pitch;
	xe->default_fb.width = (int)width;
	xe->default_fb.height = (int)height;
}

#include "chip_xsdk.inl"

static int start(void)
{
	struct XenosSurface *framebuffer;

	/* (HALO_XENON_SHADER_FILE, for comparing two shader files: another file of the same kind, fingerprints and all) */
	if (!read_pack(getenv("HALO_XENON_SHADER_FILE") ? getenv("HALO_XENON_SHADER_FILE") : "./halo_shaders.bin"))
		return 0;
	if (!plain)
	{
		printf("xgpu: the shader file has no plain pixel shader\n");
		return 0;
	}
	loading_shaders_add();
	if (!chip_start())
		return 0;
	tell_delay_start();
	framebuffer = Xe_GetFramebufferSurface(xe);
	if (!framebuffer)
		return 0;
	screen_values_check(framebuffer);
	Xe_SetRenderTarget(xe, framebuffer);
	if (!load(plain))
	{
		printf("xgpu: the plain pixel shader did not load\n");
		return 0;
	}
	{
		const char *setting = getenv("HALO_XENON_FRAME_VERTEX_MB");

		if (setting && atoi(setting) >= 1 && atoi(setting) <= 24)
			vertex_bytes = (unsigned int)atoi(setting) * 1024u * 1024u;
		setting = getenv("HALO_XENON_FRAME_INDEX_K");
		if (setting && atoi(setting) >= 64 && atoi(setting) <= 4096)
			index_count = (unsigned int)atoi(setting) * 1024u;
		printf("xgpu: frame buffers %u KB of vertices and %u indices, two of each; full: %s\n", vertex_bytes >> 10,
			index_count, frame_wrap_on() ? "the draws so far are drawn and the buffer used again" : "draws dropped");
	}
	/* (direct draws, xgpu_direct.inl: two rings in place of the frame's four buffers) */
	if (direct_on)
	{
		if (!direct_setup())
		{
			printf("xgpu: no memory for the drawing's rings\n");
			return 0;
		}
	}
	else
	{
		unsigned int one;

		vertices = Xe_CreateVertexBuffer(xe, VERTEX_BYTES);
		indices = Xe_CreateIndexBuffer(xe, INDEX_COUNT * 2, XE_FMT_INDEX16);
		for (one = 0; one < 2; one++)
		{
			deferred_sets[one] = calloc(DEFERRED_DRAWS, sizeof(**deferred_sets));
			deferred_constant_sets[one] = calloc(DEFERRED_CONSTANTS, sizeof(**deferred_constant_sets));
			if (!deferred_sets[one] || !deferred_constant_sets[one])
				return 0;
		}
		deferred = deferred_sets[0], deferred_constants = deferred_constant_sets[0];
	}
	{
		const char *setting = getenv("HALO_XENON_KEPT_MB");

		if (setting && atoi(setting) >= 4 && atoi(setting) <= 96)
			kept_bytes = (unsigned int)atoi(setting) * 1024u * 1024u;
		printf("xgpu: the kept vertices' room may take %u MB (HALO_XENON_KEPT_MB), %u MB at a time, for as long as a level lasts\n", kept_bytes >> 20, KEPT_PIECE_BYTES >> 20);
	}
	if (!hud_formats_read)
		hud_formats_get();
	if (!direct_on && (!vertices || !indices))
		return 0;
	/* (see two_buffers, by gpu_finish_frame; direct draws need no second set: a frame is waited for as with one) */
	if (direct_on)
		two_buffers = 1;
	else
	{
		if (setting_two_buffers())
		{
			vertices_other = Xe_CreateVertexBuffer(xe, VERTEX_BYTES);
			indices_other = Xe_CreateIndexBuffer(xe, INDEX_COUNT * 2, XE_FMT_INDEX16);
			two_buffers = vertices_other && indices_other;
			if (two_buffers && getenv("HALO_XENON_EMIT_THREAD") && atoi(getenv("HALO_XENON_EMIT_THREAD")) >= 1 &&
				atoi(getenv("HALO_XENON_EMIT_THREAD")) <= 5)
			{
				emit_thread = 1;
				printf("xgpu: a frame's draws are handed to the GPU from hardware thread %d's waits (HALO_XENON_EMIT_THREAD)\n",
					atoi(getenv("HALO_XENON_EMIT_THREAD")));
			}
			printf("xgpu: %s\n", two_buffers ? "two sets of frame buffers: the GPU is waited for only at a frame's end (HALO_XENON_TWO_BUFFERS=1)" :
				"no memory for a second set of frame buffers");
		}
	}
	sys_gpu_start(xe);   /* (the system layer's shaders, font and vertex buffers: system_draw) */
	/* (2026-12-04, speed12) The shader unit's register split, SQ_GPR_MANAGEMENT: bit 0 dynamic, bits 4-10
	   the pixel shaders' share, bits 12-18 the vertex shaders' (Linux a2xx.xml). libxenon's start-up
	   (xe.c, Xe_pGInit9, called by edram_init) leaves 0x00070100: 16 for pixel shaders, 112 for vertex
	   shaders (read back on the console). With 16, the game's pixel shaders wait on
	   their texture fetches: the fill bench timed them
	   1.5 to 4.3 times faster with the kernel's 0x00040400 (64 and 64), and d20's GPU time a frame fell
	   from 24.3 to 16.7 ms. On by default since 2026-12-04 (the checks on 11 clips and d40); HALO_XENON_GPR_SPLIT=0 keeps libxenon's split.
	   A shader needing more registers than its
	   share wedges the GPU. In the fill bench (section_edges) 0x00010700 froze the
	   console, and 0x00020600 and 0x00030500 left parts of some pictures undrawn or wrong; only the
	   kernel's own 0x00040400 drew every bench picture as libxenon's split does,
	   but for one shader: b992a59c, whose cube-map fetch takes its coordinates from another fetch,
	   read another mip level along triangle edges (57,000 of 921,600 pixels) under it, the d20
	   difference. So only 0x00040400 is taken;
	   anything else is refused and said. Written once here, before anything is drawn, with
	   libxenon's whole start-up sequence around it (below). The edge difference itself is xost's
	   FetchValidOnly on a fetch that feeds another fetch; the shader file has it cleared. */
	{
		const char *setting = getenv("HALO_XENON_GPR_SPLIT");
		unsigned long split = setting ? strtoul(setting, NULL, 0) : 0x00040400ul;
		unsigned long pixel = (split >> 4) & 0x7F, vertex = (split >> 12) & 0x7F;

		if (!split)
			printf("xgpu: shader register split: libxenon's 0x00070100 (HALO_XENON_GPR_SPLIT=0)\n");
		else if (split != 0x00040400ul)
			printf("xgpu: HALO_XENON_GPR_SPLIT=0x%08lx refused (vertex share %lu, pixel share %lu: only 0x00040400 is taken); "
				"libxenon's 0x00070100 stays\n", split, vertex, pixel);
		else if (split)
		{
			extern void Xe_pGInit0(struct XenosDevice *xe);
			extern void Xe_pGInit1(struct XenosDevice *xe, int arg);
			extern void Xe_pGInit2(struct XenosDevice *xe);
			extern void Xe_pGInit8(struct XenosDevice *xe);

			/* (libxenon's start-up sequence, xe.c Xe_pGInit9: its harmless state (colour writes off, a 16x16
			   clip), register 0x57e 0x00010019, the split (a wait for idle, the value 8 times with bit 0, then
			   once plainly), 24 point draws, 0x57e 0x0001001a, the clip back; then every state again. The
			   split alone left the bench's first picture after it wrong in up to 916,687 pixels; with the
			   whole sequence the first picture was right) */
			Xe_pBlockUntilIdle(xe);
			Xe_pGInit0(xe);
			rput32(0x0000057e);
			rput32(0x00010019);
			Xe_pGInit1(xe, (int)split);
			Xe_pGInit2(xe);
			rput32(0x0000057e);
			rput32(0x0001001a);
			Xe_pGInit8(xe);
			Xe_pBlockUntilIdle(xe);
			Xe_InvalidateState(xe);
			printf("xgpu: shader register split 0x%08lx: vertex %lu, pixel %lu (HALO_XENON_GPR_SPLIT; libxenon's is 0x00070100)\n",
				split, vertex, pixel);
		}
	}
	/* the game's depth runs from 1 (near) to 0 (far): see xenon_gpu_present */
	xe->clear_stencil_z = 0x00000000;
	screen = framebuffer;
	if (direct_on)
	{
		if (getenv("HALO_XENON_RENDER_SIZE") && getenv("HALO_XENON_RENDER_SIZE")[0])
			printf("xgpu: HALO_XENON_RENDER_SIZE is not used with direct draws (docs/direct-draws-build.md)\n");
		hiz_prepare();   /* (before the first frame: the recorder asks whether the coarse depth test is on) */
	}
	else
		small_start();
	overlay_start();
	/* A picture until the game's first frame (2026-12-01; a player: "a scary static screen every
	   time a test turns on").
	   The text screen is switched off just below, and what the GPU then shows is whatever its
	   memory held, read in the GPU's own layout: noise. So it is made black. (The picture of
	   ours that stood here until the game drew is gone: "we said no splash screen",
	   2026-12-19, and "remove them from test runs too", 2026-12-21.)
	   Twice: libxenon's resolve copies the GPU's own memory to the screen and clears it only after, and that memory holds
	   noise until something has been drawn over all of it, as the picture was. (A test run's start showed the noise for
	   0.1 s: halo_dd24, filmed 2026-12-21.) So the first goes into the second buffer, which nobody sees. Not libxenon's
	   Xe_Clear, which is a resolve as well: it copied into the buffer shown, over the launcher's ring, one black picture in
	   the middle of it (halo_dd31, filmed the same day) */
	Xe_SetClearColor(xe, 0xFF000000u);
	{
		struct XenosSurface unseen = *framebuffer;

		unseen.ptr = SCREEN_SECOND;
		unseen.base = (void *)(long)SCREEN_SECOND;
		Xe_ResolveInto(xe, &unseen, XE_SOURCE_COLOR, XE_CLEAR_COLOR | XE_CLEAR_DS);
	}
	/* (2026-12-16) Started from the launcher's Play with its ring on the screen: the first resolve goes to the second
	   buffer, unseen (xgpu_ring.inl) */
	if (ring_start())
	{
		screen_setup();
		ring_start_done();
		Xe_Resolve(xe);
		Xe_Sync(xe);
	}
	else
	{
		Xe_Resolve(xe);
		Xe_Sync(xe);
		/* (the black stays in libxenon's buffer, shown; frames go to the other first) */
		screen_setup();
	}
	marks_start();
	counters_start();
	printf("xgpu: drawing at %dx%d\n", framebuffer->width, framebuffer->height);
	return 1;
}

int xenon_gpu_ready(void)
{
	if (state == 0)
		state = start() ? 1 : -1;
	return state > 0;
}

/* ---- the jobs' files: part of this file, not compiled on their own ---- */
#include "xgpu_stall.inl"            /* (the log's lines when the GPU stands still) */
/* a draw's filter at a stage, and the levels' bias in the same byte, for word 4 of the texture's description (bits 12 to 21: signed, in 1/32 levels) */
#define STAGE_SMOOTH(draw, stage) ((draw)->filter[stage] & 1u)

static inline uint32_t stage_level_bias(const struct xenon_gpu_draw *draw, unsigned int stage)
{
	return ((uint32_t)((int)(signed char)draw->filter[stage] >> 1) & 0x3FFu) << 12;
}

#include "xgpu_direct.inl"           /* (draws written straight as commands; its calls are used by the files below) */
#include "xgpu_pass_times.inl"
#include "xgpu_buffers.inl"
#include "xgpu_shaders.inl"
#include "xgpu_own_vertices.inl"
#include "xgpu_textures.inl"
#include "xgpu_state.inl"
#include "xgpu_targets.inl"
#include "xgpu_smooth.inl"            /* (EDGE SMOOTHING: the 3D picture's edges, before the HUD) */
#include "xgpu_visibility.inl"
#include "xgpu_draw.inl"
#include "xgpu_deferred.inl"
#include "xgpu_hiz.inl"
#include "xbox360/guide/over_xsdk.inl"             /* (inside the Xbox's own system: its Guide over our pictures) */
#include "xgpu_display.inl"
#include "xgpu_flip.inl"
#include "xgpu_present.inl"
#include "xgpu_overlay.inl"
#include "xgpu_system.inl"
#include "xgpu_marks.inl"
#include "xgpu_probe.inl"
#include "xgpu_ring.inl"
