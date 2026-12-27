/*
XENON_HUDPICS.H

Halo 360 FPS, the Xbox 360 build (2026-12-14; a player: "FPS stutters when walking over weapons again in multiplayer"):
the high-res HUD's pictures kept finished, so that no frame waits for one to be decoded or made larger.

Until then a HUD picture was made inside the draw that first used it, and again whenever the game's texture cache had
moved it or it had not been drawn for 1,800 frames: 180 to 200 ms for the weapon pictures of "hold X to pick up", 80 to
200 ms for the scopes and the damage arrows, 840 ms for the score screen's panel. Now:

- The pictures known ahead (hud_hires_finished: every redrawn sheet, the default buttons) are in the program in the
  form the GPU reads, made on the Mac. A level's are unpacked and given to
  the GPU together, before its first frame is shown (xenon_hudpics_map, xenon_hudpics_frame), and stay until a map
  without them is loaded. One that is asked for without having been unpacked is unpacked there and then: a few ms,
  nothing is decoded or scaled.
- The maps' own sheets four times their size are not in the program (since 2026-12-23: nothing out of the original's
  maps is): twelve of them, made by a thread of its own (xenon_hudwork.h) in the same form, asked for while the menu or
  a level's opening is shown (game/source/menus/hud_hires_tags.c hud_hires_sheets_ahead), and kept from one of the
  original's maps to the next.
- A picture is found by what it is, never by where it is in the game's memory: a redraw by its number (given only to a
  bitmap whose pixels have the right CRC-32, hud_hires_override_find), a map's own sheet by its size, format and the
  CRC-32 of its pixels. So a bitmap that moves, or comes back, finds the picture made before; a changed map's other
  picture does not get the wrong one.
- The main menu's pictures are known ahead, too, but a menu has a hundred: each is unpacked as it is first drawn, a title in
  a few ms. The large ones, a controller or a console beside a row (1024 x 512, 2 MB), took 41 ms, and most times a picture
  stood for two refreshes (seen on the console, 2026-12-23). So the same thread unpacks those as the menu begins, one after
  another; one that is drawn before its turn is unpacked there and then, as before.
- Any other picture nobody knew ahead (a changed map's sheet, a Custom Edition map's, another button style) is made by
  the same thread; until it is ready the game's own picture is drawn.

The texture table (xenon_texture_table.h) only borrows these textures' handles: it never frees them.
HALO_XENON_HUD_KEPT=0 turns all of it off: each picture is then made in the draw that first uses it, as before.
*/
#ifndef XENON_HUDPICS_H
#define XENON_HUDPICS_H

enum
{
	XENON_HUDPIC_OTHER,      /* not one of these: the caller goes on as without them */
	XENON_HUDPIC_READY,      /* here it is */
	XENON_HUDPIC_COMING,     /* being made: the game's own picture is drawn, and it is asked for again once
	                            xenon_hudpics_changes is another number */
	XENON_HUDPIC_ORIGINAL    /* it cannot be had (no memory): as COMING, but nothing is on its way */
};

struct xenon_hudpic
{
	int handle;              /* the GPU's texture (xgpu.h), not the caller's to free */
	unsigned short width, height;
	unsigned char hires;     /* as struct xenon_texture's */
};

/* a map's own sheet that has no redraw, as the game's texture cache holds it */
struct xenon_hudpic_sheet
{
	const void *pixels;      /* its largest level */
	unsigned long bytes, width, height, format;
	long kind;               /* hud_hires_upscale_at */
};

/* the game's thread: the redraws (hud_hires_embedded) the loaded map has, whether it has the stock sheets
without one, and whether it is the main menu's; nothing is made here */
void xenon_hudpics_map(const long *assets, long count, int stock_sheets, int menu);

/* the game's thread: a button's picture (of the pause menu's pages, options_art.c) will not be drawn until its bitmap is a new one:
what was unpacked for it is let go in the layer's next frame */
void xenon_hudpics_button_done(long asset);
/* the same thread: such a picture is soon to be drawn (said again in every frame, as long as it is so): it is made ready meanwhile, after those
that the frame itself draws */
void xenon_hudpics_button_soon(long asset);

/* the drawing layer's thread, all the rest */
int xenon_hudpics_redraw(long asset, unsigned long bitmap_width, unsigned long bitmap_height, struct xenon_hudpic *found);
int xenon_hudpics_button(long asset, struct xenon_hudpic *found);
/* decode: gives the sheet's largest level as 32-bit ARGB words (malloc'd), asked only for a sheet nobody knows */
int xenon_hudpics_sheet(const struct xenon_hudpic_sheet *sheet, unsigned long *(*decode)(void *), void *argument,
	struct xenon_hudpic *found);
/* once a frame, at its end: a new map's pictures, and one that the other thread has finished */
void xenon_hudpics_frame(void);
/* counts up when a picture that was coming is ready, or given up */
extern unsigned long xenon_hudpics_changes;
/* counts up when one is ready and a sheet had found no room before (eight are made at a time, xenon_hudwork.c). Who draws a sheet only to have it
made (hud_hires_sheets_ahead, on the game's thread) then draws it once more */
extern unsigned long volatile xenon_hudpics_room;

/* the caller's (xenon_d3d.inl): this texture is about to be freed, nothing may go on borrowing it */
void xenon_hudpics_gone(int handle);

#endif
