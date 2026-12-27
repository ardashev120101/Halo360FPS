/*
DRAW_HAND_OVER.H

Halo 360 FPS, coarse split piece 5: what the game's thread writes outside the
game state in a step or a frame and the drawing reads, handed over before each
frame's drawing job (main.c, main_draw_hand_over). Each function is its owner
file's: it copies the few values the drawing asks for, and the owner's getter
answers the drawing's side (halo_draw_side) from the copy. With the drawing's
side off they do nothing and the getters answer as before.
*/
#ifndef __DRAW_HAND_OVER_H
#define __DRAW_HAND_OVER_H

void observer_hand_over(void);                /* observer.c: each player's camera */
void scripted_camera_hand_over(void);         /* camera_scripting.c: whose eyes the script's camera is */
void antennas_hand_over(void);                /* antenna.c: the last two ticks' chains */
void particles_hand_over(void);               /* particles.c: the last update's length */
void lights_hand_over(void);                  /* object_lights.c: the count of changes to the clusters' lists */
void object_bounds_cache_hand_over(void);     /* object_bounds_cache.c: the spheres written since the last time */
void pal_tags_hand_over(void);                /* pal_tags.c: how far into a frame each first-person animation is */

/* all of them, on the game's thread, while no drawing job runs */
void draw_hand_over_statics(void);

#endif
