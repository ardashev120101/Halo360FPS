/*
TICK_WAS.H

Halo 360 FPS tick-mt (2026-12-24): what a word of somebody else's was when the phase began.

The jobs of a phase see each other's places, speeds, poses and spheres as they were when it began (object_nodes_phase.c, object_bounds_cache.c, actor_copies.c). There are a few more words that one
job writes and others ask for: how far a player crouches, asked by whoever runs into him; whether a weapon can be seen, just when it is put away; whether somebody sits in his seat, just when he gets out. Each is whole whenever it is read, so this
step's or the last one's went for an answer. But then a play hangs on which thread was quicker: a console's match could not be played again on the Mac, for two players touched while one of them stood up,
and the other came out a millionth of a unit further off, or not.

These words change seldom, so nothing is copied beforehand. Whoever changes one notes first what it was (tick_was_note); whoever asks for another job's reads the word, then looks whether there is a
note of it (tick_was_any: one count, nearly always 0; tick_was). Outside a phase, and in the original's order of things (no job semantics), nothing is noted and every word is read as it is.
HALO_XENON_TICK_WAS=0, for a test: no notes, the fault back again.
*/

#ifndef __TICK_WAS_H
#define __TICK_WAS_H

enum
{
	_was_crouch,        /* by unit: how far he crouches (a real's bits) */
	_was_flags,         /* by object: its flags, for "invisible" (object_set_visibility) */
	_was_camouflage,    /* by unit: how far he is hidden (a real's bits); noted when it passes a half or the whole */
	_was_seated,        /* by unit: 1, he sits in a seat of what he hangs on */
	_was_attached,      /* by swarm component: its flags, for "sits on somebody" */
	_was_device_group,  /* by group of doors or lifts: how far it is (a real's bits) */
	_was_floor,         /* by biped: the surface found under him (pathfinding_surface_index) */
	_was_at_rest,       /* by vehicle: 1, it stands still (physics.c asks it of the vehicle that is run into) */
	_was_dead,          /* by object: 1, it is dead (who dies in his own update is no obstacle to others any more) */
	_was_unshielded,    /* by object: 1, it has lost its shield (a wheel that touches it takes the shield away, unless it has none) */
	_was_parts,         /* by object, the later four of its eight parts by the number's complement (no object has that one): the form each part is shown and hit in, four bytes */
	NUMBER_OF_TICK_WAS
};

/* the game's thread, before a phase's jobs begin and after the last has ended */
void tick_was_phase(int begins);

/* the job that is about to change the word: what it was. The first note of a word in a phase is the one that counts */
void tick_was_note(int what, long key, long was);

/* the word as another job is to see it: as the phase began if anybody else has changed it since, else as it was just read (now). One's own changes one sees */
long tick_was(int what, long key, long now);

/* every 10 seconds, with the step's other lines */
void tick_was_line(void);

extern volatile int tick_was_taken[NUMBER_OF_TICK_WAS];

/* how many such notes there are in this phase. Asked after the word itself has been read, whose bits are given: a note is there before its word changes, so whoever has read a changed word finds it */
static __inline int tick_was_any(int what, long now)
{
#if defined(HALO_XENON)
	unsigned long nothing;

	/* (PowerPC may read two places in any order, unless the second's address comes from what the first held) */
	__asm__ volatile("xor %0,%1,%1" : "=r"(nothing) : "r"(now));
	return *(volatile int const *)((char const *)&tick_was_taken[what] + nothing);
#else
	__asm__ volatile("" : : "r"(now) : "memory");
	return tick_was_taken[what];
#endif
}

/* a word read once, as it is at that moment: the compiler neither splits the read nor does it again */
#define TICK_WAS_READ(word) ((long)__atomic_load_n((unsigned int const *)&(word), __ATOMIC_RELAXED))
/* the word of somebody who may be another job's */
#define TICK_WAS(what, key, word) tick_was_of((what), (key), TICK_WAS_READ(word))
static __inline long tick_was_of(int what, long key, long now)
{
	return tick_was_any(what, now) ? tick_was(what, key, now) : now;
}

/* an object's flags as they are to be asked for "invisible": another job's as the phase began */
#define OBJECT_FLAGS_SEEN(object_index, datum) ((unsigned long)TICK_WAS(_was_flags, (object_index), (datum)->object.flags))
/* whether somebody sits in a seat of what he hangs on (parent_object_index and parent_seat_index, NONE is -1): another job's as the phase began */
static __inline int tick_was_seated(long unit_index, long parent_object_index, long seat_index)
{
	int const seated = parent_object_index != -1 && seat_index != -1;

	return tick_was_any(_was_seated, parent_object_index ^ seat_index) ? (int)tick_was(_was_seated, unit_index, seated) : seated;
}
/* one bit of a word that holds others: its owner's job is about to set or clear it (nothing is noted when it stays as it is); and the bit of somebody who may be another job's, out of the word
as it was just read */
#define TICK_WAS_BIT_NOTE(what, key, word, bit, set) \
	do { if (TEST_FLAG(word, bit) != ((set) != 0)) tick_was_note((what), (key), !(set)); } while (0)
static __inline int tick_was_bit(int what, long key, unsigned long word, int bit)
{
	return tick_was_any(what, (long)word) ? (int)tick_was(what, key, word >> bit & 1) : (int)(word >> bit & 1);
}
/* a vehicle stands still */
#define VEHICLE_REST_NOTE(object_index, flags, bit, rests) TICK_WAS_BIT_NOTE(_was_at_rest, object_index, flags, bit, rests)
/* an object is dead: said by whoever is about to mark it so, or alive again, and asked of others in the objects' jobs */
#define OBJECT_DEAD_NOTE(object_index, datum, dead) TICK_WAS_BIT_NOTE(_was_dead, object_index, (datum)->object.damage_flags, _object_dead_bit, dead)
#define OBJECT_SEEN_DEAD(object_index, datum) \
	tick_was_bit(_was_dead, (object_index), __atomic_load_n(&(datum)->object.damage_flags, __ATOMIC_RELAXED), _object_dead_bit)
/* an object has lost its shield, or gets it back */
#define OBJECT_UNSHIELDED_NOTE(object_index, datum, lost) TICK_WAS_BIT_NOTE(_was_unshielded, object_index, (datum)->object.damage_flags, _object_shield_depleted_bit, lost)
#define OBJECT_SEEN_UNSHIELDED(object_index, datum) \
	tick_was_bit(_was_unshielded, (object_index), __atomic_load_n(&(datum)->object.damage_flags, __ATOMIC_RELAXED), _object_shield_depleted_bit)
/* the form that each part of an object is shown and hit in (region_permutations: a wheel that turns fast has another, what only a shield held is gone with it): eight bytes, noted and asked as two words.
Its owner's job gives a part another form; */
static __inline void tick_was_part_set(long object_index, unsigned char parts[8], int part, unsigned char form)
{
	if (parts[part] == form)
		return;
	tick_was_note(_was_parts, part & 4 ? ~object_index : object_index, TICK_WAS_READ(parts[part & 4]));
	parts[part] = form;
}
/* and those of an object that may be another job's, all of them, into one's own room */
static __inline void tick_was_parts(long object_index, unsigned char const parts[8], unsigned int seen[2])
{
	seen[0] = (unsigned int)TICK_WAS(_was_parts, object_index, parts[0]);
	seen[1] = (unsigned int)TICK_WAS(_was_parts, ~object_index, parts[4]);
}
/* whether somebody is hidden so far, a real between 0 and 1: asked by its bits, which stand in the same order */
#define UNIT_HIDDEN_BELOW(unit_index, datum, bits) (TICK_WAS(_was_camouflage, (unit_index), (datum)->unit.active_camouflage) < (bits))
#define REAL_BITS_ONE 0x3F800000L

#endif
