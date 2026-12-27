/*
RENDER_PARTICLES.H

header included in hcex build.
*/

#ifndef __RENDER_PARTICLES_H
#define __RENDER_PARTICLES_H
#pragma once

/* ---------- headers */

#include "cseries/cseries.h"

/* ---------- prototypes/RENDER_PARTICLES.C */

void render_particles(
	void);

/* Halo 360 FPS job system (game/source/drawing/draw_mt_particle_chunks.c): the pass in three parts */
struct render_particles_list;
struct cut_end;
struct sprite_set_piece;
struct render_particles_list *render_particles_list_shared(
	void);
short render_particles_gather(
	struct render_particles_list *list);
short render_particles_group_size(
	struct render_particles_list const *list,
	short group_index);
long const *render_particles_group_costs(
	struct render_particles_list const *list);
/* the list's groups cut into at most `parts` parts of about the same cost, large groups too (game/source/scheduler/cut_even.h) */
int render_particles_cut(
	struct render_particles_list const *list,
	int parts,
	long least,
	long least_piece,
	struct cut_end *ends);
/* the groups from where one part ends up to where another does; a group that is not whole in there is a piece, two at the most, put
down in `pieces` (game/source/drawing/sprite_set_pieces.h). How many there were */
int render_particles_build(
	struct render_particles_list *list,
	struct cut_end const *first,
	struct cut_end const *end,
	struct sprite_set_piece *pieces);
/* the game's thread, when all are built: every piece there is, in the groups' order, made one set again with the others of its group */
void render_particles_pieces_join(
	struct render_particles_list *list,
	struct sprite_set_piece const *const *pieces,
	int piece_count);
void render_particles_shaders(
	struct render_particles_list const *list);

/* ---------- globals */

extern boolean render_particles_enabled;

#endif // __RENDER_PARTICLES_H
