/*
DRAW_READS.H

Halo 360 FPS, "the drawing only draws": each write the drawing code made
to game state that the tick reads back is moved to the tick work that owns the
data, so that a drawing pass can later run as a scheduler block beside tick
blocks and only read.

One setting, HALO_XENON_DRAW_READS, off by default: a bit per move, so each
can be switched alone (all of them: HALO_XENON_DRAW_READS=0x3fffe, _draw_reads_all_bits). With a bit
off, that write is made where it always was. Each move's own code is in its
owner's file; this file only reads the setting.
*/
#ifndef __DRAW_READS_H
#define __DRAW_READS_H

enum
{
	/* decals faded and deleted, and the decal vertex cache idled, by the tick's decals step
	   (decals_tick_update, decals.c) instead of the frame's begin (rasterizer_xbox.c) */
	_draw_reads_decals_bit = 0x2,
	/* the motion sensor's history step and each player's newest scan by the tick (motion_sensor_tick_update), not
	   by the HUD's draw; the draw turns the newest blips by the frame's facing */
	_draw_reads_motion_sensor_bit = 0x4,
	/* the HUD's unit state (its start for a new unit, the warning sounds, the body's vitality they compare against)
	   by the tick (hud_unit_tick_update); the drawing times its flashes in its own copy (hud_unit.c) */
	_draw_reads_hud_bit = 0x8,
	/* the antennas: the drawing notes which it drew on which object (a list per scheduler slot); the tick's
	   antennas_update connects them, catches stale chains up and counts from the draw (antenna.c) */
	_draw_reads_antennas_bit = 0x10,
	/* the camera effect (shake, impulse, scripted shake: their timers and flags, the rumble's continuous level) made
	   by the tick (player_effect_camera_tick_update), read by the drawing (player_effect_camera_effect_of_tick) */
	_draw_reads_camera_effect_bit = 0x20,
	/* the first-person weapon: the drawing builds its pose, the facing it was built for and whether it is shown in its
	own record (draw_lists_first_person); the tick takes it at its start (first_person_weapons_take_drawn) */
	_draw_reads_first_person_bit = 0x40,
	/* the lights: passing lights, shields' glows, every light's colour and radius by the tick (lights_tick_update);
	   the drawing reads them (object_lights.c); its rasterizer index and first-person bit: bit 0x8000 */
	_draw_reads_lights_bit = 0x80,
	/* the menus' mouse targets: the drawing keeps its own note of the frame it settled them in, which the menus'
	   input step (ui_widgets_process_mouse) no longer clears (ui_widget.c) */
	_draw_reads_ui_mouse_bit = 0x100,
	/* the particles: the drawing marks which it drew (in its slot's marks, particles.c) instead of writing their
	   last_rendered_frame_index; the tick's particles_update takes the marks */
	_draw_reads_particles_drawn_bit = 0x200,
	/* and marks the ones whose object is gone instead of deleting them; particles_update deletes them */
	_draw_reads_particles_delete_bit = 0x400,
	/* the objects' cached render states: a game-state array only the drawing writes; the tick's check of the game
	   state's arrays leaves it and the drawing checks it itself (game_state.c, render_objects.c) */
	_draw_reads_render_states_bit = 0x800,
	/* the texture cache: the drawing's lookups only read it and note the blocks they used and the textures they missed
	in their slot's lists (draw_lists_textures); the game's thread applies them after the frame's drawing
	(texture_cache_drawn_merge, xbox_texture_cache.c) */
	_draw_reads_texture_cache_bit = 0x1000,
	/* sound_idle: not from the drawing (its wait for a texture): the sound manager is the game's thread's
	(sound_manager.c) */
	_draw_reads_sound_idle_bit = 0x2000,
	/* the screen flash (its time left, "just started" flag, the scripted fade's ticks) made by the tick
	   (player_effect_screen_flash_tick_update), read by the drawing (player_effects.c) */
	_draw_reads_screen_flash_bit = 0x4000,
	/* the lights' rasterizer light and first-person bit: the drawing decides them in its own array
	(draw_lists_lights); the tick takes it into the lights at its start (lights_take_drawn, object_lights.c) */
	_draw_reads_light_index_bit = 0x8000,
	/* small statics: the overshield's setting read kept per side (overshield_effect.c), the profile's frame count
	from the count handed over to the game's thread (profile.c) */
	_draw_reads_render_statics_bit = 0x10000,
	/* the HUD's last weapon shown: the tick's only (hud_update); the drawing no longer writes it (hud_weapon.c) */
	_draw_reads_hud_weapon_bit = 0x20000,
	/* every move */
	_draw_reads_all_bits = 0x3fffe
};

/* nonzero if the move with that bit is on (the setting read once, at the first call) */
int draw_reads_on(unsigned bit);

/* around a frame's drawing job on the thread that runs it (main.c's drawing jobs, the old draw-mt particles' jobs;
later each drawing block): code shared by the tick and the drawing (a texture's lookup, a light's or the first-person
weapon's state) asks draw_reads_in_drawing() which copy is its own. Per thread, so a drawing block beside tick blocks
answers for itself; nests. */
void draw_reads_drawing(int begin);
int draw_reads_in_drawing(void);

/* (a drawing job) `call` made as the game's thread's work while the drawing waits for it: by the game's thread itself
when the drawing job runs on it (the drawing's marks lifted for the call: draw_reads_in_drawing() and the drawing's
side answer as the game's thread's), or asked of the game's thread when the job runs on the console's drawing thread
(the game's thread waits for the job: xenon_split_draw_call_game). 1 made; 0 not (a helper of the drawing, which
the game's thread does not wait for, or the game's thread did not take it in time): the caller keeps its fallback.
For what the drawing must have this frame and only the game's thread may write (a texture's first use). */
int draw_reads_call_on_game_thread(void (*call)(void *), void *argument);
/* (not the console) around a drawing job the game's own thread runs (main.c's main_draw_job): only there does
draw_reads_call_on_game_thread make the call itself; a drawing job on any other thread (a drawing block beside tick
blocks) gets 0 and keeps its fallback. The console knows the game's thread by its hardware thread (0). */
void draw_reads_game_thread_job(int begin);

#endif
