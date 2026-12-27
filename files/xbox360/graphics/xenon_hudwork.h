/*
XENON_HUDWORK.H

Halo 360 FPS, the Xbox 360 build (2026-12-14): a thread that makes the HUD's pictures nobody knew ahead
(xenon_hudpics.h), so that no frame waits for them; and unpacks the menu's large ones, which are known ahead (2026-12-24).

Who does what. The drawing layer's thread ("layer") asks and takes; the thread here ("maker", on the loader's
hardware thread, giving it a turn every few rows) makes; the game's thread starts the maker when something has been
asked for. The maker ends when nothing is left. A job is in one of eight slots, and its state says whose it is:

  FREE -> ASKED    the layer, after filling the job in (release)
  ASKED -> MAKING  the maker (compare-and-swap)
  ASKED -> FREE    the layer, dropping it (compare-and-swap: only one of the two gets it)
  MAKING -> DONE   the maker, after writing the result (release)
  DONE -> FREE     the layer, taking or dropping the result

A job holds its own copy of the sheet's pixels, or the number of a PNG in the program: the maker never reads the
game's memory. Nobody waits for anybody here.

Normal order:
  1. layer: a draw uses an unknown sheet; pixels copied; slot ASKED; the game's own picture is drawn.
  2. game:  at its next frame's end sees something asked for and no maker: starts one.
  3. maker: ASKED -> MAKING, makes it (0.2 s or more), writes it in the form the GPU keeps such a picture in (a quarter
     or an eighth of the bytes), DONE; nothing left: ends.
  4. layer: at a frame's end sees DONE, gives it to the GPU, slot FREE, xenon_hudpics_changes counts up.
  5. layer: the next draw of the sheet asks again and gets the finished picture.
Bad orders:
  a. The bitmap leaves the texture cache, or moves, during 2 to 4: the job has its own copy. When the bitmap is drawn
     again, wherever it is, its content finds the same job or the finished picture.
  b. Another map is loaded. ASKED: the layer takes it back (ASKED -> FREE). MAKING: it is marked dropped; the maker
     finishes it, and the layer frees the result when it sees DONE. The slot is not used again before that.
  c. Two pictures at once: two slots, made one after the other, given to the GPU in different frames. The same
     picture asked for by two draws: the second finds it coming (xenon_hudpics.c looks by content first).
  d. The maker ends while the layer asks: it looked at every slot before "running" went back to 0, the layer's new
     job may be missed; the game's thread sees it at the next frame's end and starts a maker again. Never two
     makers: only the game's thread starts them, and only when the last one has said it is over.
  e. No slot free: nothing is asked; the sheet stays the game's own and is asked for again at a later change.
  f. The game quits: the maker stops at its next turn (xenon_threads_stopping), frees what it has and says DONE
     with no result. If the maker never runs again, the pictures stay the game's own; no one else is held up.
  g. The thread cannot be started, or memory runs out: the picture stays the game's own.

The main menu's large pictures (PACKED: finished already, only to be unpacked) have no picture of the game's to be shown
meanwhile that anybody should see. The layer asks for them one at a time as the menu's map begins (xenon_hudpics.c ahead_ask),
the next at the end of the frame that handed the one before to the GPU. The bad orders of theirs:
  h. One is drawn while it is ASKED or MAKING: the draw takes it back (b.) and unpacks it itself; the others go on.
  i. One is drawn while it is DONE: it is handed over there, not at the frame's end.
  j. A level is begun: what is asked for is taken back (b.), nothing more is asked for.
  k. No memory: nothing is shown for it; the draw that wants it tries once more itself.
*/
#ifndef XENON_HUDWORK_H
#define XENON_HUDWORK_H

enum { XENON_HUDWORK_SHEET, XENON_HUDWORK_REDRAW, XENON_HUDWORK_BUTTON, XENON_HUDWORK_PACKED };

/* how a picture is kept on the GPU (xbox360/graphics/xgpu.h, the same there): its format and which channel goes where
(format 0: 32-bit ARGB words), a block's texels across and its bytes, the encoder's own number */
struct xenon_gpu_hud_form { unsigned int format, swizzle, block_texels, block_bytes, encoder; };

struct xenon_hudwork
{
	int what;
	long asset;              /* a redraw or button: its PNG (hud_hires_embedded) */
	long kind;               /* a sheet: hud_hires_upscale_at's */
	int meters;              /* a redraw whose red the shader reads exactly */
	unsigned long bitmap_width, bitmap_height;
	unsigned long *pixels;   /* a sheet's largest level, 32-bit ARGB, malloc'd: the job's once asked for */
	const void *packed;      /* one known ahead, packed with zlib (it is in the program); its form, size, levels and bytes, below, are the asker's then */
	unsigned long packed_bytes;
	/* the result: the levels kept, one after another, in the form the GPU takes them in, malloc'd: the taker's; NULL: could not be made */
	void *made;
	struct xenon_gpu_hud_form form;
	unsigned long width, height;
	unsigned int levels;
	unsigned long bytes;
};

/* the layer: the slot it is in, or -1 (none free; the pixels stay the caller's) */
int xenon_hudwork_ask(const struct xenon_hudwork *job);
/* the layer: 1 and the result if it is done (the slot is free again), else 0 */
int xenon_hudwork_take(int slot, struct xenon_hudwork *done);
/* the layer: nobody wants it any more */
void xenon_hudwork_drop(int slot);
/* the game's thread, once a frame */
void xenon_hudwork_start(void);

/* the bytes of one level of a picture kept so */
unsigned long xenon_hud_level_bytes(const struct xenon_gpu_hud_form *form, unsigned long width, unsigned long height, unsigned int level);

/* a picture of 32-bit ARGB words and each level below it (xenon_hudwork.c) */
unsigned int xenon_mip_chain(unsigned long *argb, unsigned long width, unsigned long height, unsigned long *levels[13]);

#endif
