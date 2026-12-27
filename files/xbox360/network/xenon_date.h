/* XENON_DATE.H: the true date, asked once over the network, for internet play (xenon_date.c). Halo 360 FPS */
#ifndef __XENON_DATE_H
#define __XENON_DATE_H

/* seconds since 1970: the Xbox's own clock, put right by what the network said */
long long p2p_date(void);

/* a turn at asking for it, while internet play is on: 1 once it is known, else 0 */
int xenon_date_turn(void);

#endif
