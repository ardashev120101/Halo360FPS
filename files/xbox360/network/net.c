/* net.c: the network behind the doors: XAM's sockets, which are Winsock's (what they keep of it: libraries/xsdk/docs/HARDWARE.md, "Sockets reach the LAN and the internet when marked insecure", "XAM's sockets and loader").
   Each is marked as one that may speak to machines that are no Xbox, and made so that it never waits. */
#include <errno.h>
#include <string.h>
#include <time.h>

#include "xbox360/behind.h"
#include "xsdk/net.h"

/* (a host has a connection and packets for each of fifteen others; the kit reads this as the network starts. XAM's own would be 8 for packets) */
const XsdkNetworkLimits xsdk_network_limits = { .stream_sockets = 64, .datagram_sockets = 32, .receive_kb = 32, .send_kb = 32 };

enum { FAMILY = 2, STREAM = 1, PACKETS = 2, TCP = 6, UDP = 17, OF_SOCKETS = 0xFFFF, REUSE = 4, TO_EVERYBODY = 0x20, RECEIVE_ROOM = 0x1002, NOT_ONLY_XBOXES = 0x5801, AT_ONCE = 1 };
enum { NO_SOCKET = 10038, NO_ROOM = 10055, WOULD_WAIT = 10035, UNDER_WAY = 10036, REFUSED = 10022 };
static const uint32_t never_waits = 0x8004667E;   /* FIONBIO */
struct where { uint16_t family, port; uint32_t address; uint8_t nothing[8]; };

static struct { int32_t handle; bool used; } lines[DOOR_LINES];   /* (a handle of the system's may look like a number less than 0) */
static volatile bool began;

static int32_t why(void)
{
	const int32_t error = NetDll_WSAGetLastError();

	return error > 0 ? -error : -REFUSED;
}

static bool there(int32_t line) { return began && line >= 0 && line < DOOR_LINES && lines[line].used; }

static void option(int32_t handle, int32_t level, int32_t name, uint32_t value)
{
	NetDll_setsockopt(XNCALLER_TITLE, handle, level, name, &value, sizeof value);
}

/* a new one of the system's gets its number and its ways. (A caller's has the listening one's leave to speak to machines that are no Xbox already, and may refuse to hear of it again: the kit never says it there) */
static int32_t taken_in(int32_t handle, bool stream, bool a_callers)
{
	uint32_t yes = 1;
	int32_t i;

	for (i = 0; i < DOOR_LINES && lines[i].used; i++)
		;
	if (i == DOOR_LINES)
	{
		NetDll_closesocket(XNCALLER_TITLE, handle);
		return -NO_ROOM;
	}
	if ((!a_callers && NetDll_setsockopt(XNCALLER_TITLE, handle, OF_SOCKETS, NOT_ONLY_XBOXES, &yes, sizeof yes)) || NetDll_ioctlsocket(XNCALLER_TITLE, handle, never_waits, &yes))
	{
		const int32_t error = why();

		NetDll_closesocket(XNCALLER_TITLE, handle);
		return error;
	}
	if (stream)
		option(handle, TCP, AT_ONCE, 1);   /* (each tick's messages go at once) */
	else
	{
		option(handle, OF_SOCKETS, TO_EVERYBODY, 1);
		option(handle, OF_SOCKETS, RECEIVE_ROOM, 65536);
	}
	lines[i].handle = handle;
	lines[i].used = true;
	return i;
}

int32_t net_begins(void)
{
	uint32_t link;

	if (xsdk_net_link(&link))   /* (which starts it) */
	{
		errno = ENETDOWN;
		return -1;
	}
	__atomic_store_n(&began, true, __ATOMIC_RELEASE);
	return 0;
}

void behind_net_here(struct door_network *here)
{
	XNADDR own;

	memset(here, 0, sizeof *here);
	if (!began)
		return;
	here->cable = (uint8_t)(NetDll_XNetGetEthernetLinkStatus(XNCALLER_TITLE) & XSDK_NET_LINK_ACTIVE);
	if (!NetDll_XNetGetTitleXnAddr(XNCALLER_TITLE, &own))   /* (0: it is still getting one) */
		return;
	here->address = own.address;
	memcpy(here->card, own.ethernet, sizeof here->card);
}

int32_t behind_net_open(uint32_t stream)
{
	int32_t handle;

	if (!began)
		return -NO_SOCKET;
	handle = NetDll_socket(XNCALLER_TITLE, FAMILY, stream ? STREAM : PACKETS, stream ? TCP : UDP);
	return handle == -1 ? why() : taken_in(handle, stream != 0, false);
}

int32_t behind_net_close(int32_t line)
{
	if (!there(line))
		return -NO_SOCKET;
	lines[line].used = false;
	return NetDll_closesocket(XNCALLER_TITLE, lines[line].handle) ? why() : 0;
}

static int32_t own_port(int32_t line)
{
	struct where own = { 0 };
	int32_t length = sizeof own;

	return NetDll_getsockname(XNCALLER_TITLE, lines[line].handle, &own, &length) ? why() : own.port;
}

int32_t behind_net_bind(int32_t line, uint32_t port, uint32_t again)
{
	const struct where own = { .family = FAMILY, .port = (uint16_t)port };

	if (!there(line))
		return -NO_SOCKET;
	if (again)
		option(lines[line].handle, OF_SOCKETS, REUSE, 1);
	return NetDll_bind(XNCALLER_TITLE, lines[line].handle, &own, sizeof own) ? why() : own_port(line);
}

int32_t behind_net_connect(int32_t line, uint32_t address, uint32_t port)
{
	const struct where to = { .family = FAMILY, .port = (uint16_t)port, .address = address };

	if (!there(line))
		return -NO_SOCKET;
	if (NetDll_connect(XNCALLER_TITLE, lines[line].handle, &to, sizeof to))
	{
		const int32_t error = why();

		if (error != -WOULD_WAIT && error != -UNDER_WAY)
			return error;
	}
	return own_port(line);
}

int32_t behind_net_listen(int32_t line, uint32_t callers)
{
	return !there(line) ? -NO_SOCKET : NetDll_listen(XNCALLER_TITLE, lines[line].handle, (int32_t)callers) ? why() : 0;
}

int32_t behind_net_accept(int32_t line, uint32_t *address, uint32_t *port)
{
	struct where from = { 0 };
	int32_t length = sizeof from, handle;

	if (!there(line))
		return -NO_SOCKET;
	handle = NetDll_accept(XNCALLER_TITLE, lines[line].handle, &from, &length);
	if (handle == -1)
		return why();
	*address = from.address;
	*port = from.port;
	return taken_in(handle, true, true);
}

int32_t behind_net_send(int32_t line, const void *bytes, uint32_t length, uint32_t address, uint32_t port)
{
	const struct where to = { .family = FAMILY, .port = (uint16_t)port, .address = address };
	int32_t went;

	if (!there(line))
		return -NO_SOCKET;
	went = port ? NetDll_sendto(XNCALLER_TITLE, lines[line].handle, bytes, (int32_t)length, 0, &to, sizeof to) : NetDll_send(XNCALLER_TITLE, lines[line].handle, bytes, (int32_t)length, 0);
	return went < 0 ? why() : went;
}

int32_t behind_net_take(int32_t line, void *bytes, uint32_t room, uint32_t *address, uint32_t *port)
{
	struct where from = { 0 };
	int32_t length = sizeof from, came;

	if (!there(line))
		return -NO_SOCKET;
	came = address ? NetDll_recvfrom(XNCALLER_TITLE, lines[line].handle, bytes, (int32_t)room, 0, &from, &length) : NetDll_recv(XNCALLER_TITLE, lines[line].handle, bytes, (int32_t)room, 0);
	if (came < 0)
		return why();
	if (address)
	{
		*address = from.address;
		*port = from.port;
	}
	return came;
}

int32_t behind_net_last(int32_t line)
{
	return !there(line) ? -NO_SOCKET : NetDll_shutdown(XNCALLER_TITLE, lines[line].handle, 1) ? why() : 0;
}

int32_t behind_net_which(struct door_lines *ask)
{
	static const WSA_TIMEVAL now = { 0 };
	WSA_FD_SET sets[3] = { 0 };   /* DOOR_COMES, _GOES, _FAILED */
	uint32_t i, k, m;
	int32_t some = 0;

	for (i = 0; i < ask->count; i++)
		for (k = 0; k < 3; k++)
			if (ask->ask[i] >> k & 1 && there(ask->line[i]))
				sets[k].sockets[sets[k].count++] = lines[ask->line[i]].handle;
	memset(ask->is, 0, ask->count);
	if (!sets[0].count && !sets[1].count && !sets[2].count)
		return 0;
	if (NetDll_select(XNCALLER_TITLE, 0, &sets[0], &sets[1], &sets[2], &now) < 0)
		return why();
	for (i = 0; i < ask->count; i++)
	{
		for (k = 0; k < 3; k++)
			for (m = 0; m < sets[k].count; m++)
				if (there(ask->line[i]) && sets[k].sockets[m] == lines[ask->line[i]].handle)
					ask->is[i] |= (uint8_t)(1u << k);
		some += ask->is[i] != 0;
	}
	return some;
}

/* names, asked for and kept as xbox360/network/names.h says: ten minutes, and what was not found is asked for again after fifteen seconds */
int32_t behind_net_name(const char *host, uint32_t *address)
{
	enum { NAMES = 8, KEPT_MS = 600000, FAILED_MS = 15000 };
	static struct { char host[64]; XNDNS *asked; uint32_t address, at; bool known; } names[NAMES];
	struct timespec clock;
	uint32_t now;
	int i, oldest = -1;

	clock_gettime(CLOCK_MONOTONIC, &clock);
	now = (uint32_t)(clock.tv_sec * 1000 + clock.tv_nsec / 1000000);
	if (!began || !host[0] || strlen(host) >= sizeof names[0].host)
		return -1;
	for (i = 0; i < NAMES && strcmp(names[i].host, host); i++)
		if (!names[i].asked && (oldest < 0 || !names[i].host[0] || (names[oldest].host[0] && now - names[i].at > now - names[oldest].at)))
			oldest = i;
	if (i == NAMES)
	{
		if (oldest < 0)
			return -1;   /* (eight are being asked for at once: nobody does that) */
		i = oldest;
		memset(&names[i], 0, sizeof names[i]);
		strcpy(names[i].host, host);
	}
	if (names[i].asked && names[i].asked->status != UNDER_WAY)
	{
		names[i].known = names[i].asked->status == 0 && names[i].asked->count;
		names[i].address = names[i].known ? names[i].asked->addresses[0] : 0;
		names[i].at = now;
		NetDll_XNetDnsRelease(XNCALLER_TITLE, names[i].asked);
		names[i].asked = NULL;
	}
	else if (!names[i].asked && (!names[i].at || now - names[i].at > (names[i].known ? KEPT_MS : FAILED_MS)))
	{
		names[i].known = false;
		names[i].at = now ? now : 1;
		if (NetDll_XNetDnsLookup(XNCALLER_TITLE, names[i].host, 0, &names[i].asked) || !names[i].asked)
			names[i].asked = NULL;
	}
	if (names[i].known)
		*address = names[i].address;
	return names[i].known ? 1 : names[i].asked ? 0 : -1;
}
