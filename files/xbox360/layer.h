/*
LAYER.H

Halo 360 FPS: all that the game, and our own code for this console, may ask of what lies under them. Nothing above this page takes in a header of xsdk or of libxenon, and nothing asks for a name that is not here.

The page has more sheets, each a header of its own:
  - game/source/platform/system/posix.h      the network (posix_socket_*) and the names of files;
  - xbox360/graphics/xgpu.h                  the drawing (xenon_gpu_*);
  - libraries/xenon-controllers/src/pads.h   the controllers (pads_*);
  - the C library's own: files (open, read, stat, opendir ...) under "." for Halo's folder and "ram:/" for a small one in memory,
    malloc over xenon_heap_room, printf, whose lines go to the log.

It was written for two versions of the game: this one, which runs inside the Xbox's own system and starts from Aurora, and one on
libxenon, which has the console to itself and is not in here. What lies under a version is called its back here. Where a comment speaks of the
other back, or of libxenon's, it means that one; a few names stand here for it alone, and xenon_not_here.c answers them.
*/
#ifndef HALO_XENON_LAYER_H
#define HALO_XENON_LAYER_H

#include <stddef.h>
#include <stdint.h>

/* ---------- the start and the end

A back has `main`. It readies the console, mounts Halo's drive and makes its folder the current one, calls xenon_run_settings
once the drive can be read, and xenon_run_game when all is ready (xbox360/start/xenon_run.h). */

/* The back's own turn while the game's thread waits or begins a picture, at most every two milliseconds: the network, the log's lines,
the next program from the Mac. The first thread's alone */
void xenon_back_turn(void);
/* A little work for a thread that waits, by its hardware thread's number: the log's file, a question to the television */
void xenon_back_spare_work(unsigned int thread);
/* What the back keeps on a test's drive, the log and the play's record, is written out: the game has quit */
void xenon_back_logs_end(void);
/* The game has quit and said its last words: a back that has somewhere to go back to goes there and does not return. libxenon's does: the console waits for the next build */
void xenon_back_quit(int code);
/* Every ten seconds, in a test's build: the back's own lines for the log; and how the lines fare on their way to the Mac: sent, us for all, us at once
at most, characters waiting at most */
void xenon_back_status(void);
void xenon_back_log_numbers(unsigned int numbers[4]);
int xenon_screen_wants_work(void);
/* The television's shape, as the Xbox is set for it: 1 a wide one, 0 a 4:3 one (game/source/platform/graphics/d3d8_gl.c, screen_mode_choose, asks at every picture). libxenon's says 1 */
int xenon_television_wide(void);
/* What was on the screen before the game's first picture (a launcher's ring) is over: before somebody else draws there */
void xenon_ring_stop(void);
/* The console's own letters on the screen, when the game has none yet or no more: a page that stays. xenon_stopped.c */
void words_screen_say(unsigned int background, const char *head, const char *words, const char *small);
void words_screen_look(void);   /* (in every turn of the wait after it: another picture may have come over it) */
/* What such a page says otherwise in each version, whole sentences: no level file is there, and where they belong; what to do with one that is damaged; how one gets away from the page */
enum { XENON_WORDS_NO_LEVELS, XENON_WORDS_LEVEL_AGAIN, XENON_WORDS_OUT };
const char *xenon_back_words(int which);

/* ---------- the menu that is the console's own and not the game's

libxenon: our blade and power menu behind the Xbox button (the system layer). xsdk: the Xbox's Guide. While one is open the game
stops its clock and its sound (xenon_run.c, xenon_menu_frame) and hears no controller. */

extern volatile int xenon_menu_open;
extern volatile int xenon_menu_quit;       /* what was chosen there, not 0: xenon_back_menu_act does it, on the game's thread, between two pictures */
void xenon_back_menu_act(int action);      /* returns when the game goes on after all */

/* ---------- the processor

Six hardware threads. The game's own threads take turns on them (xenon_threads.c); a back gives them the bare hardware threads:
one task each, for as long as it likes. */

void xenon_thread_startup(void);                                    /* once, before the first of these */
int xenon_run_thread_task(int hardware, void *stack, void *task);   /* `task` on hardware thread 1 to 5, on the stack whose top is given; not 0: that one is still busy, ask again */
/* The processor stops the program at the next read or write of this address, on this hardware thread (a test's; NULL: no more). A back without it does nothing */
void data_breakpoint(void *address, int on_read, int on_write);
unsigned long data_breakpoint_left(void);                           /* what the program before this one left of it on this hardware thread, 0: nothing */

/* ---------- memory

Where the maps, the game's own memory and the pictures lie, and where the processor sees what the graphics chip reads: places.h, whose numbers are the back's. */

#include "places.h"

/* ---------- files

One thread at a time in a back whose file code wants that; the C library's calls take the lock by themselves. */

void xenon_files_enter(void);              /* for several calls in one go (game/source/platform/files/xbox_files.c, halo_read_file) */
void xenon_files_leave(void);
int xenon_files_data_drive(void);          /* which drive Halo's folder is on: 0 to 7 a USB drive, 8 the hard drive, -1 none was found */
int xenon_handover_home_hdd(void);         /* 1: Halo is installed on the hard drive and plays from there */
const char *xenon_files_trouble(void);     /* what the player has to be told of the drive, once for each new trouble, or NULL */
void xenon_files_trouble_told(void);
void xenon_files_megabytes(unsigned long *read, unsigned long *written);   /* since the start */

/* ---------- controllers

pads.h has them. The library asks for the bus, in case the drive's code is the same code. */

int xenon_files_bus_try_enter(void);       /* without waiting: 1 taken, 0 another thread has it */
void xenon_files_bus_leave(void);
extern volatile int xenon_files_holder;    /* what the one who has it is doing, for the log: a letter, 0 not known */
struct controller_data_s;
int xenon_system_pad(struct controller_data_s *state, int place);   /* a controller's state through the console's own menu (above): 1 and a state when there is a new one */

/* ---------- sound

48,000 pairs of 16-bit samples a second, handed over in pieces. */

void xenon_sound_init(void);
void xenon_sound_submit(void *samples, int bytes);
int xenon_sound_get_unplayed(void);        /* bytes that still wait */

/* ---------- the network, beside posix.h */

int sockets_card(unsigned char address[6]) __attribute__((weak));   /* 1 and the network card's own address */
unsigned int sockets_now(void);            /* milliseconds, the network's clock */
void sockets_internet(int on);             /* may addresses outside the home network be spoken to? 0, as at the start: no */
void sockets_turn(void (*turn)(void));     /* called with every look at the network */

/* ---------- only for tests and measurements

Those marked weak may be left out by a back: who calls them asks first. */

void xenon_system_first_tick(void);        /* the console's own menu may be opened by a test from here on */
const char *xenon_system_shot(void);       /* where this picture is to be kept for the menu's dimming check, or NULL */
/* a step of the game, a number to stand with its samples, a picture */
void xenon_profile_tick(long tick);
void xenon_profile_note(unsigned int which, uint32_t value);
void xenon_profile_frame(uint32_t frame, uint64_t begin, uint64_t end, const uint32_t *values);   /* a picture, from the drawing layer; the game puts its own times beside it */
/* and what the Xbox's own system would take from a hardware thread, imitated */
void xenon_thief_here(void) __attribute__((weak));
void xenon_thief_leaves(void) __attribute__((weak));
void memcount_report(unsigned long frame) __attribute__((weak));
/* does anybody write where nobody should: the memory above the screens and the first thread's stack (HALO_XENON_MEMORY_TOP) */
void xenon_memory_top_start(void) __attribute__((weak));
void xenon_memory_top_lines(void) __attribute__((weak));
/* the objects drawn from above, before the game draws for itself */
void xenon_radar_draw(const float *dots, int count, float min_x, float min_y, float max_x, float max_y, int tick);
/* a picture to the Mac */
int netshot_start(void) __attribute__((weak));
int netshot_send(const void *tiled, unsigned int width, unsigned int height, unsigned int pitch, uint32_t start, uint32_t tick, uint32_t frame,
	const char *level) __attribute__((weak));

#endif
