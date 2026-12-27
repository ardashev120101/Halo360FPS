/*
OBJECT_LINES.H

Halo 360 FPS (2026-12-22): walks over all of the game's objects. The table of objects is small and lies in
one piece; what a walk wants to know of an object (where it is, what it hangs on) lies in the object itself, on two cache lines of its
own that nobody has read lately, and the console's processor waits 610 cycles for each. A walk that asks for the next ones' lines while
it is at one finds them there. Nothing else changes: the same objects in the same order. Elsewhere than on the console it is nothing.
*/

#ifndef __OBJECT_LINES_H__
#define __OBJECT_LINES_H__
#pragma once

#include "objects/objects.h"
#include "fast_copy.h"

/* the memory brings eight lines at a time for the whole chip: four objects ahead, two lines each */
#define OBJECTS_AHEAD 4

/* a walk is at the object of this header; end: the table's end */
static __inline__ void objects_ask_ahead(struct object_header_datum const *header, struct object_header_datum const *end)
{
#ifdef HALO_XENON
	struct object_header_datum const *const next = header + OBJECTS_AHEAD, *const table = header + 6 * OBJECTS_AHEAD;

	/* (the table's own line, some twenty objects on: "next" is read from it) */
	if (table < end)
		FAST_ASK(table);
	if (next < end && next->identifier && next->datum)
	{
		FAST_ASK(&next->datum->object.position);
		FAST_ASK(&next->datum->object.parent_object_index);
	}
#else
	(void)header, (void)end;
#endif
}

#endif // __OBJECT_LINES_H__
