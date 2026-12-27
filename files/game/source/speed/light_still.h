/*
LIGHT_STILL.H

Halo 360 FPS (scan fixes, 2026-12-15): an object's
light that did not move is not taken off the map's clusters and put back
every tick (object_lights.c, light_move_on_map). light_still.c says how.
*/

#ifndef __LIGHT_STILL_H
#define __LIGHT_STILL_H

struct location;

/* a light connected to the clusters for this sphere and location (light_reconnect_to_map) */
void light_still_record(long light_index, real_point3d const *position, real radius, struct location const *location);
/* whether the light's last connection was for this same sphere and location, bit for bit */
boolean light_still_same(long light_index, real_point3d const *position, real radius, struct location const *location);
/* a light moved (TRUE) or kept where it was (FALSE), for the counts of HALO_XENON_SCAN_VERIFY */
void light_still_count(boolean kept);
/* a game state loaded, a map begun: nothing is known */
void light_still_forget(void);

#endif
