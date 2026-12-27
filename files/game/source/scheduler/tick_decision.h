/*
TICK_DECISION.H

Halo 360 FPS: what an actor's decision is made of (2026-12-21): the path searches (source/ai/path.c, path_state_find), the
making of a path from one (path_state_build_path: made straight, then led round the obstacles) and the sight tests
(source/ai/ai.c, ai_test_line_of_sight) made while a thread is in one, for the "tick jobs: decisions" lines (tick_jobs.c).
Outside a decision each of them asks one thread-local word: perception makes thousands of sight tests a tick.
*/
#ifndef TICK_DECISION_H
#define TICK_DECISION_H

struct tick_decision_parts
{
	unsigned long path_ticks, sight_ticks, straight_ticks, round_ticks;   /* (time-base ticks) */
	unsigned int paths, sights;
};
extern __thread struct tick_decision_parts *tick_decision_now;   /* (tick_jobs.c) NULL outside a decision */
#include "tick_clock.h"

/* a decision's part begins: the clock, for tick_decision_note */
unsigned long long tick_decision_begin(void);

/* round a path search, a path's making or a sight test: 0 outside a decision */
static inline unsigned long long tick_decision_from(void)
{
	return tick_decision_now ? tick_clock() : 0;
}

static inline void tick_decision_path(unsigned long long from)
{
	if (from && tick_decision_now)
		tick_decision_now->paths++, tick_decision_now->path_ticks += (unsigned long)(tick_clock_since(from));
}

static inline void tick_decision_straight(unsigned long long from)
{
	if (from && tick_decision_now)
		tick_decision_now->straight_ticks += (unsigned long)(tick_clock_since(from));
}

static inline void tick_decision_round(unsigned long long from)
{
	if (from && tick_decision_now)
		tick_decision_now->round_ticks += (unsigned long)(tick_clock_since(from));
}

static inline void tick_decision_sight(unsigned long long from)
{
	if (from && tick_decision_now)
		tick_decision_now->sights++, tick_decision_now->sight_ticks += (unsigned long)(tick_clock_since(from));
}

#endif
