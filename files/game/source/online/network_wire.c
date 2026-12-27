/*
NETWORK_WIRE.C

Halo 360 FPS: each number of a whole network message turned round, for a PC at
the other end (network_wire.h).
*/

#include "cseries.h"

#if defined(__BIG_ENDIAN__) || defined(HALO_WIRE_TEST)

#include "bungie_net/common/message_header.h"
#include "game/game_engine.h"
#include "networking/network_messages.h"
#include "network_distributed.h"
#include "network_wire.h"

#include <string.h>

void platform_log(char const *format, ...);

/* ---------- constants */

enum
{
	WIRE_REPEAT = 0x100,
	/* what a message has after its header: its kind, how many entries, the
	step and the epoch (struct distributed_message_header) */
	WIRE_KIND = 0,
	WIRE_COUNT = 1,
	WIRE_TIMES = 2,
	WIRE_ENTRIES = 10,
};

#include "network_wire_table.inc"

/* how a kind's entries are turned */
enum
{
	_wire_unknown,
	_wire_nothing, /* bytes and text, or no entries at all */
	_wire_entries, /* all alike: the table's */
	_wire_units, /* each player's unit: distributed_unit_state_write */
	_wire_actions, /* the host's update number, then what each player presses: distributed_relayed_action_write */
	_wire_game_state, /* whether the game is over, and the game type's own */
	_wire_batch, /* whole messages, each with its length before it */
};

struct wire_kind
{
	short way;
	short size;
	unsigned short const *runs;
};

#define ENTRIES(name, NAME) { _wire_entries, WIRE_##NAME##_SIZE, wire_##name }
/* (a structure that holds the message's own header, too: the entry is what
comes after it, and the table's first three pairs are the header's) */
#define WHOLE(name, NAME) { _wire_entries, WIRE_##NAME##_SIZE - 2 - WIRE_ENTRIES, wire_##name + 6 }

static struct wire_kind const kinds[NUMBER_OF_DISTRIBUTED_MESSAGES] =
{
	[_distributed_message_player_prediction] = { _wire_units },
	[_distributed_message_unit_states] = { _wire_units },
	[_distributed_message_player_statistics] = ENTRIES(distributed_player_statistics, DISTRIBUTED_PLAYER_STATISTICS),
	[_distributed_message_inventories] = ENTRIES(distributed_inventory, DISTRIBUTED_INVENTORY),
	[_distributed_message_object_changes] = ENTRIES(distributed_object_change, DISTRIBUTED_OBJECT_CHANGE),
	[_distributed_message_object_states] = ENTRIES(distributed_object_state, DISTRIBUTED_OBJECT_STATE),
	[_distributed_message_game_state] = { _wire_game_state },
	[_distributed_message_objects_synchronized] = { _wire_nothing },
	[_distributed_message_client_ready] = { _wire_nothing },
	[_distributed_message_damage_events] = ENTRIES(distributed_damage_event, DISTRIBUTED_DAMAGE_EVENT),
	[_distributed_message_hit_reports] = ENTRIES(distributed_hit_report, DISTRIBUTED_HIT_REPORT),
	[_distributed_message_vehicle_prediction] = ENTRIES(distributed_object_state, DISTRIBUTED_OBJECT_STATE),
	[_distributed_message_pickups] = ENTRIES(distributed_pickup, DISTRIBUTED_PICKUP),
	[_distributed_message_player_inputs] = ENTRIES(distributed_player_input, DISTRIBUTED_PLAYER_INPUT),
	[_distributed_message_relayed_actions] = { _wire_actions },
	[_distributed_message_batch] = { _wire_batch },
	[_distributed_message_notice] = { _wire_nothing },
	[_distributed_message_client_identity] = { _wire_nothing },
	[_distributed_message_pings] = ENTRIES(distributed_player_ping, DISTRIBUTED_PLAYER_PING),
	/* a campaign for several */
	[_distributed_message_actor_states] = ENTRIES(distributed_actor_state, DISTRIBUTED_ACTOR_STATE),
	[_distributed_message_structure_bsp] = ENTRIES(distributed_structure_bsp, DISTRIBUTED_STRUCTURE_BSP),
	[_distributed_message_coop_presentation] = ENTRIES(distributed_coop_presentation, DISTRIBUTED_COOP_PRESENTATION),
	[_distributed_message_coop_device_groups] = ENTRIES(distributed_coop_device_group, DISTRIBUTED_COOP_DEVICE_GROUP),
	[_distributed_message_coop_object_names] = ENTRIES(distributed_coop_object_names, DISTRIBUTED_COOP_OBJECT_NAMES),
	[_distributed_message_coop_skip_vote] = { _wire_nothing },
	[_distributed_message_coop_events] = ENTRIES(distributed_coop_event, DISTRIBUTED_COOP_EVENT),
	[_distributed_message_coop_object_transforms] = ENTRIES(distributed_coop_object_transform, DISTRIBUTED_COOP_OBJECT_TRANSFORM),
	[_distributed_message_actor_damage] = ENTRIES(distributed_actor_damage, DISTRIBUTED_ACTOR_DAMAGE),
	[_distributed_message_coop_object_looks] = ENTRIES(distributed_coop_object_look, DISTRIBUTED_COOP_OBJECT_LOOK),
	[_distributed_message_damage_animations] = ENTRIES(distributed_damage_animation, DISTRIBUTED_DAMAGE_ANIMATION),
	[_distributed_message_coop_screen_effect] = ENTRIES(rasterizer_screen_effect_port_state, RASTERIZER_SCREEN_EFFECT_PORT_STATE),
	[_distributed_message_coop_device_states] = ENTRIES(distributed_coop_device_state, DISTRIBUTED_COOP_DEVICE_STATE),
	/* votes, the chat, the host's rules */
	[_distributed_message_votekick] = { _wire_nothing },
	[_distributed_message_votekick_status] = { _wire_nothing },
	[_distributed_message_chat_up] = { _wire_nothing },
	[_distributed_message_chat_down] = { _wire_nothing },
	[_distributed_message_chat_config] = { _wire_nothing },
	[_distributed_message_aim_assist_policy] = WHOLE(aim_assist_policy_message, AIM_ASSIST_POLICY_MESSAGE),
	[_distributed_message_shield_effects] = WHOLE(shield_effects_message, SHIELD_EFFECTS_MESSAGE),
	[_distributed_message_client_build] = { _wire_nothing },
	[_distributed_message_fire_origins] = ENTRIES(distributed_fire_origin, DISTRIBUTED_FIRE_ORIGIN),
	[_distributed_message_map_vote] = { _wire_nothing },
	[_distributed_message_map_vote_choice] = { _wire_nothing },
	[_distributed_message_checkpoint] = { _wire_nothing },
	[_distributed_message_vehicle_riding_map] = WHOLE(distributed_riding_map_message, DISTRIBUTED_RIDING_MAP_MESSAGE),
	/* (not known here, for a console has nothing of it: voices, maps handed
	from one machine to another, the Master Chief Collection's maps) */
};

/* ---------- private code */

/* (network_wire_units.inc's, too) */
byte *network_wire_numbers(byte *at, byte const *end, long width, long count)
{
	if (!at || end - at < width * count)
		return NULL;
	if (width == 1)
		return at + count;
	for (; count > 0; count--, at += width)
	{
		byte *first = at, *last = at + width - 1;

		for (; first < last; first++, last--)
		{
			byte kept = *first;

			*first = *last;
			*last = kept;
		}
	}
	return at;
}

/* a structure's numbers, by its row of the table */
static byte *runs_turn(byte *at, byte const *end, unsigned short const *runs)
{
	while (*runs)
	{
		if (*runs == WIRE_REPEAT)
		{
			unsigned short const *pairs = runs + 3;
			long again, pair;

			for (again = runs[1]; again > 0; again--)
			{
				for (pair = 0; pair < runs[2]; pair++)
					at = network_wire_numbers(at, end, pairs[2 * pair], pairs[2 * pair + 1]);
			}
			runs = pairs + 2 * runs[2];
		}
		else
		{
			at = network_wire_numbers(at, end, runs[0], runs[1]);
			runs += 2;
		}
	}
	return at;
}

/* the length before a message in a batch: turned, and what it says here */
static word length_turn(byte *at, boolean came)
{
	word length;

	if (came)
		network_wire_numbers(at, at + sizeof(length), sizeof(length), 1);
	memcpy(&length, at, sizeof(length));
	if (!came)
		network_wire_numbers(at, at + sizeof(length), sizeof(length), 1);
	return length;
}

/* whether the game is over, and the game type's own state
(game_engine_write_network_state): each has a size that no other has */
static void game_state_turn(byte *at, byte const *end)
{
	at = network_wire_numbers(at, end, 4, 1);
	if (!at)
		return;
	switch (end - at)
	{
	case WIRE_CTF_NETWORK_STATE_SIZE: runs_turn(at, end, wire_ctf_network_state); break;
	case WIRE_SLAYER_NETWORK_STATE_SIZE: runs_turn(at, end, wire_slayer_network_state); break;
	case WIRE_ODDBALL_NETWORK_STATE_SIZE: runs_turn(at, end, wire_oddball_network_state); break;
	case WIRE_KING_GLOBALS_SIZE: runs_turn(at, end, wire_king_globals); break;
	/* (several hills at once) */
	case WIRE_KING_GLOBALS_SIZE + WIRE_KING_EXTRA_HILLS_NETWORK_STATE_SIZE:
		runs_turn(runs_turn(at, end, wire_king_globals), end, wire_king_extra_hills_network_state); break;
	case WIRE_RACE_NETWORK_STATE_SIZE: runs_turn(at, end, wire_race_network_state); break;
	case WIRE_DISTRIBUTED_INFECTION_STATE_SIZE: runs_turn(at, end, wire_distributed_infection_state); break;
	case 0: break;
	default:
		{
			static boolean told;

			if (!told)
				platform_log("network: a game type's state of %ld bytes, which no game type here has: not turned", (long)(end - at));
			told = TRUE;
		}
	}
}

/* a message from its kind on, to its end */
static void body_turn(byte *at, byte const *end, boolean came)
{
	struct wire_kind const *kind;
	byte *entry = at + WIRE_ENTRIES;
	long index;

	if (end - at < WIRE_ENTRIES)
		return;
	kind = at[WIRE_KIND] < NUMBER_OF_DISTRIBUTED_MESSAGES ? &kinds[at[WIRE_KIND]] : &kinds[0];
	network_wire_numbers(at + WIRE_TIMES, end, 4, 2);
	switch (kind->way)
	{
	case _wire_nothing:
		break;
	case _wire_entries:
		for (index = 0; index < at[WIRE_COUNT] && entry; index++)
			entry = end - entry < kind->size ? NULL : runs_turn(entry, end, kind->runs);
		break;
	case _wire_units:
		for (index = 0; index < at[WIRE_COUNT]; index++)
			entry = network_wire_unit(entry, end);
		break;
	case _wire_actions:
		entry = network_wire_numbers(entry, end, 4, 1);
		for (index = 0; index < at[WIRE_COUNT]; index++)
			entry = network_wire_action(entry, end);
		break;
	case _wire_game_state:
		game_state_turn(entry, end);
		break;
	case _wire_batch:
		while (end - entry >= (long)sizeof(word))
		{
			word length = length_turn(entry, came);

			entry += sizeof(word);
			if (length > end - entry || length < WIRE_ENTRIES)
				break;
			body_turn(entry, entry + length, came);
			entry += length;
		}
		break;
	default:
		{
			static boolean told[256];

			if (!told[at[WIRE_KIND]])
				platform_log("network: messages of kind %d are not %s: this console has no use for them", at[WIRE_KIND], came ? "read" : "sent");
			told[at[WIRE_KIND]] = TRUE;
			at[WIRE_KIND] = 0;
		}
	}
}

/* ---------- public code */

void network_wire_message(void *message, word size, boolean came)
{
	body_turn((byte *)message + sizeof(message_header), (byte *)message + size, came);
}

boolean network_wire_packet_has_raw(short type)
{
	return type == _message_server_game_advertise || type == _message_server_begin_game;
}

void network_wire_packet(short type, void *structure, boolean came)
{
	if (type == _message_server_game_advertise)
		runs_turn(structure, (byte *)structure + WIRE_MESSAGE_SERVER_GAME_ADVERTISE_SIZE, wire_message_server_game_advertise);
	/* (the encoder sends the first two of its four bytes, which are the
	number's small half on a PC and its large one here) */
	if (type == _message_server_begin_game)
	{
		long whole;
		word half;

		if (came)
		{
			memcpy(&half, structure, sizeof(half));
			whole = half;
			memcpy(structure, &whole, sizeof(whole));
		}
		else
		{
			memcpy(&whole, structure, sizeof(whole));
			half = (word)whole;
			memcpy(structure, &half, sizeof(half));
		}
	}
}

void network_wire_settings(void *settings, boolean came)
{
	byte *const whole = settings, *const variant = whole + WIRE_NETWORK_GAME_VARIANT, *const end = whole + WIRE_NETWORK_GAME_SIZE;
	long engine;

	if (came)
		runs_turn(whole, end, wire_network_game);
	memcpy(&engine, whole + WIRE_NETWORK_GAME_ENGINE, sizeof(engine));
	/* (one place holds the options of whichever game type it is) */
	switch (engine)
	{
	case game_engine_ctf: runs_turn(variant, end, wire_ctf_variant); break;
	case game_engine_slayer: runs_turn(variant, end, wire_slayer_variant); break;
	case game_engine_oddball: runs_turn(variant, end, wire_oddball_variant); break;
	case game_engine_king: runs_turn(variant, end, wire_king_variant); break;
	case game_engine_race: runs_turn(variant, end, wire_race_variant); break;
	}
	if (!came)
		runs_turn(whole, end, wire_network_game);
}

#endif
