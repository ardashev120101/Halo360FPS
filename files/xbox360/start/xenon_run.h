/* Halo 360 FPS: what goes on round the game on the Xbox 360, whichever back lies under it (xenon_run.c). A back's `main` calls these, in this order. */
#ifndef HALO_XENON_RUN_H
#define HALO_XENON_RUN_H

/* once Halo's folder is the current one: the settings built in, then, in our builds, those of ./xenon.txt */
void xenon_run_settings(void);
/* once all else is ready: the waits' hook, the threads that wait before the game has any, a test's own work */
void xenon_run_prepare(void);
/* the game; returns what it returned, which it does not in play */
int xenon_run_game(void);

/* what `exit` is in this program: the link leads every call of it here (--wrap=exit). Does not return */
void __wrap_exit(int code);

/* the game's loop and every wait of the first thread: the network, the controllers. At most every two milliseconds */
void xenon_poll(void);

#endif
