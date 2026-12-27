/* sys_shared: what the drawing side reads of the menu (2026-12-15). The pad read writes it (one thread: the
   program's), the draw reads it (that thread or another: Halo draws on hardware thread 3). No lock: a counter that
   is odd while a write is under way, and the reader copies again when it changed under it. A write happens only
   when the menu changes (a press), so the reader almost never copies twice, and never waits for the writer. */
#ifndef SYS_SHARED_H
#define SYS_SHARED_H

#include <stdint.h>

#include "sys_look.h"
#include "sys_menu.h"

struct sys_shared
{
	volatile unsigned int serial;   /* odd while being written */
	struct sys_menu menu;
	struct sys_texts texts;
	uint64_t screen_at;             /* when menu.screen last changed (sys_now_us): the blade's slide starts then */
};

extern struct sys_shared sys_shared;   /* sys.c */

/* microseconds of the console's time base, the same on every hardware thread (sys.c) */
uint64_t sys_now_us(void);

static inline void sys_shared_publish(struct sys_shared *shared, const struct sys_menu *menu, const struct sys_texts *texts,
	uint64_t screen_at)
{
	shared->serial++;
	__sync_synchronize();
	shared->menu = *menu;
	shared->texts = *texts;
	shared->screen_at = screen_at;
	__sync_synchronize();
	shared->serial++;
}

/* a whole copy; returns its serial (even) */
static inline unsigned int sys_shared_copy(const struct sys_shared *shared, struct sys_menu *menu, struct sys_texts *texts,
	uint64_t *screen_at)
{
	unsigned int serial;
	int tries;

	for (tries = 0;; tries++)
	{
		serial = shared->serial;
		__sync_synchronize();
		*menu = shared->menu;
		*texts = shared->texts;
		*screen_at = shared->screen_at;
		__sync_synchronize();
		if (!(serial & 1) && serial == shared->serial)
			return serial;
		/* (a writer stopped half-way for good cannot happen: it is the pad read, which runs to its end. Still,
		   after many tries the last copy is drawn, so a draw never hangs) */
		if (tries > 1000)
		{
			menu->screen = SYS_NONE;
			return serial & ~1u;
		}
	}
}

#endif
