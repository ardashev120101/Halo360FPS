/*
SCREEN_NOTES.H

Halo 360 FPS (2026-12-22): what a picture shows that the console's performance overlay has to know to place itself (a player: 
"make the fps overlay "responsive"", xbox360/overlay/overlay_place.h). The code that draws each
thing notes it as it draws it; at the picture's end the notes go to the console's hand-off with it (xenon_d3d_direct.inl)
and begin anew. The game itself never looks at them.

They are of the view at the screen's lower left, where the overlay is: the only player's, or in a split screen the lower
left one's.

(No type of the game's in here: the console's hand-off, which has none, includes it too.)
*/
#ifndef __SCREEN_NOTES_H
#define __SCREEN_NOTES_H

struct render_screen_flash;

/* (the same, number for number, as struct og_screen of xbox360/overlay/overlay_place.h) */
struct screen_notes
{
	/* the motion sensor's circle: its middle, half its width and half its height, as shares of the screen. No width: none */
	float sensor_x, sensor_y, sensor_wide, sensor_high;
	float bars;     /* a film's black bars: 0 out, 1 all the way in */
	float title;    /* 1: a chapter title stands in the lower bar, or will in a moment */
	float black;    /* how black the whole picture is made, 0 to 1 */
	float light;    /* what a menu over the picture leaves of its light: 1 all, the pause menu a third */
	float page;     /* 1: a full page of menus: the main menu's, or the carnage report */
	float dead;     /* 1: nobody is alive in the view: its player is dead, or not in the game yet. He has no HUD, and so no sensor */
	float menus;    /* how far from the screen's left what is on the menus begins, a share of its width: they stand in the middle of a wide one */
};

/* the sensor is drawn: its circle's middle in the player's view (hud_calculate_point's), and its half width */
void screen_note_sensor(short x, short y, short half);
/* the view's HUD is drawn for a player without a body: dead, or not in the game yet */
void screen_note_dead(void);
/* the film's bars are so far in */
void screen_note_bars(float amount);
/* a chapter title of this many steps' age (below 0: its time is still to come) */
void screen_note_title(short time);
/* the colour laid over a player's view (a script's fade, a hit's flash) */
void screen_note_flash(struct render_screen_flash const *flash);
/* the menus' own fade to black before a level, over the whole screen */
void screen_note_fade(float share);
/* the picture is the loading screen, which counts as a black one */
void screen_note_loading(void);
/* a flat picture the menus lay over a whole view, by its tag's name, and how strongly */
void screen_note_laid_over(char const *picture, float alpha);
/* the carnage report's page is drawn */
void screen_note_page(void);
/* a menu's box in a player's part of a split screen stands where the overlay is: none of it then, as on a black picture */
void screen_note_covered(void);

/* the picture's end: its notes; the next one's begin */
void screen_notes_take(struct screen_notes *taken);

#endif
