/*
HITS_AFTER.H

Halo 360 FPS tick-mt (2026-12-21): what one object's update does to another object, done after the objects phase's jobs.

A projectile that hits an object, a melee blow, and a unit that feigned its death and now dies of it reach into other
objects: the one hit loses health, dies, drops its weapons, its actor is deleted with every prop of it and taken out of
its encounter, the projectile is attached to its body. Damage whose dealer does not wait for an answer goes through
damage_queue.c. These wait for one (the material hit decides whether a needle sticks or a bullet glances off, and what a
blow sounds like), so they were dealt at once inside the job, under the phase's lock, which the one hit does not take: its
own job could be running on another thread. Seen on halo_dd24 in b30's heavy fight: an object's job cut five links of an
actor's list of props ("tick jobs: FAULT: jobs changed the list of props of an actor that is not theirs").

Now the job stops there and leaves a record, and the game's thread does it after the phase, in the jobs' order, with
nothing beside it. A projectile's flight stops before anything of the hit is done and goes on from there against what is in
its way then: every other object has moved by that time, as if the projectile's update had come last. One that finds no place
(64 a thread a phase) is done at once under the lock, as before, and counted.

A body that bursts (2026-12-22): the infection forms out of a flood carrier join their encounter's list of actors, or a swarm of
it that still has room. That is no object's own: two carriers that one explosion kills lie dead for equally many steps and burst
in the same one, and their two jobs each put an actor at the head of one list. One was lost, and when the last of its forms died
the game looked for it in that list and ran off its end (The Library, halo_dd86, step 3000 and some).

What a vehicle's wheel touches loses its shield (2026-12-22): the vehicle's job wrote the other object's damage flags while that one's own job
may have been writing them, and one of the two changes was lost (found by the order check).

Two vehicles that collide (2026-12-22, the same check): one of them works the collision out and pushes both. The other's forces were added to while
its own job used them up, so that a push was lost or came twice; and its flags were read, changed and written back while its job may have taken it out
of the level's lists and put it in again, whose mark is one of those flags. Now the push waits, and moves the other in its next update.

A vehicle that runs into somebody (2026-12-23, the same check, once the test's player got off a Warthog that rolled on): it throws him forward, puts
him out of its way and hurts him, all of it from its own job, while his own job moved him: his place, his speed and his place in the level's lists were
written by both. In every fight with a vehicle in it. Now it waits as well.

A lift carries whoever stands on it (2026-12-23, read from the same find): from its own job it moved them by its step, while their own jobs moved them against
the floor where it had been. Whether a passenger was lifted before he looked for the floor or after hung on the threads. Now they are carried when all have moved.

Things that are hit (2026-12-23, read in what no scene had run): a bullet
that met a pane of glass took from its strength in the bullet's own job, and each of a shotgun's fifteen pellets is one; the marks of thirty-two panes share a
word, so of two that broke at once one could stay for good. Such a flight is left now like one that hits somebody. And a player's blow, done in his own job,
pushed the vehicle it met, broke the pane, and sent a door or lift that a blow opens to its end, with every other of its group.
*/
#ifndef __HITS_AFTER_H
#define __HITS_AFTER_H

struct damage_data;

/* how far projectile_update has come in the tick (source/items/projectiles.c) */
struct projectile_flight
{
	real time_remaining;            /* of the tick, 1 to 0 */
	short collision_count;
	boolean flyby_sound_played;
};

/* nonzero: left to the game's thread after the phase, and the caller does no more of it; 0: not inside a job (or no place),
the caller does it now */
int hits_after_flight(long projectile_index, struct projectile_flight const *flight);
/* the same for one that meets a pane of glass */
int hits_after_flight_at_glass(long projectile_index, struct projectile_flight const *flight);
int hits_after_melee(long unit_index, boolean melee_hit, long target_object_index, short node_index, short region_index,
	short material_index, real_vector3d const *object_normal, struct damage_data const *damage, long damage_effect_index);
int hits_after_death(long unit_index);
int hits_after_burst(long unit_index);
/* a vehicle's wheel touches the object, which takes its shield away */
int hits_after_shield(long object_index);
/* a vehicle pushes another */
int hits_after_bump(long vehicle_index, real_vector3d const *force, real_vector3d const *torque);
/* a vehicle runs into a living biped */
int hits_after_run_over(long vehicle_index, long biped_index);
/* a lift has moved by so much, and carries those who stand on it */
int hits_after_lift(long machine_index, real_vector3d const *offset);
/* a player's blow: pushes a vehicle; meets a pane of glass, on this surface; meets a door or a lift, which it may open */
int hits_after_push(long vehicle_index, real_vector3d const *acceleration);
int hits_after_glass(long unit_index, short breakable_surface_index, long seed_surface_index, struct damage_data const *damage);
int hits_after_knock(long machine_index);

/* whether the object whose type's update just returned was left for later by hits_after_flight: the rest of its update
goes with it (source/objects/objects.c, object_update); asked once */
int hits_after_left(long object_index);

/* the phase begins (1) or ends (0: all of it done); the game's thread (tick_jobs.c). And its line in the log */
void hits_after_phase(int begin);
void hits_after_line(void);

/* the other side of each, in the game's own files */
boolean projectile_fly(long projectile_index, struct projectile_flight *flight);
void object_update_left(long projectile_index, struct projectile_flight *flight);
void unit_melee_blow(long unit_index, boolean melee_hit, long target_object_index, short node_index, short region_index,
	short material_index, real_vector3d const *object_normal, struct damage_data *damage, long damage_effect_index);
void physics_vehicle_bumped(long vehicle_index, real_vector3d const *force, real_vector3d const *torque);
void physics_biped_run_over(long vehicle_index, long biped_index);
void machine_carry_riders(long machine_index, real_vector3d const *offset);

#endif
