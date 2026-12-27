/* xbox360/network/names.h: a machine's address by its name, for a program that cannot wait: it asks, and asks again */
#ifndef NAMES_H
#define NAMES_H
#include <stdint.h>

/* 1: *address has it (the network's order); 0: the answer is on its way; -1: there is no such name, or nobody to ask. Asked for once, then kept for ten minutes; what was not found is asked for again
   after fifteen seconds */
int names_look(const char *host, uint32_t *address);
/* whenever the network has its turn (now: milliseconds) */
void names_turn(uint32_t now);
#endif
