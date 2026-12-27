/*
MOTION_SENSOR.H

header included in hcex build.
*/

#ifndef __MOTION_SENSOR_H
#define __MOTION_SENSOR_H
#pragma once

/* ---------- constants */

/* ---------- macros */

/* ---------- structures */

union point2d;

/* ---------- prototypes/MOTION_SENSOR.C */

void motion_sensor_initialize(void);
void motion_sensor_initialize_for_new_map(void);
void motion_sensor_dispose_from_old_map(void);
void motion_sensor_dispose(void);
/* port (Halo 360 FPS draw-reads): the motion sensor's update from the tick (HALO_XENON_DRAW_READS bit 0x4) */
void motion_sensor_tick_update(
	void);
void motion_sensor_tick(
	void);
void motion_sensor_draw_screen(
	short local_player_index,
	boolean in_multiplayer,
	union point2d const *pt);
/* port (Halo 360 FPS): whether a player at the point has this enemy on his
motion tracker (game/source/bots/bots.c) */
boolean motion_sensor_shows_enemy(
	real_point3d const *viewer,
	long unit_index);

/* ---------- globals */

/* ---------- public code */

#endif // __MOTION_SENSOR_H
