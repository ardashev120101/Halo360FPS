/* sockets.c: the twenty calls the game's network is made of, on lwIP's own (sockets.h, 2026-12-22).

   - One thread: the game asks from its own, the first hardware thread's, and that is the one that may enter lwIP on the console (two at once
     crashed it). So there is no lock; a call from another thread is refused, counted and said once.
   - What arrives is taken by sockets_look() (network_poll), which the game's waits call as well, and lwIP then calls the functions here whose names
     end in _came, _went or _made: they only put things into the socket's record. A call that finds nothing looks once itself, once a millisecond at the
     most; one that is to wait looks, rests and looks again, to its limit.
   - To this machine itself (its own address, 127.x) nothing goes over the wire, which would lose it: lwIP is built without that. It is
     put into the other socket's record here. A broadcast reaches this machine's own sockets too, as on a PC. A game's host joins its own game that way.
   - UDP packets are copied out of lwIP's buffers, which are the network driver's too: 256 may wait for a socket; more are left out and counted. */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <lwip/netif.h>
#include <lwip/tcp_impl.h>
#include <lwip/udp.h>
#include "sockets.h"
#include "names.h"

#define ENDS 48
#define FIRST_NUMBER 16                  /* (a small number that strays in is no socket) */
#define PACKETS 256u
#define CALLERS 16                       /* connections made to a listening socket and not taken yet */
#define LOCAL_BYTES 65536u               /* on their way between two sockets of this machine */
#define FIRST_LOCAL_PORT 52000u          /* (lwIP gives 4096 to 32767 and 49152 up to its own) */

enum { STREAM = 1, PACKET = 2 };         /* SOCK_STREAM, SOCK_DGRAM */
enum { FRESH, LISTENS, CONNECTS, CONNECTED, BROKEN };

enum { E_FAULT = 10014, E_INVALID = 10022, E_TOO_MANY = 10024, E_WOULD_BLOCK = 10035, E_NO_SOCKET = 10009, E_WHERE_TO = 10039, E_TOO_LONG = 10040,
	E_NO_OPTION = 10042, E_NOT_FOR_THIS = 10045, E_FAMILY = 10047, E_IN_USE = 10048, E_NO_ADDRESS = 10049, E_UNREACHABLE = 10051, E_RESET = 10054,
	E_NO_ROOM = 10055, E_IS_CONNECTED = 10056, E_NOT_CONNECTED = 10057, E_TIMED_OUT = 10060, E_REFUSED = 10061 };
#define LEVEL_SOCKET 0xffff
enum { O_REUSE = 0x0004, O_KEEP_ALIVE = 0x0008, O_BROADCAST = 0x0020, O_LINGER = 0x0080, O_SEND_ROOM = 0x1001, O_RECEIVE_ROOM = 0x1002,
	O_ERROR = 0x1007, O_TYPE = 0x1008 };
#define FLAG_PEEK 2

struct where { uint16_t family, port; uint32_t address; uint8_t nothing[8]; };   /* sockaddr_in: port and address in the network's order */
struct packet { unsigned char *bytes; uint32_t address; uint16_t length, port; };  /* address in the network's order, port in ours */
struct end
{
	unsigned char used, kind, state, waits, reuse, sent_last, gone;   /* sent_last: it will send no more; gone: the other side will not */
	int error;                           /* what went wrong by itself and nobody has asked for yet (SO_ERROR) */
	struct tcp_pcb *tcp;
	struct udp_pcb *udp;
	int other;                           /* the socket at the other end, on this machine; -1: none */
	uint32_t to, here;                   /* the other side's address and its own, in the network's order; 0: none */
	uint16_t to_port, port;
	struct pbuf *came;                   /* a stream: what has arrived ... */
	uint32_t taken;                      /* ... and how much of its beginning the game has */
	struct packet *packets;
	unsigned int first, count;
	short callers[CALLERS];
	unsigned int caller_count;
	int send_room, receive_room;         /* as asked for: lwIP's own are fixed */
};

static struct end ends[ENDS];
static int last_error, said_thread;
static uint16_t next_port = FIRST_LOCAL_PORT;
static uint32_t looked_at;
static struct sockets_counts counts;

static int fail(int error)
{
	last_error = error;
	return -1;
}

static int succeed(int result)
{
	last_error = 0;
	return result;
}

int posix_socket_last_error(void) { return last_error; }

static int may_enter(void)
{
	if (sockets_may_enter())
		return 1;
	if (!said_thread++)
		printf("sockets: FAULT: called from another thread than the game's: refused\n");
	counts.refused++;
	return 0;
}

static struct end *end_of(int number)
{
	struct end *e = number >= FIRST_NUMBER && number < FIRST_NUMBER + ENDS ? &ends[number - FIRST_NUMBER] : NULL;

	if (!may_enter() || !e || !e->used)
	{
		fail(E_NO_SOCKET);
		return NULL;
	}
	return e;
}

static int number_of(const struct end *e) { return FIRST_NUMBER + (int)(e - ends); }

static struct end *end_new(int kind)
{
	struct end *e;

	for (e = ends; e < ends + ENDS && e->used; e++)
		;
	if (e == ends + ENDS)
		return NULL;
	memset(e, 0, sizeof(*e));
	e->used = 1;
	e->kind = (unsigned char)kind;
	e->waits = 1;
	e->other = -1;
	e->send_room = e->receive_room = 8192;
	if (++counts.open > counts.most_open)
		counts.most_open = counts.open;
	return e;
}

static void (*others_turn)(void);
void sockets_turn(void (*turn)(void)) { others_turn = turn; }

/* what has arrived, now and not at the next of the game's waits */
static void look(void)
{
	const uint32_t now = sockets_now();

	if (now == looked_at)
		return;
	looked_at = now;
	sockets_look();
#if LWIP_DNS
	names_turn(now);
#endif
	if (others_turn)
		others_turn();
}

static int error_of(err_t error)
{
	switch (error)
	{
	case ERR_OK: return 0;
	case ERR_MEM: case ERR_BUF: return E_NO_ROOM;
	case ERR_TIMEOUT: return E_TIMED_OUT;
	case ERR_RTE: return E_UNREACHABLE;
	case ERR_WOULDBLOCK: return E_WOULD_BLOCK;
	case ERR_USE: return E_IN_USE;
	case ERR_ISCONN: return E_IS_CONNECTED;
	case ERR_ABRT: case ERR_RST: case ERR_CLSD: return E_RESET;
	case ERR_CONN: return E_NOT_CONNECTED;
	default: return E_INVALID;
	}
}

static uint32_t own_address(void) { return netif_default ? netif_default->ip_addr.addr : 0; }
static int is_ours(uint32_t address) { return (ntohl(address) >> 24) == 127 || (address && address == own_address()); }

static int is_broadcast(uint32_t address)
{
	return address == 0xFFFFFFFFu || (netif_default && netif_default->netmask.addr && netif_default->netmask.addr != 0xFFFFFFFFu &&
		(address & netif_default->netmask.addr) == (netif_default->ip_addr.addr & netif_default->netmask.addr) &&
		(address | netif_default->netmask.addr) == 0xFFFFFFFFu);
}

/* the game turns every address and port round before it hands them over, whatever the processor (transport_endpoint_winsock.c's SWAP4 and SWAP2, xnet.c's htonl): the
   network's order on a PC, the wrong way round on this one. So where the game's meets lwIP's: nothing on a PC, turned round here, both ways */
static uint32_t turned32(uint32_t value) { return htonl(__builtin_bswap32(value)); }
static uint16_t turned16(uint16_t value) { return htons((uint16_t)(value << 8 | value >> 8)); }

static int where_to(const void *address, int length, struct where *w)
{
	if (!address || length < (int)sizeof(*w))
		return E_FAULT;
	memcpy(w, address, sizeof(*w));
	w->address = turned32(w->address);
	w->port = turned16(w->port);
	return w->family == 2 ? 0 : E_FAMILY;
}

/* the internet, off until the program says otherwise. Off: nothing goes to an address outside the home network, whoever in the program asks for it (2026-12-24: "ability to toggle / disable
   internet games, which is OFF by default, but enabled for LAN") */
static int internet, said_outside;

void sockets_internet(int on) { internet = on; }

static int outside(uint32_t address)
{
	const uint32_t mask = netif_default ? netif_default->netmask.addr : 0;
	const struct ip_addr shown = { address };

	if (internet || is_ours(address) || is_broadcast(address) || (mask && !((address ^ own_address()) & mask)))
		return 0;
	counts.outside++;
	if (!said_outside++)
		printf("sockets: the internet is off: nothing goes to %s\n", ipaddr_ntoa(&shown));
	return 1;
}

static void where_from(void *address, int *length, uint32_t from, uint16_t port)
{
	struct where w;

	if (!address || !length)
		return;
	memset(&w, 0, sizeof(w));
	w.family = 2;
	w.port = turned16(htons(port));
	w.address = turned32(from);
	memcpy(address, &w, *length < (int)sizeof(w) ? (size_t)*length : sizeof(w));
	*length = (int)sizeof(w);
}

/* ---------- what lwIP and the sockets of this machine put into a record */

static void packet_into(struct end *e, const struct pbuf *from, const void *bytes, unsigned int length, uint32_t address, uint16_t port)
{
	struct packet *p;

	if (e->count == PACKETS || length > 0xFFFFu)
	{
		counts.left_out++;
		return;
	}
	p = &e->packets[(e->first + e->count) % PACKETS];
	p->bytes = malloc(length ? length : 1);
	if (!p->bytes)
	{
		counts.left_out++;
		return;
	}
	if (from)
		pbuf_copy_partial((struct pbuf *)from, p->bytes, (u16_t)length, 0);
	else
		memcpy(p->bytes, bytes, length);
	p->length = (uint16_t)length;
	p->address = address;
	p->port = port;
	e->count++;
	counts.packets_in++;
	counts.bytes_in += length;
}

static void packet_came(void *argument, struct udp_pcb *pcb, struct pbuf *p, struct ip_addr *from, u16_t port)
{
	(void)pcb;
	if (!p)
		return;
	if (argument)
		packet_into(argument, p, NULL, p->tot_len, from->addr, port);
	pbuf_free(p);
}

/* the other side sent this, or (NULL) will send no more. What the game has not taken stays outside the window: it is told of when it is read */
static err_t stream_came(void *argument, struct tcp_pcb *pcb, struct pbuf *p, err_t error)
{
	struct end *e = argument;

	(void)error;
	if (!e)
	{
		if (p)
		{
			tcp_recved(pcb, p->tot_len);
			pbuf_free(p);
		}
		return ERR_OK;
	}
	if (!p)
	{
		e->gone = 1;
		return ERR_OK;
	}
	counts.packets_in++;
	counts.bytes_in += p->tot_len;
	if (e->came)
		pbuf_cat(e->came, p);
	else
		e->came = p;
	return ERR_OK;
}

/* lwIP has given the connection up: its record is gone already */
static void stream_went(void *argument, err_t error)
{
	struct end *e = argument;

	if (!e)
		return;
	e->tcp = NULL;
	e->error = e->state == CONNECTS ? (error == ERR_RST ? E_REFUSED : E_TIMED_OUT) : error == ERR_ABRT ? E_TIMED_OUT : E_RESET;
	e->state = BROKEN;
}

static err_t stream_made(void *argument, struct tcp_pcb *pcb, err_t error)
{
	struct end *e = argument;

	(void)pcb;
	(void)error;
	if (e)
		e->state = CONNECTED;
	return ERR_OK;
}

static void stream_calls(struct end *e)
{
	tcp_arg(e->tcp, e);
	tcp_recv(e->tcp, stream_came);
	tcp_err(e->tcp, stream_went);
	/* (each tick's messages go at once) */
	tcp_nagle_disable(e->tcp);
}

static err_t caller_came(void *argument, struct tcp_pcb *pcb, err_t error)
{
	struct end *const l = argument;
	struct end *e;

	if (error != ERR_OK || !l || l->caller_count == CALLERS || !(e = end_new(STREAM)))
	{
		counts.left_out++;
		return ERR_MEM;                  /* (lwIP resets it) */
	}
	e->tcp = pcb;
	e->state = CONNECTED;
	e->to = pcb->remote_ip.addr;
	e->to_port = pcb->remote_port;
	e->here = pcb->local_ip.addr;
	e->port = pcb->local_port;
	stream_calls(e);
	l->callers[l->caller_count++] = (short)number_of(e);
	return ERR_OK;
}

/* ---------- opening and closing */

int posix_socket(int family, int type, int protocol)
{
	struct end *e;

	(void)protocol;
	if (!may_enter())
		return fail(E_NO_SOCKET);
	if (family != 2)
		return fail(E_FAMILY);
	if (type != STREAM && type != PACKET)
		return fail(E_NOT_FOR_THIS);
	e = end_new(type);
	if (!e)
		return fail(E_TOO_MANY);
	if (type == PACKET)
	{
		e->packets = calloc(PACKETS, sizeof(*e->packets));
		e->udp = e->packets ? udp_new() : NULL;
		if (!e->udp)
		{
			posix_socket_close(number_of(e));
			return fail(E_NO_ROOM);
		}
		udp_recv(e->udp, packet_came, e);
	}
	return succeed(number_of(e));
}

/* the connection is let go: what is still to be sent goes, unless the game left something unread (lwIP then resets, as a PC does) */
static void stream_drop(struct end *e)
{
	struct tcp_pcb *const pcb = e->tcp;

	if (e->other >= 0)
	{
		struct end *const o = &ends[e->other];

		o->other = -1;
		o->gone = 1;
		if (e->came)
		{
			o->state = BROKEN;
			o->error = E_RESET;
		}
	}
	e->tcp = NULL;
	if (!pcb)
		return;
	if (e->state == LISTENS)
	{
		tcp_arg(pcb, NULL);
		tcp_accept(pcb, NULL);
		tcp_close(pcb);
		return;
	}
	tcp_arg(pcb, NULL);
	tcp_err(pcb, NULL);
	if (e->came)
	{
		tcp_recv(pcb, NULL);
		tcp_abort(pcb);
		return;
	}
	/* (what comes after this is taken and thrown away: stream_came without a record) */
	tcp_recv(pcb, stream_came);
	if (tcp_close(pcb) != ERR_OK)
		tcp_abort(pcb);
}

int posix_socket_close(int socket)
{
	struct end *e = end_of(socket);
	unsigned int n;

	if (!e)
		return -1;
	for (n = 0; n < e->caller_count; n++)
		posix_socket_close(e->callers[n]);
	if (e->kind == STREAM)
		stream_drop(e);
	if (e->came)
		pbuf_free(e->came);
	if (e->udp)
		udp_remove(e->udp);
	for (n = 0; n < e->count; n++)
		free(e->packets[(e->first + n) % PACKETS].bytes);
	free(e->packets);
	memset(e, 0, sizeof(*e));
	counts.open--;
	return succeed(0);
}

/* whether a socket of this machine that lwIP knows nothing of has the port */
static int port_taken(int kind, uint16_t port)
{
	const struct end *e;

	for (e = ends; e < ends + ENDS; e++)
		if (e->used && e->kind == kind && e->port == port && e->state != CONNECTED)
			return 1;
	return 0;
}

/* tcp_bind for a socket that said SO_REUSEADDR, as Linux takes it: what is left of the last game's connections (closing on a bad network, or only
   waiting for their time to pass) does not hold the port; lwIP keeps them apart by the other side's address. lwIP has this too, but libxenon is
   built without it. port_taken has looked for sockets of the game's */
static err_t stream_takes_port(struct tcp_pcb *tcp, ip_addr_t *own, uint16_t port)
{
	if (tcp->state != CLOSED || tcp->local_port)
		return ERR_VAL;
	tcp->local_ip = *own;
	tcp->local_port = port;
	TCP_REG(&tcp_bound_pcbs, tcp);
	return ERR_OK;
}

static uint16_t local_port(int kind)
{
	do
		next_port = next_port >= 65000u ? FIRST_LOCAL_PORT : (uint16_t)(next_port + 1u);
	while (port_taken(kind, next_port));
	return next_port;
}

/* a stream's own record of lwIP's, made when there is something for it to do */
static int stream_record(struct end *e)
{
	if (e->tcp)
		return 0;
	e->tcp = tcp_new();
	if (!e->tcp)
		return E_NO_ROOM;
	stream_calls(e);
	return 0;
}

int posix_socket_bind(int socket, const void *address, int address_length)
{
	struct end *e = end_of(socket);
	struct ip_addr own = { 0 };
	struct where w;
	err_t result;
	int error;

	if (!e)
		return -1;
	if ((error = where_to(address, address_length, &w)) != 0)
		return fail(error);
	if (e->port || e->state != FRESH)
		return fail(E_INVALID);
	if (w.address && !is_ours(w.address))
		return fail(E_NO_ADDRESS);
	/* (127.x: bound to every address, reached by that one from here alone) */
	own.addr = (ntohl(w.address) >> 24) == 127 ? 0 : w.address;
	if (e->kind == STREAM)
	{
		if ((error = stream_record(e)) != 0)
			return fail(error);
		if (w.port && port_taken(STREAM, ntohs(w.port)))
			return fail(E_IN_USE);
		result = w.port && e->reuse ? stream_takes_port(e->tcp, &own, ntohs(w.port)) : tcp_bind(e->tcp, &own, ntohs(w.port));
		if (result == ERR_OK)
			e->port = e->tcp->local_port;
	}
	else
	{
		if (w.port && port_taken(PACKET, ntohs(w.port)))
			return fail(E_IN_USE);
		result = udp_bind(e->udp, &own, ntohs(w.port));
		if (result == ERR_OK)
			e->port = e->udp->local_port;
	}
	if (result != ERR_OK)
		return fail(error_of(result));
	e->here = w.address;
	return succeed(0);
}

int posix_socket_listen(int socket, int backlog)
{
	struct end *e = end_of(socket);
	struct tcp_pcb *listening;

	(void)backlog;
	if (!e)
		return -1;
	if (e->kind != STREAM)
		return fail(E_NOT_FOR_THIS);
	if (e->state == LISTENS)
		return succeed(0);
	if (e->state != FRESH || !e->port)
		return fail(E_INVALID);
	/* (lwIP makes a smaller record of it and gives the old one back) */
	listening = tcp_listen(e->tcp);
	if (!listening)
		return fail(E_NO_ROOM);
	e->tcp = listening;
	e->state = LISTENS;
	tcp_arg(listening, e);
	tcp_accept(listening, caller_came);
	return succeed(0);
}

int posix_socket_accept(int socket, void *address, int *address_length)
{
	struct end *e = end_of(socket), *caller;
	int number;

	if (!e)
		return -1;
	if (e->state != LISTENS)
		return fail(E_INVALID);
	while (!e->caller_count)
	{
		look();
		if (e->caller_count)
			break;
		if (!e->waits)
			return fail(E_WOULD_BLOCK);
		sockets_rest();
	}
	number = e->callers[0];
	memmove(e->callers, e->callers + 1, --e->caller_count * sizeof(e->callers[0]));
	caller = &ends[number - FIRST_NUMBER];
	where_from(address, address_length, caller->to, caller->to_port);
	return succeed(number);
}

/* a connection to a socket of this machine: made at once, as on a PC */
static int stream_connect_here(struct end *e, const struct where *w)
{
	struct end *l, *caller;

	for (l = ends; l < ends + ENDS; l++)
		if (l->used && l->kind == STREAM && l->state == LISTENS && l->port == ntohs(w->port))
			break;
	if (l == ends + ENDS || l->caller_count == CALLERS || !(caller = end_new(STREAM)))
		return fail(E_REFUSED);
	if (!e->port)
		e->port = local_port(STREAM);
	if (e->tcp)
	{
		tcp_arg(e->tcp, NULL);
		tcp_close(e->tcp);
		e->tcp = NULL;
	}
	e->to = e->here = caller->to = caller->here = w->address;
	e->to_port = caller->port = l->port;
	caller->to_port = e->port;
	e->state = caller->state = CONNECTED;
	e->other = (int)(caller - ends);
	caller->other = (int)(e - ends);
	l->callers[l->caller_count++] = (short)number_of(caller);
	return succeed(0);
}

int posix_socket_connect(int socket, const void *address, int address_length)
{
	struct end *e = end_of(socket);
	struct ip_addr to = { 0 };
	struct where w;
	err_t result;
	int error;

	if (!e)
		return -1;
	if ((error = where_to(address, address_length, &w)) != 0)
		return fail(error);
	to.addr = w.address;
	if (w.address && outside(w.address))
		return fail(E_UNREACHABLE);
	if (e->kind == PACKET)
	{
		result = udp_connect(e->udp, &to, ntohs(w.port));
		if (result != ERR_OK)
			return fail(error_of(result));
		e->port = e->udp->local_port;
		e->to = w.address;
		e->to_port = ntohs(w.port);
		e->state = CONNECTED;
		return succeed(0);
	}
	if (e->state == CONNECTED)
		return fail(E_IS_CONNECTED);
	if (e->state != FRESH)
		return fail(E_INVALID);
	if (!w.address || !w.port)
		return fail(E_NO_ADDRESS);
	if (is_ours(w.address))
		return stream_connect_here(e, &w);
	if ((error = stream_record(e)) != 0)
		return fail(error);
	result = tcp_connect(e->tcp, &to, ntohs(w.port), stream_made);
	if (result != ERR_OK)
		return fail(error_of(result));
	e->state = CONNECTS;
	e->to = w.address;
	e->to_port = ntohs(w.port);
	e->port = e->tcp->local_port;
	if (!e->waits)
		return fail(E_WOULD_BLOCK);
	while (e->state == CONNECTS)
	{
		sockets_rest();
		look();
	}
	if (e->state != CONNECTED)
	{
		error = e->error;
		e->error = 0;
		return fail(error);
	}
	return succeed(0);
}

/* ---------- sending */

int posix_socket_send(int socket, const void *buffer, int length, int flags)
{
	struct end *e = end_of(socket);
	unsigned int room;
	err_t result;

	(void)flags;
	if (!e)
		return -1;
	if (length < 0 || (!buffer && length))
		return fail(E_FAULT);
	if (e->kind == PACKET)
	{
		struct where w;
		int size = sizeof(w);

		if (e->state != CONNECTED)
			return fail(E_NOT_CONNECTED);
		where_from(&w, &size, e->to, e->to_port);
		return posix_socket_sendto(socket, buffer, length, flags, &w, size);
	}
	if (e->state != CONNECTED || e->sent_last)      /* (cut off, never connected, shut: the one answer Linux has for them) */
		return fail(E_RESET);
	if (!length)
		return succeed(0);
	for (;;)
	{
		if (e->other >= 0)
		{
			struct end *const o = &ends[e->other];
			const uint32_t held = o->came ? o->came->tot_len - o->taken : 0;

			room = held < LOCAL_BYTES ? LOCAL_BYTES - held : 0;
			/* (a pbuf and a chain of them count in 16 bits) */
			if (o->came && room + o->came->tot_len > 0xFFFFu)
				room = o->came->tot_len < 0xFFFFu ? 0xFFFFu - o->came->tot_len : 0;
		}
		else if (e->tcp)
			room = tcp_sndbuf(e->tcp);
		else
			return fail(E_RESET);        /* (the other socket of this machine is closed) */
		if (room > (unsigned int)length)
			room = (unsigned int)length;
		if (room > 8192u)
			room = 8192u;
		if (room && e->other >= 0)
		{
			struct pbuf *p = pbuf_alloc(PBUF_RAW, (u16_t)room, PBUF_RAM);

			if (p)
			{
				pbuf_take(p, buffer, (u16_t)room);
				stream_came(&ends[e->other], NULL, p, ERR_OK);
				break;
			}
		}
		else
			/* (lwIP may have room for the bytes and none for its records of them: then fewer) */
			for (result = ERR_MEM; room; room /= 2u)
			{
				result = tcp_write(e->tcp, buffer, (u16_t)room, TCP_WRITE_FLAG_COPY);
				if (result == ERR_OK)
				{
					tcp_output(e->tcp);
					break;
				}
				if (result != ERR_MEM)
					return fail(error_of(result));
			}
		if (room && e->other < 0)
			break;
		look();
		if (e->state == BROKEN)
			return fail(E_RESET);
		if (!e->waits)
			return fail(E_WOULD_BLOCK);
		sockets_rest();
	}
	counts.packets_out++;
	counts.bytes_out += room;
	return succeed((int)room);
}

int posix_socket_sendto(int socket, const void *buffer, int length, int flags, const void *address, int address_length)
{
	struct end *e = end_of(socket), *o;
	struct ip_addr to = { 0 };
	struct where w;
	int error, everybody;
	err_t result = ERR_OK;

	if (!e)
		return -1;
	if (e->kind == STREAM)
		return posix_socket_send(socket, buffer, length, flags);
	if (!address)
		return e->state == CONNECTED ? posix_socket_send(socket, buffer, length, flags) : fail(E_WHERE_TO);
	if ((error = where_to(address, address_length, &w)) != 0)
		return fail(error);
	if (length < 0 || (!buffer && length))
		return fail(E_FAULT);
	if (length > 65507)
		return fail(E_TOO_LONG);
	if (!w.port || !w.address)
		return fail(E_NO_ADDRESS);
	if (outside(w.address))
		return fail(E_UNREACHABLE);
	if (!e->port)
	{
		udp_bind(e->udp, IP_ADDR_ANY, 0);
		e->port = e->udp->local_port;
	}
	everybody = is_broadcast(w.address);
	to.addr = w.address;
	/* the sockets of this machine that hear it */
	if (everybody || is_ours(w.address))
		for (o = ends; o < ends + ENDS; o++)
			if (o->used && o->kind == PACKET && o->port == ntohs(w.port) && (o->state != CONNECTED || (o->to == (everybody ? own_address() : w.address) && o->to_port == e->port)))
				packet_into(o, NULL, buffer, (unsigned int)length, everybody ? own_address() : w.address, e->port);
	if (everybody || !is_ours(w.address))
	{
		struct pbuf *p = pbuf_alloc(PBUF_TRANSPORT, (u16_t)length, PBUF_RAM);

		if (!p)
			return fail(E_NO_ROOM);
		if (length)
			pbuf_take(p, buffer, (u16_t)length);
		result = udp_sendto(e->udp, p, &to, ntohs(w.port));
		pbuf_free(p);
	}
	if (result != ERR_OK)
		return fail(error_of(result));
	counts.packets_out++;
	counts.bytes_out += (unsigned int)length;
	return succeed(length);
}

/* ---------- receiving */

static int stream_receive(struct end *e, void *buffer, unsigned int length, int peek)
{
	const unsigned int there = e->came->tot_len - e->taken, took = there < length ? there : length;

	pbuf_copy_partial(e->came, buffer, (u16_t)took, (u16_t)e->taken);
	if (peek)
		return (int)took;
	e->taken += took;
	/* the buffers read to their end go back */
	while (e->came && e->taken >= e->came->len)
	{
		struct pbuf *const first = e->came, *const rest = first->next;

		e->taken -= first->len;
		first->next = NULL;
		first->tot_len = first->len;
		pbuf_free(first);
		e->came = rest;
		if (!rest)
			break;
	}
	if (e->tcp && took)
		tcp_recved(e->tcp, (u16_t)took);
	return (int)took;
}

int posix_socket_recvfrom(int socket, void *buffer, int length, int flags, void *address, int *address_length)
{
	struct end *e = end_of(socket);

	if (!e)
		return -1;
	if (length < 0 || (!buffer && length))
		return fail(E_FAULT);
	for (;;)
	{
		if (e->kind == PACKET)
		{
			if (e->count)
			{
				struct packet *const p = &e->packets[e->first];
				const int whole = p->length, fits = whole <= length;

				memcpy(buffer, p->bytes, (size_t)(fits ? whole : length));
				where_from(address, address_length, p->address, p->port);
				if (!(flags & FLAG_PEEK))
				{
					free(p->bytes);
					p->bytes = NULL;
					e->first = (e->first + 1u) % PACKETS;
					e->count--;
				}
				/* (a packet larger than the buffer: its start, and Winsock's error, which the game goes by) */
				return fits ? succeed(whole) : fail(E_TOO_LONG);
			}
			if (!e->port)
				return fail(E_INVALID);
		}
		else
		{
			if (e->came)
			{
				if (address && address_length)
					*address_length = 0;
				return succeed(length ? stream_receive(e, buffer, (unsigned int)length, flags & FLAG_PEEK) : 0);
			}
			if (e->state == BROKEN)
			{
				/* (once why, then as closed) */
				const int why = e->error;

				e->error = 0;
				return why ? fail(why) : succeed(0);
			}
			if (e->gone)
				return succeed(0);
			if (e->state != CONNECTED)
				return fail(E_NOT_CONNECTED);
		}
		look();
		if (e->kind == PACKET ? e->count != 0 : e->came || e->gone || e->state == BROKEN)
			continue;
		if (!e->waits)
			return fail(E_WOULD_BLOCK);
		sockets_rest();
	}
}

int posix_socket_recv(int socket, void *buffer, int length, int flags)
{
	return posix_socket_recvfrom(socket, buffer, length, flags, NULL, NULL);
}

/* ---------- the rest */

int posix_socket_shutdown(int socket, int how)
{
	struct end *e = end_of(socket);

	if (!e)
		return -1;
	if (e->kind != STREAM || e->state != CONNECTED)
		return fail(E_NOT_CONNECTED);
	if (how != 0)
	{
		if (!e->sent_last)
		{
			if (e->other >= 0)
				ends[e->other].gone = 1;
			else if (e->tcp)
				tcp_shutdown(e->tcp, 0, 1);
		}
		e->sent_last = 1;
	}
	if (how != 1)
	{
		if (e->came)
		{
			if (e->tcp)
				tcp_recved(e->tcp, (u16_t)(e->came->tot_len - e->taken));
			pbuf_free(e->came);
		}
		e->came = NULL;
		e->taken = 0;
		e->gone = 1;
	}
	return succeed(0);
}

int posix_socket_set_nonblocking(int socket, int nonblocking)
{
	struct end *e = end_of(socket);

	if (!e)
		return -1;
	e->waits = !nonblocking;
	return succeed(0);
}

int posix_socket_set_nodelay(int socket) { return end_of(socket) ? succeed(0) : -1; }   /* (stream_calls: always so) */

int posix_socket_bytes_available(int socket, unsigned int *available)
{
	struct end *e = end_of(socket);

	if (!e)
		return -1;
	look();
	*available = e->kind == PACKET ? (e->count ? e->packets[e->first].length : 0) : e->came ? e->came->tot_len - e->taken : 0;
	return succeed(0);
}

int posix_socket_setsockopt(int socket, int level, int name, const void *value, int length)
{
	struct end *e = end_of(socket);
	int number = 0;

	if (!e)
		return -1;
	if (!value || length < (int)sizeof(number))
		return fail(E_FAULT);
	memcpy(&number, value, sizeof(number));
	if (level == LEVEL_SOCKET && name == O_REUSE)
		e->reuse = number != 0;
	else if (level == LEVEL_SOCKET && name == O_SEND_ROOM)
		e->send_room = number;
	else if (level == LEVEL_SOCKET && name == O_RECEIVE_ROOM)
		e->receive_room = number;
	/* (broadcasts always go; keeping alive and lingering are not needed on one network) */
	return succeed(0);
}

int posix_socket_getsockopt(int socket, int level, int name, void *value, int *length)
{
	struct end *e = end_of(socket);
	int number;

	if (!e)
		return -1;
	if (!value || !length || *length < (int)sizeof(number))
		return fail(E_FAULT);
	if (level != LEVEL_SOCKET)
		return fail(E_NO_OPTION);
	switch (name)
	{
	case O_REUSE: number = e->reuse; break;
	case O_SEND_ROOM: number = e->send_room; break;
	case O_RECEIVE_ROOM: number = e->receive_room; break;
	case O_ERROR: number = e->error; e->error = 0; break;
	case O_TYPE: number = e->kind; break;
	case O_KEEP_ALIVE: case O_LINGER: number = 0; break;
	case O_BROADCAST: number = 1; break;
	default: return fail(E_NO_OPTION);
	}
	memcpy(value, &number, sizeof(number));
	*length = (int)sizeof(number);
	return succeed(0);
}

int posix_socket_getsockname(int socket, void *address, int *address_length)
{
	struct end *e = end_of(socket);

	if (!e)
		return -1;
	where_from(address, address_length, e->here ? e->here : e->state == CONNECTED && e->tcp ? e->tcp->local_ip.addr : 0, e->port);
	return succeed(0);
}

int posix_socket_getpeername(int socket, void *address, int *address_length)
{
	struct end *e = end_of(socket);

	if (!e)
		return -1;
	if (e->state != CONNECTED)
		return fail(E_NOT_CONNECTED);
	where_from(address, address_length, e->to, e->to_port);
	return succeed(0);
}

enum { READS = 1, WRITES = 2, FAILED = 4 };
static int ready(const struct end *e)
{
	int is = 0;

	if (e->kind == PACKET)
		return (e->count ? READS : 0) | WRITES;
	if (e->state == LISTENS)
		return e->caller_count ? READS : 0;
	if (e->came || e->gone || e->state == BROKEN)
		is |= READS;
	if (e->error)
		is |= FAILED;
	/* (one whose connection failed is not writeable, as Winsock has it: the game takes that for connected) */
	else if (e->state == BROKEN)
		is |= WRITES;
	else if (e->state == CONNECTED && (e->other >= 0 ? !ends[e->other].came || ends[e->other].came->tot_len - ends[e->other].taken < LOCAL_BYTES / 2u :
		e->tcp ? tcp_sndbuf(e->tcp) > 0 && tcp_sndqueuelen(e->tcp) < TCP_SND_QUEUELEN : 1))
		is |= WRITES;
	return is;
}

int posix_socket_select(int *read, int *read_count, int *write, int *write_count, int *error, int *error_count,
	int timeout_seconds, int timeout_microseconds, int infinite)
{
	int *const lists[3] = { read_count ? read : NULL, write_count ? write : NULL, error_count ? error : NULL };
	int *const list_counts[3] = { read_count, write_count, error_count };
	const uint32_t began = sockets_now();
	const long long limit = (long long)timeout_seconds * 1000 + ((long long)timeout_microseconds + 999) / 1000;
	int list, index, result;

	for (;;)
	{
		result = 0;
		look();
		for (list = 0; list < 3; list++)
			for (index = 0; lists[list] && index < *list_counts[list]; index++)
			{
				const struct end *e;

				/* (one not made yet, INVALID_SOCKET: never ready, and no fault, as with Linux's poll. The game has its spare ends in the set) */
				if (lists[list][index] < 0)
					continue;
				if (!(e = end_of(lists[list][index])))
					return -1;           /* (as select fails on a number that is no socket) */
				result += ready(e) >> list & 1;
			}
		if (result || (!infinite && (long long)(uint32_t)(sockets_now() - began) >= limit))
			break;
		sockets_rest();
	}
	for (list = 0; list < 3; list++)
	{
		int kept = 0;

		for (index = 0; lists[list] && index < *list_counts[list]; index++)
			if (lists[list][index] >= 0 && ready(&ends[lists[list][index] - FIRST_NUMBER]) >> list & 1)
				lists[list][kept++] = lists[list][index];
		if (lists[list])
			*list_counts[list] = kept;
	}
	/* (with nothing ready the last error stays: after a connect under way still "would block", which the game goes by) */
	if (result)
		last_error = 0;
	return result;
}

unsigned int posix_local_ipv4_address(void) { return turned32(own_address()); }

/* an address in figures, or a name, whose answer nobody waits for: 0 then says "not yet" (posix_resolving) or "no such name" */
unsigned int posix_resolve_ipv4(const char *host)
{
	ip_addr_t address;

	if (host && ipaddr_aton(host, &address))
		return turned32(address.addr);
#if LWIP_DNS
	look();
	/* (with the internet off no name is asked for either) */
	if (host && internet && may_enter() && names_look(host, &address.addr) == 1)
		return turned32(address.addr);
#endif
	return 0;
}

int posix_resolving(const char *host)
{
#if LWIP_DNS
	uint32_t address;

	return host && internet && names_look(host, &address) == 0;
#else
	(void)host;
	return 0;
#endif
}

void sockets_counts(struct sockets_counts *out)
{
	const unsigned int open = counts.open;

	*out = counts;
	memset(&counts, 0, sizeof(counts));
	counts.open = counts.most_open = open;
}
