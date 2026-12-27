/* What the parts of this library have of each other. Not for a program. */
#pragma once
#include "pads.h"
#include "pads_clock.h"

extern struct pads_program pads_program;                                          /* pads_bus.c */
extern unsigned long pads_states, pads_asked;                                     /* states taken over, and times the program asked for an axis */
void pads_take(int place, const struct controller_data_s *state, int gone);       /* pads.c: a controller has reported; gone: for the last time */
int pads_place(int pad);                                                          /* pads.c: the place of the controller that is this pad; -1: none */
const struct controller_data_s *pads_newest(void);                                /* pads.c: the one played with last */
void pads_presses(unsigned long *came, unsigned long *shown);                     /* pads.c: of buttons, since the start */
void pads_motors_send(void);                                                      /* pads_motors.c, under the lock */
