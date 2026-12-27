/*
XENON_NET.C (xsdk)

The network inside the Xbox's own system. The game's twenty calls (game/source/platform/system/posix.h, "sockets") are the same file as on libxenon, xbox360/network/sockets.c; below it, in lwIP's place, are the Xbox's own
sockets (xbox360/network/wire.c). Here is what sockets.c asks of its program.
*/
#include <stdint.h>

#include "xbox360/layer.h"

void xenon_thread_yield(void);   /* xenon_threads.c */
void xenon_thread_nap(void);
void network_poll(void);         /* wire.c */
void sockets_look(void);
void sockets_rest(void);
int sockets_may_enter(void);
int wire_card(unsigned char address[6]);

/* as on libxenon: the game's own thread alone, which stays on the first hardware thread */
int sockets_may_enter(void)
{
	uint32_t hardware;

	__asm__ volatile("mfspr %0, 1023" : "=r"(hardware));
	return hardware == 0;
}

void sockets_look(void) { network_poll(); }

unsigned int sockets_now(void)
{
	uint32_t upper, lower, again;

	do
	{
		__asm__ volatile("mftbu %0" : "=r"(upper));
		__asm__ volatile("mftbl %0" : "=r"(lower));
		__asm__ volatile("mftbu %0" : "=r"(again));
	}
	while (upper != again);
	return (unsigned int)(((unsigned long long)upper << 32 | lower) / 49875u);
}

void sockets_rest(void)
{
	xenon_thread_yield();
	xenon_thread_nap();
}

int sockets_card(unsigned char address[6]) { return wire_card(address); }
