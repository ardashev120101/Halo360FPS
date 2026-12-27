/*
XENON_PRESENT_WAIT.C

Halo 360 FPS (2026-12-14): the game's thread's side of the present gate (xenon_present_gate.h, which has the reason
and the rule): its wait before the controller's read, and what it notes at each present's hand-over. Only with no
drawing thread (HALO_XENON_SPLIT_DRAW unset) and the early flip on (xbox360/graphics/xgpu.c, HALO_XENON_FLIP_OWN).
HALO_XENON_PRESENT_GATE=0 leaves it out. A line every ten seconds: "xenon: present gate: ...".
Since branch gate-dynamic (2026-12-15) nothing here is fixed but the time base's rate: the refresh is the display's as
xgpu.c measured it (no gate when it could not), the margin the reads' measured lateness and T1's poll
(xenon_present_gate.h). HALO_XENON_PRESENT_GATE_MARGIN_US (debug, off unless set) fixes the margin, to compare with the
4 ms of halo_overlap11.
*/
#include <sched.h>
#include <stdio.h>
#include <stdlib.h>

#include "xenon_present_gate.h"
#include "xenon_split_draw.h"
#include "xenon_split_draw_asm.h"

/* the time base's rate, a hardware fact: the processor's clock, 3.192 GHz, over 64 */
#define TICKS_A_MILLISECOND 49875ul

/* xbox360/graphics/xgpu.c */
extern volatile uint32_t xenon_gpu_refresh_ticks;   /* the display's refresh, measured at the start; 0: not measured */
extern const uint32_t xenon_gpu_flip_poll_ticks;    /* T1 gives a finished picture at most this late */
extern volatile uint32_t xenon_gpu_kicked_frames, xenon_gpu_taken_frames, xenon_gpu_tail_ticks, xenon_gpu_tail_count;
extern volatile int xenon_gpu_flip_early_on;
extern volatile uint32_t xenon_gpu_last_take_at;   /* when the display last took a picture, as seen: xgpu.c */
extern volatile uint32_t xenon_gpu_takes_at[8];    /* and each of the last eight, by its number (from 0) */
extern unsigned long xenon_batch_waited_ticks;   /* xenon_d3d.inl: G's waits for T1 */

static struct present_gate gate;
static int gate_on = -1;
static struct { unsigned long line_at, frames, gated, wait_ticks, gave_up, lead_ticks, late_ticks; } counted;

static int present_gate_on(void)
{
	if (gate_on < 0)
	{
		const char *setting = getenv("HALO_XENON_PRESENT_GATE");

		gate_on = !(setting && setting[0] == '0');
		gate_start(&gate, xenon_gpu_refresh_ticks, xenon_gpu_flip_poll_ticks);
		printf("xenon: the controller is read when the picture before is on the screen, where the frames fit "
			"(HALO_XENON_PRESENT_GATE=%s); a refresh %lu us, as the display was measured; the margin %s\n",
			setting ? setting : "unset, on", (unsigned long)xenon_gpu_refresh_ticks * 20 / 997,
			"measured");
	}
	gate_refresh(&gate, xenon_gpu_refresh_ticks);
	return gate_on && xenon_gpu_refresh_ticks && xenon_gpu_flip_early_on && xenon_split_draw_on() <= 0 &&
		hardware_thread() == 0;
}

static void report(unsigned long now)
{
	if (counted.line_at && counted.frames)
		printf("xenon: present gate: %lu frames, %lu of them read when the picture before was taken or at most %lu us "
			"before (the lead), %lu us each waited, %lu waits given up (two refreshes); of the last %d frames the game's "
			"thread's longest work %u us, the drawing layer's and the GPU's longest path %u us (%u paths since the start; "
			"the lead is both and the margin less two refreshes; none when that is a refresh or more); the margin %u us (the "
			"reads' longest lateness, %lu us each on average, and T1's poll, doubled by each gated picture taken late: %u since "
			"the start); a refresh %u us\n", counted.frames,
			counted.gated, counted.gated ? counted.lead_ticks / counted.gated * 20 / 997 : 0,
			counted.gated ? counted.wait_ticks / counted.gated * 20 / 997 : 0,
			counted.gave_up, GATE_FRAMES, (unsigned int)(gate_longest_game(&gate) * 20ull / 997),
			(unsigned int)(gate_longest_tail(&gate) * 20ull / 997), gate.tails,
			(unsigned int)(gate_margin(&gate) * 20ull / 997), counted.gated ? counted.late_ticks / counted.gated * 20 / 997 : 0,
			gate.misses, (unsigned int)(gate.refresh * 20ull / 997));
	counted = (__typeof__(counted)){ .line_at = now };
}

/* how late a gated read is after the time it waited for: `until`, or the wait's start `from` if that was past (G came
late from its own work: not the wait's). For the gate's margin (xenon_present_gate.h) */
static void read_late(unsigned long from, uint32_t until)
{
	uint32_t now = (uint32_t)ticks_now(), meant = (int32_t)((uint32_t)from - until) > 0 ? (uint32_t)from : until;
	uint32_t late = (int32_t)(now - meant) > 0 ? now - meant : 0;

	counted.late_ticks += late;
	gate_read_late(&gate, late);
}

/* (for the timeline of late pictures) the picture handed over last, and the last
one that the display took more than a refresh and a half after the one before it; each its number + 1, 0: none yet */
unsigned int xenon_picture_handed, xenon_picture_late;

/* the takes since the last look: late, and by less than a level's load takes */
static void late_look(uint32_t taken)
{
	static uint32_t looked_at;
	const uint32_t refresh = xenon_gpu_refresh_ticks;

	if (taken - looked_at > 6)
		looked_at = taken;
	for (; looked_at != taken; looked_at++)
	{
		const uint32_t gap = xenon_gpu_takes_at[looked_at % 8] - xenon_gpu_takes_at[(looked_at - 1) % 8];

		if (looked_at && gap > refresh * 3 / 2 && gap < refresh * 13 / 2)
			xenon_picture_late = looked_at + 1;
	}
}

/* every read: the display's takes so far, for the misses (gate_takes). The count first, then the time: xgpu.c writes the
time first (take_seen) */
static void takes_look(void)
{
	uint32_t taken = xenon_gpu_taken_frames, last_take;

	__sync_synchronize();
	last_take = xenon_gpu_last_take_at;
	gate_takes(&gate, taken, last_take);
	late_look(taken);
}

/* G, right before it reads the controller (xenon_split_draw.c xenon_frame_begins) */
void xenon_present_gate_read(void)
{
	unsigned long from = ticks_now();
	uint32_t target;

	if (!present_gate_on())
		return;
	target = gate_target(&gate);
	counted.frames++;
	if (target)
	{
		uint32_t until = gate_read_at(&gate, xenon_gpu_last_take_at), longest = gate_longest_wait(&gate);

		while ((int32_t)(xenon_gpu_taken_frames - target) < 0 && (int32_t)((uint32_t)ticks_now() - until) < 0 &&
			ticks_now() - from < longest)
		{
			sched_yield();
			until = gate_read_at(&gate, xenon_gpu_last_take_at);
		}
		if ((int32_t)(xenon_gpu_taken_frames - target) < 0 && ticks_now() - from >= longest)
			counted.gave_up++;
		gate_read(&gate, (uint32_t)ticks_now(), (uint32_t)xenon_batch_waited_ticks);
		read_late(from, until);
		counted.lead_ticks += gate_lead(&gate);
		counted.gated++;
		counted.wait_ticks += ticks_now() - from;
	}
	else
		gate_read(&gate, (uint32_t)ticks_now(), (uint32_t)xenon_batch_waited_ticks);
	takes_look();
	if (ticks_now() - counted.line_at >= 10000 * TICKS_A_MILLISECOND)
		report(ticks_now());
}

/* G, at the present's hand-over (xenon_d3d.inl); kicked: the frames the GPU had been given when the batch before was
done; frame_a_refresh: this frame is shown for one refresh and not saved */
void xenon_present_gate_handed(uint32_t kicked, int frame_a_refresh)
{
	xenon_picture_handed = kicked + 1;
	if (!present_gate_on())
		return;
	gate_handed_over(&gate, (uint32_t)ticks_now(), (uint32_t)xenon_batch_waited_ticks, kicked, xenon_gpu_tail_ticks,
		xenon_gpu_tail_count, frame_a_refresh);
}
