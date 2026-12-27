/* wire.h: lwIP's calls on the Xbox's own sockets (wire.c). Beside them, as libxenon's network.h has it: */
#ifndef CONSOLE_XSDK_WIRE_H
#define CONSOLE_XSDK_WIRE_H
int wire_begin(void);        /* once, early: the system's network starts, and nobody waits for it */
void network_poll(void);     /* what has arrived is handed over */
int wire_card(unsigned char address[6]);
#endif
