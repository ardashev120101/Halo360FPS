/*
P2P_GUEST.C

Halo 360 FPS: what a guest's set of internet play goes without
(P2P_GUEST_ONLY, p2p_internal.h: the Xbox 360), in the place of the files it
leaves out: players in web browsers (p2p_webrtc.c, posix_dtls.c), a router
asked to forward a port (posix_upnp.c), Discord (p2p_discord.c,
player_link.c), a master server's look at a host (server_master.c), another
copy of the game on this machine and links in a browser (posix_net.c), the
master servers' own list (master_list.c). Each says "none of that here", in
the way its caller looks at. A guest on a server whose port is open needs none
of them.
*/

#include "platform/system/platform.h"
#include "p2p_internal.h"

#ifdef P2P_GUEST_ONLY

#include "log_address.h"
#include "player_link.h"
#include "platform/system/posix.h"
#include "server_master.h"

#include <stdio.h>
#include <string.h>

/* ---------- web browsers: this machine's addresses are told, no WebRTC */

int p2p_webrtc_ready(void)
{
	return 1;
}

int p2p_webrtc_describe(const unsigned char *identifier, int proven, struct p2p_webrtc *local,
	struct p2p_candidate *candidates, int maximum_count)
{
	(void)identifier, (void)proven;
	memset(local, 0, sizeof(*local));   /* (_p2p_webrtc_none) */
	return p2p_local_candidates(candidates, maximum_count);
}

void p2p_webrtc_new_request(void)
{
}

int p2p_webrtc_offered(int connection, int peer, const unsigned char *secret, const struct p2p_webrtc *remote,
	const struct p2p_candidate *candidates, int count, int is_host)
{
	(void)connection, (void)peer, (void)secret, (void)remote, (void)candidates, (void)count, (void)is_host;
	return -1;
}

void p2p_webrtc_close(int connection)
{
	(void)connection;
}

void p2p_webrtc_send(int connection, const void *packet, int size)
{
	(void)connection, (void)packet, (void)size;
}

int p2p_webrtc_received(const unsigned char *packet, int size, unsigned long address, unsigned short port)
{
	(void)packet, (void)size, (void)address, (void)port;
	return 0;
}

int p2p_webrtc_update(void)
{
	return 0;
}

/* ---------- a router's port */

int posix_upnp_forward_udp(unsigned short port, unsigned short preferred_port, posix_ulong *external_address,
	unsigned short *external_port, char *error, int error_size)
{
	(void)port, (void)preferred_port, (void)external_address, (void)external_port;
	snprintf(error, (size_t)error_size, "not on this machine");
	return 0;
}

void posix_upnp_stop_forwarding_udp(unsigned short external_port)
{
	(void)external_port;
}

void posix_upnp_cancel(void)
{
}

/* ---------- Discord */

void p2p_discord_update(void)
{
}

void p2p_discord_user(char *id, int id_size, char *name, int name_size)
{
	if (id_size > 0)
		id[0] = 0;
	if (name_size > 0)
		name[0] = 0;
}

void p2p_discord_sanitize(char *destination, int size, const char *source, int name)
{
	(void)source, (void)name;
	if (size > 0)
		destination[0] = 0;
}

void p2p_discord_set_hosting(const char *secret, int player_count, int maximum_player_count)
{
	(void)secret, (void)player_count, (void)maximum_player_count;
}

int player_link_needed_master(void)
{
	return -1;
}

void player_link_binding(const unsigned char *secret, unsigned char *binding)
{
	(void)secret;
	memset(binding, 0, 32);
}

/* ---------- another copy of the game that an invite is handed over to, and
links that a browser opens the game with */

int posix_user_secret(unsigned char *secret, int size)
{
	(void)secret, (void)size;
	return 0;                      /* (so p2p.c opens no socket for that) */
}

int posix_register_url_scheme(const char *scheme, const char *description)
{
	(void)scheme, (void)description;
	return 0;
}

/* ---------- the master servers' list (master_list.c), which comes over
HTTPS: the brokers' alone is asked (network.listings). Weak: a test has the
real one beside this */

__attribute__((weak)) void master_list_browse(int on)
{
	(void)on;
}

__attribute__((weak)) void master_list_refresh(void)
{
}

/* ---------- a master server's look at a host, and what a host tells it */

void server_master_changed(void)
{
}

int server_master_probe(const unsigned char *data, int size, unsigned long address, unsigned char *answer,
	int *answer_size)
{
	(void)data, (void)size, (void)address, (void)answer, (void)answer_size;
	return 0;
}

#endif
