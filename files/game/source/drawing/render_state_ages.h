/*
RENDER_STATE_AGES.H

Halo 360 FPS (2026-12-21): which object's kept light goes when every place for one is taken (render/render_objects.c).

The original looks through all of them for the one not drawn for the longest time, for every object that comes into view. There
are 1,024 here (256 on the Xbox), each in cache lines of its own, and they fill up for good in the first minutes of a level: a
hundred new objects in one picture then cost 9.7 ms (Assault on the Control Room, tick 15943).

The same choice from one look a picture: when each was last drawn, side by side, copied at the first need and kept right for
as long as one thread goes through the objects (render_objects_prepare). The oldest is the one with the greatest age, the first
of several, and a scene number that lies ahead (a game loaded) counts as RENDER_STATE_AGE_AHEAD, as in the original.
*/

#ifndef __RENDER_STATE_AGES_H
#define __RENDER_STATE_AGES_H
#pragma once

#define RENDER_STATE_AGE_AHEAD 1000        /* (render_objects.c, MAXIMUM_OBJECT_RENDER_STATE_AGE) */
#define RENDER_STATE_AGES_MOST 1024

struct render_state_ages
{
	int going;                             /* one thread is at it, from _begin to _end */
	long count;                            /* 0: not copied yet */
	long drawn[RENDER_STATE_AGES_MOST];    /* the scene each was last drawn in, by the state's place */
};

static __inline void render_state_ages_begin(struct render_state_ages *ages)
{
	ages->going = 1;
	ages->count = 0;
}

static __inline void render_state_ages_end(struct render_state_ages *ages)
{
	ages->going = 0;
	ages->count = 0;
}

/* a state was drawn in this scene (before the copy is made it need not be told) */
static __inline void render_state_ages_drawn(struct render_state_ages *ages, long place, long scene)
{
	if (ages->count)
		ages->drawn[place] = scene;
}

static __inline long render_state_ages_oldest(struct render_state_ages const *ages, long scene)
{
	long place, oldest = 0, oldest_age = -1;

	for (place = 0; place < ages->count; place++)
	{
		long age = scene - ages->drawn[place];

		if (age < 0)
			age = RENDER_STATE_AGE_AHEAD;
		if (age > oldest_age)
		{
			oldest_age = age;
			oldest = place;
		}
	}
	return oldest;
}

#endif /* __RENDER_STATE_AGES_H */
