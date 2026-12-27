/*
XENON_START_TIMES.H

Halo 360 FPS (2026-12-23): how long each step of the program's own start takes, from its first line to the game's, told in one
line ("halo: the start: ..."). The log's clock begins only with the game's first picture, so what came before it showed in films of the
screen alone: ten seconds of waiting for a network that is not in the build (until halo_dd93), six for an address (until halo_dd94).
*/
#ifndef XENON_START_TIMES_H
#define XENON_START_TIMES_H

/* `name` is done now: the time since the step before is its own. The first call begins the clock. The first thread's only */
void xenon_start_step(const char *name);
void xenon_start_told(void);

#endif
