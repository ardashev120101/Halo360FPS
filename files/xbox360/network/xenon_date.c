/*
XENON_DATE.C

Halo 360 FPS (2026-12-24): the true date. The lists of internet games are signed and good for minutes only
(p2p_lobby.c, master_list.c), and an Xbox's clock may stand years behind: it begins at 2001-11-15 when its battery has been empty. So a server of the
time is asked, one packet there and one back (SNTP, RFC 4330), and the difference to the Xbox's clock is kept in memory. The clock itself is not touched.

Asked again every two seconds until somebody answers, another of the names each time, and after a minute every half minute. HALO_NET_TIME: a server of
one's own, a name or an address, in the place of the three (a home network without the internet, the tests). Whoever could forge the answer
could make an old list look fresh, no more: what is in a list stays signed.
*/

#include "xenon_date.h"

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "xbox360/layer.h"

/* (xbox360/network/sockets.c; the game's words for a socket and an address, game/source/platform/system/posix.h) */
int posix_socket(int family, int type, int protocol);
int posix_socket_close(int socket);
int posix_socket_set_nonblocking(int socket, int nonblocking);
int posix_socket_sendto(int socket, const void *buffer, int length, int flags, const void *address, int address_length);
int posix_socket_recvfrom(int socket, void *buffer, int length, int flags, void *address, int *address_length);
unsigned int posix_resolve_ipv4(const char *host);
int posix_resolving(const char *host);

struct where { unsigned short family, port; unsigned int address; unsigned char nothing[8]; };

#define SINCE_1900 2208988800u     /* the seconds from 1900 to 1970 */
#define NAMES 3
static const char *const names[NAMES] = { "pool.ntp.org", "time.google.com", "time.cloudflare.com" };

static const char *name_of(int which)
{
	const char *own = getenv("HALO_NET_TIME");

	return own && *own ? own : names[which];
}

static struct
{
	long long difference;
	int known, socket, tries, name;
	unsigned int asked, begun;
	uint32_t question[2];          /* what the answer has to bring back */
} date = { .socket = -1 };

long long p2p_date(void)
{
	return (long long)time(NULL) + date.difference;
}

static uint32_t word_of(const unsigned char *bytes)
{
	return (uint32_t)bytes[0] << 24 | (uint32_t)bytes[1] << 16 | (uint32_t)bytes[2] << 8 | bytes[3];
}

/* 1: asked; 0: not yet, or no such name */
static int ask(void)
{
	extern void posix_random_bytes(void *buffer, unsigned int size);
	unsigned char packet[48] = { 0x23 };   /* (version 4, a client) */
	struct where to;
	unsigned int address = posix_resolve_ipv4(name_of(date.name));

	if (!address)
		return 0;
	if (date.socket < 0)
	{
		if ((date.socket = posix_socket(2, 2, 0)) < 0)
			return 0;
		posix_socket_set_nonblocking(date.socket, 1);
	}
	memset(&to, 0, sizeof(to));
	to.family = 2;
	to.port = (unsigned short)(123 << 8);   /* (as the game holds a port: turned, whatever the processor) */
	to.address = address;
	posix_random_bytes(date.question, sizeof(date.question));
	memcpy(packet + 40, date.question, sizeof(date.question));
	return posix_socket_sendto(date.socket, packet, sizeof(packet), 0, &to, sizeof(to)) == (int)sizeof(packet);
}

static void look(void)
{
	unsigned char packet[68];
	struct where from;
	int length = sizeof(from), size;

	while (date.socket >= 0 && !date.known && (size = posix_socket_recvfrom(date.socket, packet, sizeof(packet), 0, &from, &length)) > 0)
	{
		const uint32_t seconds = size >= 48 ? word_of(packet + 40) : 0;
		long long now;

		length = sizeof(from);
		/* (a server's answer to this very question, from one that knows the time itself) */
		if (size < 48 || (packet[0] & 7) != 4 || packet[1] == 0 || packet[1] > 15 || !seconds || memcmp(packet + 24, date.question, 8))
			continue;
		/* (the count begins again in 2036: a small number is after that) */
		now = (long long)seconds - SINCE_1900 + (seconds & 0x80000000u ? 0 : 0x100000000ll);
		date.difference = now - (long long)time(NULL);
		date.known = 1;
		printf("xenon: the date: %s says %lld, the Xbox's clock is %lld seconds %s\n", name_of(date.name), now,
			date.difference < 0 ? -date.difference : date.difference, date.difference < 0 ? "ahead" : "behind");
	}
	if (date.known)
		posix_socket_close(date.socket), date.socket = -1;
}

int xenon_date_turn(void)
{
	const unsigned int now = sockets_now();

	if (date.known)
		return 1;
	look();
	if (date.known)
		return 1;
	if (!date.tries)
		date.begun = now;
	if (date.tries && now - date.asked < (now - date.begun > 60000u ? 30000u : 2000u))
		return 0;
	if (!ask() && posix_resolving(name_of(date.name)))
		return 0;                  /* (its address is being looked up: the next turn) */
	date.asked = now;
	date.tries++;
	date.name = (date.name + (date.tries > 1)) % NAMES;
	return 0;
}
