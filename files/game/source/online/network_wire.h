/*
NETWORK_WIRE.H

Halo 360 FPS: a PC's order of bytes for what the game sends as it lies in
memory, so that an Xbox 360 and a PC play in one game (2026-12-24, a player: "ability to join OpenCE
games").

The Xbox 360's processor has a number's large end first, a PC's the small end.
Most of what the game sends goes out as it lies in memory: the messages in
play (network_distributed.h) and a few raw pieces of the lobby's. A PC cannot
be told, so here is the one place where a console turns each number of a whole
message round, just before it leaves and just after it has come. The game
between the two knows nothing of it. (What the lobby's encoder writes number
by number has the large end first on every machine: NETWORK_ORDER_IS_OURS,
memory/byte_swapping.h.)

How wide the numbers of each message are, in order, is in
network_wire_table.inc, which the compiler makes from the structures
themselves (its test makes it
anew and compares). By hand, in network_wire.c, are only the entries whose
length differs.

On a PC all of it is nothing.
*/

#ifndef __NETWORK_WIRE_H
#define __NETWORK_WIRE_H

/* (GET_MESSAGE_TYPE of a message in play: distributed_fill_header) */
enum { NETWORK_WIRE_IN_PLAY = 2 };

#if defined(__BIG_ENDIAN__) || defined(HALO_WIRE_TEST)

/* a whole message in play, its two bytes of header before it: as it leaves
(came FALSE), as it has come (TRUE). A kind that the table does not know
becomes kind 0, which no machine reads */
void network_wire_message(void *message, word size, boolean came);

/* the raw pieces of a lobby message's structure, of its type
(network_messages.h): before it is encoded, after it is decoded */
void network_wire_packet(short type, void *structure, boolean came);
boolean network_wire_packet_has_raw(short type);

/* the game's settings, whole (struct network_game): before they are cut into
pieces, after they are put together */
void network_wire_settings(void *settings, boolean came);

/* (within: so many numbers of a width turned where they lie, and the entries
whose length differs, network_wire_units.inc. Each gives back what comes after
them, or NULL when they are not all there) */
byte *network_wire_numbers(byte *at, byte const *end, long width, long count);
byte *network_wire_unit(byte *at, byte const *end);
byte *network_wire_action(byte *at, byte const *end);

#else

#define network_wire_message(message, size, came) ((void)0)
#define network_wire_packet(type, structure, came) ((void)0)
#define network_wire_packet_has_raw(type) FALSE
#define network_wire_settings(settings, came) ((void)0)

#endif

#endif
