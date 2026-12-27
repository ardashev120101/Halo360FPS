/*
OBJECTS_FORGET.H

Halo 360 FPS (2026-12-21): which objects' numbers other objects hold, while many are deleted one after another.

Each object that goes is looked for in every unit and projectile (source/objects/objects.c, objects_fix_for_deleted_object):
30 us, most of it waiting for memory, and 10 ms of the step in which a level's part changes, which deletes the 340 pieces of
the old part's scenery that nothing holds (d20, halo_dd41). So from the second one in a row on, the numbers the units and
projectiles hold are noted once, a bit each, and an object whose bit is not set is not looked for.

What may be left out: the look changes a unit or projectile only where it holds the object, except that a unit with no weapon
in hand is told its next one, which the first look of the row has done for all of them. Deleting an object gives no other one
a number to hold; whatever else may (an object's own update) ends the row (objects_forget_changed).
HALO_XENON_FORGET_CHECK=1 looks for every object left out, and says when one was held after all.
*/
#ifndef __OBJECTS_FORGET_H
#define __OBJECTS_FORGET_H

/* round the loop that deletes the step's objects (objects_update); something else than a deletion happened in it */
void objects_forget_begin(void);
void objects_forget_changed(void);
void objects_forget_end(void);

/* objects_fix_for_deleted_object asks: whether the object is to be looked for. Yes, always, outside the loop */
int objects_forget_look_for(long deleted_object_index);

/* a number a unit or projectile holds (unit_note_held_objects, projectile_note_held_objects) */
void objects_forget_note(long object_index);

#endif
