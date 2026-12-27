/*
OBJECTS_REJOIN.H

Halo 360 FPS (2026-12-21): the objects joining the part of the level that is entered (source/objects/objects.c,
objects_reconnect_to_structure_bsp): each one's place in the new part's tree is found from that tree and the object alone, so
all are found at once by the scheduler's threads, before the game's thread joins them one after another as before.
Include after objects/objects.h.
*/
#ifndef __OBJECTS_REJOIN_H
#define __OBJECTS_REJOIN_H

struct object_rejoin
{
	long object_index;
	struct location location;
};

/* room for `count` of them, used again at the next change (never NULL: the game's objects are 2,048 at the most) */
struct object_rejoin *objects_rejoin_room(
	long count);

/* object_rejoin_locate for each; the game's thread, with no graph of the scheduler's open */
void objects_rejoin_locate_all(
	struct object_rejoin *rejoins,
	long count);

/* (objects.c) one's place found */
void object_rejoin_locate(
	struct object_rejoin *rejoin);

#endif
