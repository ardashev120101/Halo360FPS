/*
AI_CLAIMS.C: see ai_claims.h.
*/

#include <stdlib.h>
#include <string.h>

#include "cseries.h"
#include "memory/data.h"
#include "ai/actors.h"
#include "ai_claims.h"
#include "speed/fast_copy.h"
#include "support/play_inputs.h"

void platform_log(char const *format, ...);
long tick_job_actor(void);
int halo_side(void);
void tick_shared_enter(void);
void tick_shared_leave(void);

/* a claim in one word: what (3 bits); which, a firing position by its encounter (128 of them) and number (512), a seat by its vehicle
(one of 8,192 objects) and number (16), the others as a seat; and by whom, from 1 on. 0: nobody's */
#define ACTOR_BITS 11
#define PLACE_BITS (32 - ACTOR_BITS)
#define KIND_BITS 3
#define ENCOUNTER_BITS 7
#define POSITION_BITS 9
#define VEHICLE_BITS 13
#define SEAT_BITS 4
#define CLAIM_BITS 10
#define CLAIMS (1 << CLAIM_BITS)            /* (1,024: as many as there can be actors; each has two or three at the most in a step) */

typedef char ai_claims_actor_assert[MAXIMUM_ACTORS < 1 << ACTOR_BITS ? 1 : -1];
typedef char ai_claims_place_assert[KIND_BITS + ENCOUNTER_BITS + POSITION_BITS <= PLACE_BITS && KIND_BITS + VEHICLE_BITS + SEAT_BITS <= PLACE_BITS ? 1 : -1];
typedef char ai_claims_kind_assert[NUMBER_OF_AI_CLAIMS <= 1 << KIND_BITS ? 1 : -1];

static volatile unsigned int claims[CLAIMS] __attribute__((aligned(128)));
static volatile unsigned int claimed_positions[MAXIMUM_ACTORS] __attribute__((aligned(128)));   /* by whom: the position and 1 */
static volatile unsigned char set_out[MAXIMUM_ACTORS] __attribute__((aligned(128)));            /* by whom: he has set out in this step */
static volatile int running, setting_out;
static unsigned long asked[NUMBER_OF_AI_CLAIMS], refused[NUMBER_OF_AI_CLAIMS], given_back;

/* HALO_XENON_TICK_AI_CLAIMS=0 plants the fault again: everybody may have everything. =2, for a test on the Mac, where one think comes after the other:
nobody is told of another's claim until he asks for the same thing (ai_claimed_firing_position, ai_claim_left), or sets out himself (ai_claims_setting_out), as when both
think at one moment */
static int claims_wanted = -1;
static int wanted(void)
{
	if (claims_wanted < 0)
	{
		const char *setting = getenv("HALO_XENON_TICK_AI_CLAIMS");

		claims_wanted = setting && setting[0] >= '0' && setting[0] <= '2' ? setting[0] - '0' : 1;
	}
	return claims_wanted;
}

void ai_claims_begin(void)
{
	if (!wanted())
		return;
	fast_clear((void *)claims, sizeof(claims));
	fast_clear((void *)claimed_positions, sizeof(claimed_positions));
	fast_clear((void *)set_out, sizeof(set_out));
	/* (the jobs, handed out after this, see it: the scheduler's own barriers) */
	running = 1;
}

void ai_claims_end(void)
{
	running = 0;
}

static int claiming(void)
{
	return running && tick_job_actor() != NONE;
}

/* the word for what is claimed; 0: it does not fit, and is anybody's, as before: no level has such a position or seat, and of what everybody may do
at once there are places enough */
static unsigned int claim_word(short claim, long owner_index, short number, long actor_index)
{
	unsigned int const owner = DATUM_INDEX_TO_ABSOLUTE_INDEX(owner_index);
	boolean const position = claim == _ai_claim_firing_position || claim == _ai_claim_look;

	if (number < 0 || number >= 1 << (position ? POSITION_BITS : SEAT_BITS) || owner >= 1u << (position ? ENCOUNTER_BITS : VEHICLE_BITS))
		return 0;
	return ((unsigned int)claim << (PLACE_BITS - KIND_BITS) | (position ? owner << POSITION_BITS | number : owner << SEAT_BITS | number)) << ACTOR_BITS |
		(DATUM_INDEX_TO_ABSOLUTE_INDEX(actor_index) + 1);
}
#define CLAIM_FIRST(place) ((place) * 2654435761u >> (32 - CLAIM_BITS))
#define CLAIM_NEXT(at) (((at) + 1) & (CLAIMS - 1))

static int claim_place(short claim, long owner_index, short number, long actor_index)
{
	unsigned int const mine = claim_word(claim, owner_index, number, actor_index), place = mine >> ACTOR_BITS;
	unsigned int at;
	int tries;

	if (!mine)
		return 1;
	for (tries = 0, at = CLAIM_FIRST(place); tries < CLAIMS; tries++, at = CLAIM_NEXT(at))
	{
		unsigned int there = __atomic_load_n(&claims[at], __ATOMIC_ACQUIRE);

		if (!there && __atomic_compare_exchange_n(&claims[at], &there, mine, 0, __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE))
			there = mine;
		/* (the compare may have found that another was quicker: his is there now) */
		if (there >> ACTOR_BITS != place)
			continue;
		/* (given back: nobody's, and the word stays where it was, for others lie behind it) */
		if (!(there & ((1u << ACTOR_BITS) - 1)) && __atomic_compare_exchange_n(&claims[at], &there, mine, 0, __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE))
			there = mine;
		if (there != mine)
			return 0;
		if (claim == _ai_claim_firing_position)
			__atomic_store_n(&claimed_positions[DATUM_INDEX_TO_ABSOLUTE_INDEX(actor_index)], (unsigned int)number + 1, __ATOMIC_RELEASE);
		return 1;
	}

	return 1;
}

/* an answer that hangs on who came first goes through a play's record (play_inputs.h), by its number among the questions of this think. alone: what he is told when nobody else
thinks in the same step */
#define told(answer, alone) (answer)

static int counted(short claim, int his)
{
	__sync_fetch_and_add(&asked[claim], 1);
	if (!his)
		__sync_fetch_and_add(&refused[claim], 1);
	return his;
}

int ai_claim(short claim, long owner_index, short number, long actor_index)
{
	return !claiming() || (int)told(counted(claim, claim_place(claim, owner_index, number, actor_index)), 1);
}

void ai_claim_give_back(short claim, long owner_index, short number, long actor_index)
{
	unsigned int const mine = claiming() ? claim_word(claim, owner_index, number, actor_index) : 0;
	unsigned int at, there;
	int tries;

	/* (a word that is 0 with nobody's number in it would end the way to those behind it: a claim's kind is 0 for firing positions only, and those are not given back) */
	if (!mine || claim == _ai_claim_firing_position)
		return;
	for (tries = 0, at = CLAIM_FIRST(mine >> ACTOR_BITS); tries < CLAIMS && (there = __atomic_load_n(&claims[at], __ATOMIC_ACQUIRE)) != 0; tries++, at = CLAIM_NEXT(at))
		if (there == mine)
		{
			__atomic_store_n(&claims[at], mine & ~((1u << ACTOR_BITS) - 1), __ATOMIC_RELEASE);
			__sync_fetch_and_add(&given_back, 1);
			return;
		}
}

int ai_claim_one_of(short claim, long owner_index, short from, short below, long actor_index)
{
	short number;

	if (!claiming())
		return 1;
	for (number = from; number < below; number++)
		if (claim_place(claim, owner_index, number, actor_index))
			return (int)told(counted(claim, 1), 1);
	return (int)told(counted(claim, 0), 1);
}

static int claim_left_now(short claim, long owner_index, short from, short below, long actor_index)
{
	short number;

	for (number = from; number < below; number++)
	{
		unsigned int const mine = claim_word(claim, owner_index, number, actor_index);
		unsigned int at, there;
		int tries;

		if (!mine)
			return 1;
		for (tries = 0, at = CLAIM_FIRST(mine >> ACTOR_BITS); tries < CLAIMS; tries++, at = CLAIM_NEXT(at))
		{
			there = __atomic_load_n(&claims[at], __ATOMIC_ACQUIRE);
			if (!there || there == mine || there == (mine & ~((1u << ACTOR_BITS) - 1)))
				return 1;
			if (there >> ACTOR_BITS == mine >> ACTOR_BITS)
				break;
		}
	}
	return 0;
}

int ai_claim_left(short claim, long owner_index, short from, short below, long actor_index)
{
	/* (=2: nobody is told beforehand, so that the place is lost in the last moment) */
	if (!claiming() || claims_wanted == 2)
		return from < below;
	return (int)told(claim_left_now(claim, owner_index, from, below, actor_index), from < below);
}

int ai_has_set_out(long actor_index)
{
	if (!running || (claims_wanted == 2 && !setting_out) || tick_job_actor() == actor_index)
		return 0;
	return (int)told(__atomic_load_n(&set_out[DATUM_INDEX_TO_ABSOLUTE_INDEX(actor_index)], __ATOMIC_ACQUIRE), 0);
}

void ai_set_out(long actor_index)
{
	if (claiming())
		__atomic_store_n(&set_out[DATUM_INDEX_TO_ABSOLUTE_INDEX(actor_index)], 1, __ATOMIC_RELEASE);
}

void ai_claims_setting_out(int begins)
{
	if (begins)
	{
		tick_shared_enter();
		setting_out = 1;
	}
	else
	{
		setting_out = 0;
		tick_shared_leave();
	}
}

short ai_claimed_firing_position(long actor_index)
{
	if (!running || tick_job_actor() == actor_index || claims_wanted == 2)
		return NONE;
	/* (0 is none: NONE) */
	return (short)told((short)((int)__atomic_load_n(&claimed_positions[DATUM_INDEX_TO_ABSOLUTE_INDEX(actor_index)], __ATOMIC_ACQUIRE) - 1), NONE);
}

void ai_claims_line(void)
{
	int claim;

	for (claim = 0; claim < NUMBER_OF_AI_CLAIMS && !asked[claim]; claim++)
		;
	if (claim == NUMBER_OF_AI_CLAIMS)
		return;
	platform_log("tick jobs: claimed in the thinks (and refused, for another had it in the same step): firing positions %lu (%lu), seats %lu (%lu; given back %lu), climbs in %lu (%lu), seats given up %lu (%lu), "
		"places in a search %lu (%lu), in a chase %lu (%lu), to look at %lu (%lu)",
		asked[_ai_claim_firing_position], refused[_ai_claim_firing_position], asked[_ai_claim_seat], refused[_ai_claim_seat], given_back,
		asked[_ai_claim_entry], refused[_ai_claim_entry], asked[_ai_claim_giving_up], refused[_ai_claim_giving_up],
		asked[_ai_claim_search], refused[_ai_claim_search], asked[_ai_claim_pursuit], refused[_ai_claim_pursuit],
		asked[_ai_claim_look], refused[_ai_claim_look]);
	given_back = 0;
	memset(asked, 0, sizeof(asked));
	memset(refused, 0, sizeof(refused));
}
