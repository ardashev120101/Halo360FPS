/* wire.c (2026-12-25): the part of lwIP's interface that our network code uses, on the Xbox's own sockets (xbox360/door.h, "the network"). On libxenon lwIP has the network card to itself; inside the Xbox's own system
   the card is the system's. With this in lwIP's place xbox360/network/sockets.c, the twenty calls that the game's network is made of, is one file for both, and so is the shaders' line to the Mac (xbox360/graphics).

   As lwIP has it: one thread alone may come here. What arrives is handed over by the caller's own functions, and only from inside network_poll. A connection's record is gone before its error function is called. What is
   given to tcp_write is copied, and refused whole when it does not fit. lwIP's own pbuf.c and ip_addr.c are linked as they are. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <lwip/netif.h>
#include <lwip/tcp_impl.h>
#include <lwip/udp.h>
#include "sockets.h"
#include "names.h"
#include "wire.h"
#include "xbox360/door.h"

enum { OUT = 32768, WINDOW = 32768, PIECE = 8192, PACKETS_A_LOOK = 64, CLOSING_MS = 5000, REFUSED_MS = 3000 };

struct line
{
	union { struct tcp_pcb tcp; struct udp_pcb udp; } pcb;   /* (first: whoever has lwIP's record has this one) */
	int32_t number;                                          /* the door's; -1: none yet */
	unsigned char stream, closing, broken, dropped;
	unsigned char last_asked, last_sent, last_came;          /* a connection's two ends: ours is asked for, is said; theirs has come */
	uint32_t given;                                          /* handed over and not yet taken: no more than WINDOW */
	uint32_t first, waiting, sent;                           /* on its way out; and what went since the last look */
	uint32_t since;                                          /* when it began to connect, or to close */
	struct line *next;                                       /* the dropped ones */
	unsigned char *out;
};

static struct line *lines[DOOR_LINES], *dropped;
static struct netif own;
struct netif *netif_default = &own;
struct tcp_pcb *tcp_bound_pcbs, *tcp_tmp_pcb;                /* (sockets.c, stream_takes_port) */
void tcp_timer_needed(void) { }
/* (when memory is short lwIP's pbuf.c throws away what came out of its order and waits in the connections: nothing here) */
struct tcp_pcb *tcp_active_pcbs;
void tcp_segs_free(struct tcp_seg *segments) { (void)segments; }
static struct door_work begins;
static int begun;

/* ---------- the console on its home network */

int wire_begin(void)
{
	if (begun)
		return 1;
	begun = 1;
	begins.kind = DOOR_NET;
	door_give(&begins);
	return 1;
}

static int up(void)
{
	wire_begin();
	while (!begins.done)
		sockets_rest();
	__sync_synchronize();
	return begins.result >= 0;
}

/* the system says its address and not the network's mask. All that a home network's addresses are taken from is home here: none of it can be reached over the internet (xbox360/network/sockets.c, "outside"). A call to
   everybody by the network's own last address is the system's affair */
static uint32_t home_of(uint32_t address)
{
	const uint32_t first = address >> 24, second = address >> 16 & 0xFF;

	return first == 10 ? 0xFF000000u : first == 172 && second >= 16 && second < 32 ? 0xFFF00000u : (first == 192 && second == 168) || (first == 169 && second == 254) ? 0xFFFF0000u : 0xFFFFFF00u;
}

static void look_at_home(void)
{
	static uint32_t looked;
	const uint32_t now = sockets_now();
	struct door_network here;

	if (looked && own.ip_addr.addr && now - looked < 1000)
		return;
	looked = now ? now : 1;
	door_net_here(&here);
	if (here.address != ntohl(own.ip_addr.addr))
		printf("network: this console is %u.%u.%u.%u%s\n", (unsigned)(here.address >> 24), (unsigned)(here.address >> 16 & 255), (unsigned)(here.address >> 8 & 255), (unsigned)(here.address & 255),
			here.address ? "" : " (no address yet)");
	own.ip_addr.addr = htonl(here.address);
	own.netmask.addr = here.address ? htonl(home_of(here.address)) : 0;
	memcpy(own.hwaddr, here.card, sizeof(here.card));
	own.hwaddr_len = 6;
}

/* the network card's own address, another one for every console */
int wire_card(unsigned char address[6])
{
	if (!own.ip_addr.addr)
		return 0;
	memcpy(address, own.hwaddr, 6);
	return 1;
}

/* ---------- the lines */

static struct line *line_of(void *pcb) { return pcb; }

static struct line *line_new(int stream)
{
	struct line *l;
	int i;

	for (i = 0; i < DOOR_LINES && lines[i]; i++)
		;
	if (i == DOOR_LINES || !(l = calloc(1, sizeof(*l))))
		return NULL;
	if (stream && !(l->out = malloc(OUT)))
	{
		free(l);
		return NULL;
	}
	l->stream = (unsigned char)stream;
	l->number = -1;
	if (stream)
		l->pcb.tcp.snd_buf = OUT, l->pcb.tcp.mss = 1460;
	return lines[i] = l;
}

/* no longer among those that were given a place by hand (TCP_REG) */
static void unlisted(struct tcp_pcb *pcb)
{
	struct tcp_pcb **at;

	for (at = &tcp_bound_pcbs; *at; at = &(*at)->next)
		if (*at == pcb)
		{
			*at = pcb->next;
			break;
		}
	pcb->next = NULL;
}

/* it is gone for its user at once; its memory at the next look, for a look may be under way */
static void drop(struct line *l)
{
	int i;

	for (i = 0; i < DOOR_LINES; i++)
		if (lines[i] == l)
			lines[i] = NULL;
	if (l->number >= 0)
		door_net_close(l->number);
	l->number = -1;
	if (l->stream)
		unlisted(&l->pcb.tcp);
	l->dropped = 1;
	l->next = dropped;
	dropped = l;
}

static err_t error_of(int32_t why)
{
	switch (-why)
	{
	case 10048: return ERR_USE;
	case 10055: return ERR_MEM;
	case 10035: return ERR_WOULDBLOCK;
	case 10050: case 10051: case 10065: return ERR_RTE;
	case 10054: return ERR_RST;
	case 10056: return ERR_ISCONN;
	case 10057: return ERR_CONN;
	case 10060: return ERR_TIMEOUT;
	default: return ERR_VAL;
	}
}

/* its number, and the port that it was given by hand */
static err_t opened(struct line *l, uint32_t port, uint32_t again)
{
	int32_t number;

	if (l->number >= 0)
		return ERR_OK;
	if (!up())
		return ERR_RTE;
	number = door_net_open(l->stream);
	if (number < 0)
		return error_of(number);
	l->number = number;
	if (port)
	{
		const int32_t bound = door_net_bind(number, port, again);

		if (bound < 0)
		{
			door_net_close(number);
			l->number = -1;
			return error_of(bound);
		}
	}
	return ERR_OK;
}

static err_t bound(struct line *l, u16_t port, u16_t *has)
{
	err_t error = opened(l, 0, 0);
	int32_t got;

	if (error != ERR_OK)
		return error;
	got = door_net_bind(l->number, port, 0);
	if (got < 0)
	{
		door_net_close(l->number);
		l->number = -1;
		return error_of(got);
	}
	*has = (u16_t)got;
	return ERR_OK;
}

/* ---------- packets */

struct udp_pcb *udp_new(void)
{
	struct line *const l = line_new(0);

	return l ? &l->pcb.udp : NULL;
}

void udp_remove(struct udp_pcb *pcb) { drop(line_of(pcb)); }

void udp_recv(struct udp_pcb *pcb, udp_recv_fn function, void *argument)
{
	pcb->recv = function;
	pcb->recv_arg = argument;
}

err_t udp_bind(struct udp_pcb *pcb, ip_addr_t *address, u16_t port)
{
	pcb->local_ip = *address;
	return bound(line_of(pcb), port, &pcb->local_port);
}

err_t udp_connect(struct udp_pcb *pcb, ip_addr_t *address, u16_t port)
{
	if (!pcb->local_port)
	{
		const err_t error = bound(line_of(pcb), 0, &pcb->local_port);

		if (error != ERR_OK)
			return error;
	}
	pcb->remote_ip = *address;
	pcb->remote_port = port;
	pcb->flags |= UDP_FLAGS_CONNECTED;
	return ERR_OK;
}

err_t udp_sendto(struct udp_pcb *pcb, struct pbuf *p, ip_addr_t *address, u16_t port)
{
	struct line *const l = line_of(pcb);
	const void *bytes = p->payload;
	int32_t went;

	if (l->number < 0)
	{
		const err_t error = bound(l, 0, &pcb->local_port);

		if (error != ERR_OK)
			return error;
	}
	if (p->next)
	{
		static unsigned char whole[65536];

		pbuf_copy_partial(p, whole, p->tot_len, 0);
		bytes = whole;
	}
	went = door_net_send(l->number, bytes, p->tot_len, ntohl(address->addr), port);
	/* (no room at the moment: lost, as a packet may be) */
	return went >= 0 || went == -10035 ? ERR_OK : error_of(went);
}

static void packets(struct line *l)
{
	static unsigned char bytes[65536];
	struct udp_pcb *const pcb = &l->pcb.udp;
	int many;

	for (many = 0; many < PACKETS_A_LOOK && !l->dropped; many++)
	{
		uint32_t address = 0, port = 0;
		const int32_t came = door_net_take(l->number, bytes, sizeof(bytes), &address, &port);
		ip_addr_t from;
		struct pbuf *p;

		if (came == -10040 || came == -10054)   /* (one that was too long; nobody listens where one of ours went: a packet has no such news) */
			continue;
		if (came < 0)
			return;
		/* (what this console said to everybody has reached its own sockets already: sockets.c) */
		if (address == ntohl(own.ip_addr.addr))
			continue;
		from.addr = htonl(address);
		if ((pcb->flags & UDP_FLAGS_CONNECTED) && (from.addr != pcb->remote_ip.addr || port != pcb->remote_port))
			continue;
		p = pbuf_alloc(PBUF_RAW, (u16_t)came, PBUF_RAM);
		if (!p)
			return;
		pbuf_take(p, bytes, (u16_t)came);
		if (pcb->recv)
			pcb->recv(pcb->recv_arg, pcb, p, &from, (u16_t)port);
		else
			pbuf_free(p);
	}
}

/* ---------- connections */

struct tcp_pcb *tcp_new(void)
{
	struct line *const l = line_new(1);

	return l ? &l->pcb.tcp : NULL;
}

void tcp_arg(struct tcp_pcb *pcb, void *argument) { pcb->callback_arg = argument; }
void tcp_recv(struct tcp_pcb *pcb, tcp_recv_fn function) { pcb->recv = function; }
void tcp_sent(struct tcp_pcb *pcb, tcp_sent_fn function) { pcb->sent = function; }
void tcp_err(struct tcp_pcb *pcb, tcp_err_fn function) { pcb->errf = function; }
void tcp_accept(struct tcp_pcb *pcb, tcp_accept_fn function) { pcb->accept = function; }

err_t tcp_bind(struct tcp_pcb *pcb, ip_addr_t *address, u16_t port)
{
	if (pcb->state != CLOSED || pcb->local_port)
		return ERR_VAL;
	pcb->local_ip = *address;
	return bound(line_of(pcb), port, &pcb->local_port);
}

struct tcp_pcb *tcp_listen_with_backlog(struct tcp_pcb *pcb, u8_t callers)
{
	struct line *const l = line_of(pcb);

	unlisted(pcb);
	if (opened(l, pcb->local_port, 1) != ERR_OK || door_net_listen(l->number, callers < 16 ? 16 : callers) < 0)
		return NULL;
	pcb->state = LISTEN;
	return pcb;
}

err_t tcp_connect(struct tcp_pcb *pcb, ip_addr_t *address, u16_t port, tcp_connected_fn function)
{
	struct line *const l = line_of(pcb);
	int32_t here;
	err_t error;

	if (pcb->state != CLOSED)
		return ERR_ISCONN;
	unlisted(pcb);
	if ((error = opened(l, pcb->local_port, 1)) != ERR_OK)
		return error;
	here = door_net_connect(l->number, ntohl(address->addr), port);
	if (here < 0)
		return error_of(here);
	pcb->remote_ip = *address;
	pcb->remote_port = port;
	pcb->local_port = (u16_t)here;
	pcb->connected = function;
	pcb->state = SYN_SENT;
	l->since = sockets_now();
	return ERR_OK;
}

/* what waits goes as far as the system takes it; after it the word that no more comes. That it failed is told at the next look: who calls this has the record in his hands */
static void push(struct line *l)
{
	while (l->waiting && !l->broken)
	{
		const uint32_t at = l->first % OUT, part = l->waiting < OUT - at ? l->waiting : OUT - at;
		const int32_t went = door_net_send(l->number, l->out + at, part, 0, 0);

		if (went == -10035 || went == 0)
			return;
		if (went < 0)
		{
			l->broken = 1;
			return;
		}
		l->first += (uint32_t)went;
		l->waiting -= (uint32_t)went;
		l->sent += (uint32_t)went;
		l->pcb.tcp.snd_buf = (u16_t)(OUT - l->waiting);
	}
	if (l->last_asked && !l->last_sent && !l->broken)
	{
		l->last_sent = 1;
		door_net_last(l->number);
	}
}

err_t tcp_write(struct tcp_pcb *pcb, const void *bytes, u16_t length, u8_t flags)
{
	struct line *const l = line_of(pcb);
	const uint32_t at = (l->first + l->waiting) % OUT, part = length < OUT - at ? length : OUT - at;

	(void)flags;
	if ((pcb->state != ESTABLISHED && pcb->state != CLOSE_WAIT) || l->last_asked)
		return ERR_CONN;
	if (length > OUT - l->waiting)
		return ERR_MEM;
	memcpy(l->out + at, bytes, part);
	memcpy(l->out, (const unsigned char *)bytes + part, length - part);
	l->waiting += length;
	pcb->snd_buf = (u16_t)(OUT - l->waiting);
	return ERR_OK;
}

err_t tcp_output(struct tcp_pcb *pcb)
{
	push(line_of(pcb));
	return ERR_OK;
}

void tcp_recved(struct tcp_pcb *pcb, u16_t length)
{
	struct line *const l = line_of(pcb);

	l->given -= length < l->given ? length : l->given;
}

err_t tcp_shutdown(struct tcp_pcb *pcb, int no_more_in, int no_more_out)
{
	struct line *const l = line_of(pcb);

	if (no_more_in)
		pcb->recv = NULL;
	if (no_more_out)
	{
		l->last_asked = 1;
		push(l);
	}
	return ERR_OK;
}

/* the user is done with it: what waits still goes, what comes is handed to the function that was left (sockets.c throws it away), until the other side has said its last word too, or a time has passed */
err_t tcp_close(struct tcp_pcb *pcb)
{
	struct line *const l = line_of(pcb);

	if ((pcb->state != ESTABLISHED && pcb->state != CLOSE_WAIT) || l->broken)
	{
		drop(l);
		return ERR_OK;
	}
	l->closing = 1;
	l->last_asked = 1;
	l->since = sockets_now();
	push(l);
	return ERR_OK;
}

/* (lwIP tells the other side that it was cut off; XAM's sockets have no way to: it sees an ordinary end) */
void tcp_abort(struct tcp_pcb *pcb)
{
	const tcp_err_fn tell = pcb->errf;
	void *const to = pcb->callback_arg;

	drop(line_of(pcb));
	if (tell)
		tell(to, ERR_ABRT);
}

static void broke(struct line *l, err_t why)
{
	const tcp_err_fn tell = l->pcb.tcp.errf;
	void *const to = l->pcb.tcp.callback_arg;

	drop(l);
	if (tell)
		tell(to, why);
}

static void callers(struct line *l)
{
	struct tcp_pcb *const pcb = &l->pcb.tcp;

	while (!l->dropped)
	{
		uint32_t address, port;
		const int32_t number = door_net_accept(l->number, &address, &port);
		struct line *caller;

		if (number < 0)
			return;
		caller = line_new(1);
		if (!caller)
		{
			door_net_close(number);
			continue;
		}
		caller->number = number;
		caller->pcb.tcp.state = ESTABLISHED;
		caller->pcb.tcp.remote_ip.addr = htonl(address);
		caller->pcb.tcp.remote_port = (u16_t)port;
		caller->pcb.tcp.local_ip = own.ip_addr;
		caller->pcb.tcp.local_port = pcb->local_port;
		if (!pcb->accept || pcb->accept(pcb->callback_arg, &caller->pcb.tcp, ERR_OK) != ERR_OK)
			if (!caller->dropped)
				drop(caller);
	}
}

static void take(struct line *l)
{
	static unsigned char bytes[PIECE];
	struct tcp_pcb *const pcb = &l->pcb.tcp;

	while (!l->dropped && !l->last_came && l->given < WINDOW)
	{
		const int32_t came = door_net_take(l->number, bytes, PIECE, NULL, NULL);
		struct pbuf *p;

		if (came == -10035)
			return;
		if (came < 0)
		{
			broke(l, ERR_RST);
			return;
		}
		if (came == 0)
		{
			l->last_came = 1;
			pcb->state = CLOSE_WAIT;
			if (pcb->recv)
				pcb->recv(pcb->callback_arg, pcb, NULL, ERR_OK);
			return;
		}
		p = pbuf_alloc(PBUF_RAW, (u16_t)came, PBUF_RAM);
		if (!p)
		{
			broke(l, ERR_MEM);
			return;
		}
		pbuf_take(p, bytes, (u16_t)came);
		l->given += (uint32_t)came;
		if (pcb->recv)
			pcb->recv(pcb->callback_arg, pcb, p, ERR_OK);
		else
		{
			tcp_recved(pcb, p->tot_len);
			pbuf_free(p);
		}
	}
}

/* ---------- a look at the network */

static uint8_t wanted(const struct line *l)
{
	const enum tcp_state state = l->pcb.tcp.state;

	if (l->number < 0)
		return 0;
	if (!l->stream || state == LISTEN)
		return DOOR_COMES;
	if (state == SYN_SENT)
		return DOOR_GOES | DOOR_FAILED;
	if (state != ESTABLISHED && state != CLOSE_WAIT)
		return 0;
	return (uint8_t)((l->last_came || l->given >= WINDOW ? 0 : DOOR_COMES) | (l->waiting ? DOOR_GOES : 0));
}

static void happened(struct line *l, uint8_t is)
{
	struct tcp_pcb *const pcb = &l->pcb.tcp;

	if (!l->stream)
		packets(l);
	else if (pcb->state == LISTEN)
		callers(l);
	else if (pcb->state == SYN_SENT)
	{
		if (is & DOOR_FAILED)
		{
			broke(l, sockets_now() - l->since < REFUSED_MS ? ERR_RST : ERR_ABRT);   /* (nobody listens there; nobody is there) */
			return;
		}
		pcb->state = ESTABLISHED;
		pcb->local_ip = own.ip_addr;
		if (pcb->connected)
			pcb->connected(pcb->callback_arg, pcb, ERR_OK);
	}
	else
	{
		if (is & DOOR_GOES)
			push(l);
		if (is & DOOR_COMES)
			take(l);
	}
}

void network_poll(void)
{
	static struct door_lines ask;
	struct line *asked[DOOR_LINES], *l;
	uint32_t i;

	while (dropped)
	{
		l = dropped;
		dropped = l->next;
		free(l->out);
		free(l);
	}
	if (!begun || !begins.done || begins.result < 0)
		return;
	look_at_home();
	for (i = ask.count = 0; i < DOOR_LINES; i++)
		if (lines[i] && (ask.ask[ask.count] = wanted(lines[i])) != 0)
		{
			ask.line[ask.count] = lines[i]->number;
			asked[ask.count++] = lines[i];
		}
	if (ask.count && door_net_which(&ask) < 0)
		/* (one line that the system does not know any more spoils the answer for all: then each is looked at as if it had something, which costs a call and finds nothing. Whether one is connected by now only the answer tells) */
		for (i = 0; i < ask.count; i++)
			ask.is[i] = asked[i]->stream && asked[i]->pcb.tcp.state == SYN_SENT ? 0 : ask.ask[i];
	for (i = 0; i < ask.count; i++)
		if (ask.is[i] && !asked[i]->dropped)
			happened(asked[i], ask.is[i]);
	for (i = 0; i < DOOR_LINES; i++)
	{
		if (!(l = lines[i]) || !l->stream)
			continue;
		if (l->broken)
			broke(l, ERR_RST);
		else if (l->closing && ((l->last_sent && l->last_came) || sockets_now() - l->since > CLOSING_MS))
			drop(l);
		else if (l->sent && l->pcb.tcp.sent)
		{
			const uint32_t went = l->sent;

			l->sent = 0;
			l->pcb.tcp.sent(l->pcb.tcp.callback_arg, &l->pcb.tcp, (u16_t)went);
		}
	}
}

/* ---------- names (xbox360/network/names.h), which the system looks up */

int names_look(const char *host, uint32_t *address)
{
	uint32_t is = 0;
	const int found = host && begun && begins.done ? (int)door_net_name(host, &is) : -1;

	if (found == 1)
		*address = htonl(is);
	return found;
}
void names_turn(uint32_t now) { (void)now; }
