/*
OBJECT_LINKS.H

Halo 360 FPS (2026-12-22): do the objects' links agree? Asked after every step with HALO_XENON_LINKS=1 (object_links.c).
*/

#ifndef __OBJECT_LINKS_H
#define __OBJECT_LINKS_H

/* a change that can put a link wrong */
enum
{
	_object_link_made = 0,
	_object_link_turn,        /* an item's own update begins */
	_object_link_turn_over,
	_object_link_attached,
	_object_link_detached,
	_object_link_joined,      /* the other's list of children, or with none the clusters' lists */
	_object_link_left,
	_object_link_to_delete,
	_object_link_deleted,
	NUMBER_OF_OBJECT_LINK_CHANGES
};

/* what can be wrong */
enum
{
	_object_link_parent_gone = 0,
	_object_link_not_in_parents_list,
	_object_link_child_gone,
	_object_link_child_of_another,
	_object_link_cluster_has_gone,
	_object_link_cluster_has_held,
	NUMBER_OF_OBJECT_LINK_FAULTS
};

/* HALO_XENON_LINKS: 0 off; 1 checked after every step, the AI's lists too (actor_links.c); and with a fault planted again: 2 what
units carry has jobs of its own (as until halo_dd78, tick_carried.c); 3 what bursts out of a body is made in its job (as until
halo_dd87, hits_after.c); 4 a vehicle, a lift, a bullet at glass and a player's blow reach into others in their own jobs (as until
halo_dd96b, hits_after.c) */
extern int object_links_mode;

#define OBJECT_LINKS_NOTE(what, object_index, other_index) \
	do { if (object_links_mode) object_links_note(what, object_index, other_index); } while (0)
void object_links_note(int what, long object_index, long other_index);

/* the step's objects phase is over (the game's thread) */
void object_links_check(void);

/* source/objects/objects.c: a wrong link made right, so that the game can play on */
void object_links_put_right(long object_index, int fault);

#endif
