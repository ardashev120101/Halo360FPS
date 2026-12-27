/*
NODE_MATRICES_STILL.H

Halo 360 FPS (scan fixes, 2026-12-15): object_update
skips object_compute_node_matrices for an object whose node matrices could
only come out as they are. node_matrices_still.c says how.
*/

#ifndef __NODE_MATRICES_STILL_H
#define __NODE_MATRICES_STILL_H

/* object_compute_node_matrices, as it ends, on the game's thread: its inputs */
void node_matrices_still_record(long object_index);
/* object_update: whether the object's last computation had these same inputs */
boolean node_matrices_still_unchanged(long object_index);
/* a game state loaded, a map begun: nothing is known */
void node_matrices_still_forget(void);

#endif
