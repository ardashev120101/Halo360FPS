/*
SOUND_WAITS.H

Halo 360 FPS (2026-12-22): sound_waits.c, whether every sound asked for is heard at once. Called by the sound manager alone
(sound_manager.c, prioritize_sounds), which one thread runs.
*/
#ifndef __SOUND_WAITS_H
#define __SOUND_WAITS_H

/* a sound has its voice and begins */
void sound_waits_begun(void);
/* its data had not been in memory and now is, so many milliseconds after it was missed */
void sound_waits_waited(long definition_index, unsigned long milliseconds);
/* it is not heard at all: its data did not come in time */
void sound_waits_left_out(long definition_index);
/* the line, every ten seconds in which sounds began (sound_frame) */
void sound_waits_line(void);

#endif
