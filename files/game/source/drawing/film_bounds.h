/*
FILM_BOUNDS.H

Halo 360 FPS (2026-12-25): what lies under a film's black bars is not worked out where nobody can tell.

A film's bars are laid over the finished picture, an eighth of its height above and below: a quarter of all pixels, worked out for
nothing. The level and its objects are still drawn there, for they leave the depth that the lamps' flares are tested against. But
what is only laid over the picture leaves colours alone, and those the bars cover: the see-through things (smoke, glow, glass), the
fog's layers, the flares themselves. They are kept to the rows between the bars. In Two Betrayals' last film one cloud takes 8.1 of
the graphics chip's 17.5 ms, where a picture has 16.7.

Not while something reads the picture and moves what it has read: a film's own screen effect (a blur), or a cloaked soldier (the
see-through things are then drawn by one thread in their place, which does not ask here). Nor for a mirror's picture, or more than one
window. The console's drawing only, like light_bounds.h.
*/
#ifndef __FILM_BOUNDS_H
#define __FILM_BOUNDS_H

/* the game's thread, once in a window, before what is kept to the rows is handed out or drawn: whether there are bars, and which rows
they leave */
void film_bounds_window(void);
/* any thread: the draws of this thread from here on, and up to here */
void film_bounds_begin(void);
void film_bounds_end(void);
/* the same for the fog's layers. They lay the picture's depth anew where there is water, and the glow of a sun asks for it after them, in a square
round the sun that may reach under a bar: with a sun in view they are drawn whole */
void film_bounds_begin_fog(void);

#endif
