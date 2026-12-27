/* sockets.h: the game's network calls on lwIP (2026-12-22). The names and what they promise are
   OpenCE's game/source/platform/system/posix.h, "sockets": each gives -1 when it fails, and posix_socket_last_error() Winsock's number for why. */
#ifndef SOCKETS_H
#define SOCKETS_H

int posix_socket_last_error(void);
int posix_socket(int family, int type, int protocol);
int posix_socket_close(int socket);
int posix_socket_bind(int socket, const void *address, int address_length);
int posix_socket_connect(int socket, const void *address, int address_length);
int posix_socket_listen(int socket, int backlog);
int posix_socket_accept(int socket, void *address, int *address_length);
int posix_socket_send(int socket, const void *buffer, int length, int flags);
int posix_socket_sendto(int socket, const void *buffer, int length, int flags, const void *address, int address_length);
int posix_socket_recv(int socket, void *buffer, int length, int flags);
int posix_socket_recvfrom(int socket, void *buffer, int length, int flags, void *address, int *address_length);
int posix_socket_shutdown(int socket, int how);
int posix_socket_set_nonblocking(int socket, int nonblocking);
int posix_socket_bytes_available(int socket, unsigned int *count);
int posix_socket_set_nodelay(int socket);
int posix_socket_setsockopt(int socket, int level, int name, const void *value, int length);
int posix_socket_getsockopt(int socket, int level, int name, void *value, int *length);
int posix_socket_getsockname(int socket, void *address, int *address_length);
int posix_socket_getpeername(int socket, void *address, int *address_length);
int posix_socket_select(int *read, int *read_count, int *write, int *write_count, int *error, int *error_count,
	int timeout_seconds, int timeout_microseconds, int infinite);
unsigned int posix_local_ipv4_address(void);
unsigned int posix_resolve_ipv4(const char *host);
int posix_resolving(const char *host);   /* that 0 only says that the answer has not come yet */

/* the internet: off until this says 1. Off: nothing goes to an address outside the home network, and no name is asked for */
void sockets_internet(int on);

/* what else has its turn whenever one of these calls looks at the network, a waiting one again and again: the tunnel of the internet games, which has no thread of its own and through which what is waited
   for may come. It may call all of these itself; that it is not called from inside itself is its own affair */
void sockets_turn(void (*turn)(void));

/* since the last call: packets come and gone, what did not fit and was left out, calls from a wrong thread, what the internet's being off kept back, sockets open */
struct sockets_counts { unsigned long packets_in, packets_out, bytes_in, bytes_out, left_out, refused, outside; unsigned int open, most_open; };
void sockets_counts(struct sockets_counts *counts);

/* what the program gives: a look at the network (what has arrived is taken, the timers run), a clock of milliseconds, a moment's rest while
   a call waits, and whether this thread may enter lwIP */
void sockets_look(void);
unsigned int sockets_now(void);
void sockets_rest(void);
int sockets_may_enter(void);

/* the network card's address, another one for every console. 0: no network yet */
int sockets_card(unsigned char address[6]);
#endif
