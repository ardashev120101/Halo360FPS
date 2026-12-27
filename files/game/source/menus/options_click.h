/*
OPTIONS_CLICK.H

Halo 360 FPS: the click with which SOUND SETUP answers a change, as loud as the
volume that has just been set. In a pause of the campaign the game's sound
manager stands still, as in the original, and the menus are silent; but a
volume is set by ear. So this one sound, the menus' own, goes past it.
*/
#ifndef HALO_OPTIONS_CLICK_H
#define HALO_OPTIONS_CLICK_H

/* a click at a volume of 0 to 1, the master volume not counted: it comes on
top of every sound */
void options_click(real volume);
/* once a picture: a click whose sound is still on its way from the drive */
void options_click_frame(void);

#endif
