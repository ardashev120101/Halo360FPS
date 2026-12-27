/*
XENON_STANDS.H

Halo 360 FPS (2026-12-23): where every thread stands when the game does.

Whoever waits goes round in one of a few small functions: a nap (xenon_thread_nap), a turn given away (spin, xenon_thread_yield), a word
slept on (xenon_wait_word), the chip's and the screen's wait (xbox360/graphics, wait_turn). Each notes who called it, on which
stack, and since when: some dozen instructions beside a nap of hundreds. When no picture has come for five seconds, the sound's thread,
which runs whatever the game does, writes a line for every thread: it sleeps, it waits or it works, for how long, and the calls it is
inside of.

Why: until then a game that stood still said so only if it stood in a block of the scheduler, and showed what lay on that thread's stack,
old calls among it (halo_dd102a to dd104a: two hours). And its first thread did not look at the network in a nap: nothing of it reached
the Mac, and the console had to be switched off. After such a line it does look (xenon_stands_told).
*/
#ifndef XENON_STANDS_H
#define XENON_STANDS_H

/* (from those functions) the calling thread waits. place: where it was called from; frame: the stack of the function that called */
void xenon_stand(const void *place, const void *frame);
/* it sleeps until a word changes, which may be long; it has woken */
void xenon_stand_sleeps(const void *place, const void *frame);
void xenon_stand_woke(void);

/* the two from inside a function that is called to wait */
#define XENON_STAND_PLACE __builtin_return_address(0)
#define XENON_STAND_FRAME (*(const void *const *)__builtin_frame_address(0))

/* (the game's thread) a picture is recorded */
void xenon_stands_picture(void);

/* (a thread that runs whatever the game does, as often as it likes) looks whether pictures still come */
void xenon_stands_watch(void);

/* the game stands still and the log says so, until the next picture */
extern volatile int xenon_stands_told;

#endif
