/* Halo 360 FPS: Halo's own loading screen in the place of the launcher's ring while the game starts (xenon_loading_start.c). */
#ifndef HALO_XENON_LOADING_START_H
#define HALO_XENON_LOADING_START_H

/* Once the drive can be read, with the ring turning (xenon_ring_before_game): the ring dims and the loading screen has its
place until the game draws. Without its picture on the drive, or the memory for it, the ring stays. */
void xenon_loading_start(void);
/* the ring's hardware thread is done with the screen: the memory back */
void xenon_loading_start_over(void);
/* how it went, one line in the log, once, when it is over (the status line's thread) */
void xenon_loading_start_say(void);

#endif
