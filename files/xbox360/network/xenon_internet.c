/*
XENON_INTERNET.C

Halo 360 FPS (2026-12-24): the play over the internet on the console, as a guest. The tunnel, the brokers and
the lists are OpenCE's own (game/source/platform/network/p2p.c, p2p_signal.c, p2p_lobby.c, p2p_crypto.c, as a guest has them); what they do without is in p2p_guest.c.

One thread may enter the network, the first hardware thread's (xbox360/network/sockets.c), so the tunnel has no thread of its own: its
turn is made here, some hundred times a second, where the game's waits look at the network anyway, and by the socket layer while one of its calls waits: what
it waits for may come through the tunnel. A packet costs it a twentieth of a millisecond, a key's agreement one or two, which only a join asks for.

Off is held below all this, in the socket layer: with the internet off no socket reaches an address outside the home network, and no name is asked for.
*/

#include "xbox360/layer.h"
#include "xenon_internet.h"
#include "xenon_date.h"

#include <stdlib.h>
#include <string.h>

/* (xbox360/network/sockets.c, and game/source/platform/network/p2p.h) */
void p2p_service(void);
void xnet_internet_begin(void);     /* game/source/platform/network/xnet.c */

static int on = -1;                /* -1: the setting has not been looked at */

void xenon_internet_set(int wanted)
{
	on = wanted != 0;
	sockets_internet(on);
	sockets_turn(on ? xenon_internet_turn : NULL);
	/* (the game's own start of the network does this, too, but only then: it may have been off. A second time it does nothing) */
	if (on)
		xnet_internet_begin();
}

int xenon_internet_is_on(void)
{
	if (on < 0)
	{
		const char *setting = getenv("HALO_NET_ONLINE");   /* (xenon_run.c: "false", unless the drive's xenon.txt says otherwise) */

		xenon_internet_set(setting && !strcmp(setting, "true"));
	}
	return on;
}

void xenon_internet_turn(void)
{
	static int inside;

	/* (not from inside itself: a socket's call may wait, and waits come here) */
	if (inside || !xenon_internet_is_on())
		return;
	inside = 1;
	xenon_date_turn();
	p2p_service();
	inside = 0;
}
