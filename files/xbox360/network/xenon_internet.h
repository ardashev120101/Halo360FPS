/* XENON_INTERNET.H: the play over the internet on the console, as a guest (xenon_internet.c). Halo 360 FPS */
#ifndef __XENON_INTERNET_H
#define __XENON_INTERNET_H

/* on or off, from this moment. Off, as at the start: nothing goes to an address outside the home network, and the tunnel has no turn */
void xenon_internet_set(int on);
int xenon_internet_is_on(void);

/* whenever the game's thread looks at the network (xenon_poll): the date is asked for, the tunnel has its turn */
void xenon_internet_turn(void);

#endif
