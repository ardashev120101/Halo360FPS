/* bots_vehicles.h: the bots and the vehicles (game/source/bots/bots_vehicles.c)

Which seat a bot goes for, whether it is still to be had, and when one on board
gets out. Only the vehicles are looked at here; bots.c walks the bot to the seat,
presses the button and aims. The game's own rules decide who may sit where
(unit_can_enter_seat: nobody beside an enemy). */
#ifndef HALO_BOTS_VEHICLES_H
#define HALO_BOTS_VEHICLES_H

/* the vehicles a bot can drive, by their type (vehicle_get_type; the numbers of
vehicles.c's own list) */
enum
{
	_bots_vehicle_tank = 0,
	_bots_vehicle_warthog = 1,
	_bots_vehicle_ghost = 4,
};

/* the kinds of seats, the better one for a bot last */
enum
{
	_bots_seat_none = 0,
	_bots_seat_passenger,
	_bots_seat_gunner,
	_bots_seat_driver,
};

struct bots_seat
{
	long vehicle_index;
	short seat_index;
	short kind;
	/* where one gets in */
	real_point3d entrance;
};

/* the seat a unit sits in (its vehicle, NONE on foot) */
short bots_vehicles_seat_of(long unit_index, long *vehicle_index);

/* a free seat beside a teammate at the wheel, within reach: the gun before a
passenger's seat, else the nearest; not in the vehicle passed over */
boolean bots_vehicles_find_ride(long unit_index, real_point3d const *position, real reach, long passed_over_index,
	struct bots_seat *seat);

/* a vehicle nobody drives, within reach, that a bot can drive: the nearest;
none that a person of its team stands nearer to: that one is his */
boolean bots_vehicles_find_free(long unit_index, real_point3d const *position, real reach, long passed_over_index,
	struct bots_seat *seat);

/* whether the seat is still to be had, and where its entrance is now */
boolean bots_vehicles_seat_open(long unit_index, struct bots_seat *seat);

/* whether a vehicle is one to be in: whole, and on its wheels */
boolean bots_vehicles_sound(long vehicle_index);

/* ---------- driving

A vehicle turns towards where its driver looks. The Warthog and the tank turn
only while they drive, the Ghost on the spot. */

/* how a drive goes */
struct bots_driving
{
	/* where it was when its way was last looked at (NONE: not yet), and when;
	it got nowhere though it is driven: backwards until, with the wheel to that
	side; how often in a row */
	real_point3d looked_at_point;
	long looked_at_tick;
	long backwards_until_tick;
	real side;
	short times_stuck;
	long last_stuck_tick;
	/* somebody of its own people stands before it: since when (NONE: nobody) */
	long held_up_since_tick;
};
void bots_vehicles_driving_reset(struct bots_driving *driving);

/* the driver's controls on the way to a point that lies in `direction`
(radians), `distance` units off: where to look and how hard to drive (-1 to 1);
FALSE once the vehicle is stuck for good. `yaw` and `position`: the vehicle's */
boolean bots_vehicles_steer(struct bots_driving *driving, short type, real yaw, real_point3d const *position, real direction, real distance,
	long now, real *facing, real *throttle);

/* somebody of its own people on foot is right before it, or not: it stops for
him, and when he stays there goes round him at a walk after a second and a half
(changes the controls that steer gave) */
void bots_vehicles_mind_people(struct bots_driving *driving, boolean before_it, long now, real *facing, real *throttle);

/* in a fight, with a gun that looks where the driver does (the Ghost, the
tank): how hard to drive ahead and sideways, by the enemy's distance; strafe is
the side's sign */
void bots_vehicles_fight_moves(short type, real distance, real strafe, real *ahead, real *sideways);

/* how near a path's step a vehicle is when it has reached it, and the width
its paths are looked for with (its half) */
#define BOTS_VEHICLE_STEP_REACHED 2.0f
#define BOTS_VEHICLE_PATH_RADIUS 1.0f

/* the weapon a gunner fires (the vehicle's), NONE for none */
long bots_vehicles_weapon(long vehicle_index);

#endif
