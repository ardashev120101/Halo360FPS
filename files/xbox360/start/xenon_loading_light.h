/* Halo 360 FPS: Halo's own loading screen painted by the processor, for the game's start (xenon_loading_light.c). */
#ifndef HALO_XENON_LOADING_LIGHT_H
#define HALO_XENON_LOADING_LIGHT_H

#include <stdint.h>

#define LOADING_LIGHT_WIDE 320           /* the picture's size: maps/loading.tga */
#define LOADING_LIGHT_HIGH 240

/* Everything the light needs, asked for on the caller's thread: the picture (a grey a byte, from the top; copied) and the
screen's memory. 0, or -1: no memory, or a screen it cannot paint */
int loading_light_prepare(const unsigned char *greys, uint32_t *screen, int width, int height, int pitch);
/* The next picture is worked out and goes to the screen, from the top down: how far across the light is, 0 to 1 (dark at both
ends), and how much of the last picture stays under it (0.9 as the game has it) */
void loading_light_picture(float progress, float stays);
/* the memory back; nothing else may be running here any more */
void loading_light_free(void);

#endif
