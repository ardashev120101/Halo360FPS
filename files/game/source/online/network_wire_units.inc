/*
NETWORK_WIRE_UNITS.INC

Halo 360 FPS: the two kinds of entries whose length differs, turned into a PC's
order of bytes and back (network_wire.h). A part of network_distributed.c, at
its end: the bits that say what an entry holds are that file's own. Whoever
changes distributed_unit_state_write or distributed_relayed_action_write
changes these, too.
*/

#if defined(__BIG_ENDIAN__) || defined(HALO_WIRE_TEST)

/* a player's unit, as distributed_unit_state_write has it: its first three
bytes say what follows */
byte *network_wire_unit(byte *at, byte const *end)
{
	byte flags, parts;

	if (!at || end - at < 3)
		return NULL;
	flags = at[1];
	parts = at[2];
	at += 3;
	if (!TEST_FLAG(flags, _distributed_unit_alive_bit))
		return TEST_FLAG(parts, _distributed_unit_part_killer_bit) ? network_wire_numbers(at, end, 1, 1) : at;
	/* its number; the vehicle's and the seat's */
	at = network_wire_numbers(at, end, 4, 1);
	if (TEST_FLAG(parts, _distributed_unit_part_riding_bit))
		at = network_wire_numbers(network_wire_numbers(at, end, 4, 1), end, 2, 1);
	if (TEST_FLAG(flags, _distributed_unit_placed_bit))
	{
		/* where it is; its velocity and where it faces; its up */
		at = network_wire_numbers(network_wire_numbers(at, end, 4, 3), end, 2, 6);
		if (TEST_FLAG(parts, _distributed_unit_part_up_bit))
			at = network_wire_numbers(at, end, 2, 3);
		/* the deck it rides on (distributed_deck_put) */
		if (TEST_FLAG(parts, _distributed_unit_part_deck_bit))
		{
			at = network_wire_numbers(network_wire_numbers(at, end, 4, 1), end, 2, 1);
			at = network_wire_numbers(network_wire_numbers(at, end, 4, 3), end, 2, 3);
			at = network_wire_numbers(network_wire_numbers(at, end, 1, 2), end, 2, 1);
		}
	}
	if (TEST_FLAG(flags, _distributed_unit_predicted_bit))
		at = network_wire_numbers(at, end, 2, 1);
	/* health and shield; the damage they show; the powerups' times */
	at = network_wire_numbers(at, end, 2, 2);
	if (TEST_FLAG(parts, _distributed_unit_part_damage_bit))
		at = network_wire_numbers(at, end, 2, 4);
	if (TEST_FLAG(parts, _distributed_unit_part_powerups_bit))
		at = network_wire_numbers(at, end, 2, NUMBER_OF_PLAYER_POWERUPS);
	if (TEST_FLAG(parts, _distributed_unit_part_camouflage_bit))
		at = network_wire_numbers(at, end, 1, 2);
	if (TEST_FLAG(parts, _distributed_unit_part_scripted_pose_bit))
		at = network_wire_numbers(at, end, 2, 3 * NUMBER_OF_DISTRIBUTED_POSE_VECTORS);
	return at;
}

/* what a player presses, as distributed_relayed_action_write has it: who and
which of the steps before differ, three choices, where he looks, the sticks and
the trigger, the buttons of this step and of those that differ */
byte *network_wire_action(byte *at, byte const *end)
{
	byte parts;
	long step;

	if (!at || end - at < 2)
		return NULL;
	parts = at[1];
	at = network_wire_numbers(network_wire_numbers(at, end, 1, 5), end, 2, 2);
	at = network_wire_numbers(network_wire_numbers(at, end, 1, 3), end, 2, 1);
	for (step = 1; step < DISTRIBUTED_INPUT_HISTORY; step++)
	{
		if (TEST_FLAG(parts, step - 1))
			at = network_wire_numbers(at, end, 2, 1);
	}
	return at;
}

#endif
