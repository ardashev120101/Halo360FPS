/*
XENON_PRESENT_GATE.C: see xenon_present_gate.h.
*/
#include "xenon_present_gate.h"

static uint32_t longest(const uint32_t *ticks)
{
	uint32_t most = 0;
	unsigned int index;

	for (index = 0; index < GATE_FRAMES; index++)
		if (ticks[index] > most)
			most = ticks[index];
	return most;
}

void gate_start(struct present_gate *gate, uint32_t refresh, uint32_t ask_lag)
{
	*gate = (struct present_gate){ .refresh = refresh, .ask_lag = ask_lag };
}

void gate_refresh(struct present_gate *gate, uint32_t refresh)
{
	gate->refresh = refresh;
}

void gate_read(struct present_gate *gate, uint32_t now, uint32_t waited)
{
	gate->read_at = now;
	gate->waited_at_read = waited;
	/* (every read has its place in the margin's window, gated or not, so a note ages out after GATE_FRAMES reads) */
	gate->late[gate->lates++ % GATE_FRAMES] = 0;
	gate->read_gated = 0;
}

/* (into the read's place, at most a refresh: later than that the read missed its take anyway, and a lead of a refresh
shuts the gate until the note ages out) */
static void late_note(struct present_gate *gate, uint32_t late)
{
	uint32_t *place = &gate->late[(gate->lates + GATE_FRAMES - 1) % GATE_FRAMES];

	if (late > gate->refresh)
		late = gate->refresh;
	if (gate->lates && late > *place)
		*place = late;
}

void gate_read_late(struct present_gate *gate, uint32_t late)
{
	gate->read_gated = 1;
	late_note(gate, late);
}

void gate_takes(struct present_gate *gate, uint32_t taken, uint32_t last_take)
{
	uint32_t picture = taken - 1;

	/* (one new take since the last look: its time is the picture's own; was it more than a refresh and a half after
	the one before, and was its frame's read gated? Then the margin doubles, as a note in this read's place) */
	if (gate->takes_seen && taken == gate->taken_seen + 1 && last_take - gate->take_seen_at > gate->refresh * 3 / 2 &&
		gate->gated_picture[picture % GATE_PICTURES] == picture + 1)
	{
		gate->misses++;
		late_note(gate, 2 * gate_margin(gate) - gate->ask_lag);
	}
	gate->takes_seen = 1;
	gate->taken_seen = taken;
	gate->take_seen_at = last_take;
}

uint32_t gate_margin(const struct present_gate *gate)
{
	return gate->fixed_margin ? gate->fixed_margin : gate->ask_lag + longest(gate->late);
}

void gate_fix_margin(struct present_gate *gate, uint32_t margin)
{
	gate->fixed_margin = margin;
}

uint32_t gate_longest_wait(const struct present_gate *gate)
{
	return 2 * gate->refresh;
}

void gate_handed_over(struct present_gate *gate, uint32_t now, uint32_t waited, uint32_t kicked, uint32_t tail,
	uint32_t tail_count, int armed)
{
	gate->game[gate->games++ % GATE_FRAMES] = now - gate->read_at - (waited - gate->waited_at_read);
	if (tail_count != gate->tail_count)
	{
		gate->tail[gate->tails++ % GATE_FRAMES] = tail;
		gate->tail_count = tail_count;
	}
	gate->target = kicked;
	gate->armed = armed;
	/* (this frame's picture is the kicked-th, counted from 0: whether its read was gated, for gate_takes) */
	gate->gated_picture[kicked % GATE_PICTURES] = gate->read_gated ? kicked + 1 : 0;
}

uint32_t gate_longest_game(const struct present_gate *gate)
{
	return longest(gate->game);
}

uint32_t gate_longest_tail(const struct present_gate *gate)
{
	return longest(gate->tail);
}

uint32_t gate_lead(const struct present_gate *gate)
{
	uint64_t path = (uint64_t)longest(gate->game) + longest(gate->tail) + gate_margin(gate);

	return path > 2ull * gate->refresh ? (uint32_t)(path - 2ull * gate->refresh) : 0;
}

uint32_t gate_target(const struct present_gate *gate)
{
	if (!gate->refresh || !gate->armed || gate->games < GATE_FRAMES || gate->tails < GATE_FRAMES || !gate->target)
		return 0;
	return gate_lead(gate) < gate->refresh ? gate->target : 0;
}

uint32_t gate_read_at(const struct present_gate *gate, uint32_t last_take)
{
	return last_take + gate->refresh - gate_lead(gate);
}
