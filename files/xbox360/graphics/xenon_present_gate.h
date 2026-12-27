/*
XENON_PRESENT_GATE.H

Halo 360 FPS (2026-12-14): with no drawing thread (HALO_XENON_SPLIT_DRAW unset), when the game's thread (G) reads the
controller for its next frame. G is the game's thread, T1 the drawing layer's (it runs G's batches of draw calls and
the present), and the display takes a picture at each vertical blank.

G hands a frame's batch to T1 and goes on as soon as T1 is done with the batch before. With the early flip
(xbox360/graphics/flip_own.h) T1 is done with a batch long before its picture is on the screen, so G read the controller
about a refresh before its frame could be drawn, and the frame waited a refresh in the batch queue: three refreshes
from the read to the screen. The gate: after the hand-over, G waits to read until the display has taken the picture
of the frame before the one just handed over (xenon_gpu_taken_frames). Then the frame is read at a blank and, if G's
work, T1's and the GPU's together fit in two refreshes, shown two blanks later.

How long: from the last GATE_FRAMES frames, G's longest work (read to hand-over, without its waits for T1), the
longest path on T1 and the GPU (xenon_gpu_tail_ticks: from the batch's start to the GPU done, without the present's
wait for the take before) and a margin. What of that is over two refreshes G reads that much before the take (the
lead, 2026-12-15; halo_overlap10 waited for the take itself and only where all fitted). A lead of a refresh or more:
no wait, as before. Each wait is at most two refreshes: the take waited for is due a refresh after the one before, so
a wait that long means a frame already late.
Nothing fixed (branch gate-dynamic, 2026-12-15; before, 59.94 a second and 4 ms): the refresh is the display's, measured
by xgpu.c at the start (xenon_gpu_refresh_ticks, xbox360/graphics/display_timing.h); the margin is what the sum of the two
longest does not hold: how late G read after the time it waited for (the longest of the last GATE_FRAMES reads, each at
most a refresh) and how late T1 may give the picture after the GPU is done (its poll's period,
xenon_gpu_flip_poll_ticks); and each gated frame's picture seen taken late doubles it (gate_takes). Every read, gated or
not, has a place in the window, so a late read or a miss ages out after GATE_FRAMES reads (halo_gatedyn1 noted only
gated reads: one read 30 ms late shut the gate for good, review 2026-12-15). The sum of
the two longest is already over any one frame of the window, since the longest work and the longest path are rarely the
same frame's.
The window: GATE_FRAMES frames, about four seconds at 60; a frame longer than all of them comes about once in that many
frames, and the first such frame is late as it would be without the gate (with the lead, a window of 64 frames gave 6
late in Blood Gulch's model against 4 with 256). HALO_XENON_PRESENT_GATE=0:
no gate. Plain arithmetic in ticks of the time base's lower half.
*/
#ifndef XENON_PRESENT_GATE_H
#define XENON_PRESENT_GATE_H

#include <stdint.h>

enum { GATE_FRAMES = 256 };
/* pictures between a frame's hand-over and its take that gate_takes can still match to their reads: two in the normal
order (the frame before is taken as this one is read), eight for frames that wait longer */
enum { GATE_PICTURES = 8 };

struct present_gate
{
	uint32_t refresh, ask_lag;           /* ticks: the display's refresh (0: not known, no gate); T1's poll period */
	uint32_t fixed_margin;               /* (debug) a margin set, in place of the measured one; 0 none */
	uint32_t game[GATE_FRAMES], tail[GATE_FRAMES], late[GATE_FRAMES];
	unsigned int games, tails, lates;    /* noted since the start */
	uint32_t read_at, waited_at_read;    /* the frame's read; G's waits for T1 counted until then */
	uint32_t tail_count;                 /* xenon_gpu_tail_count last seen */
	uint32_t target;                     /* the pictures the display must have taken before G reads */
	int armed;
	int read_gated;                      /* the last read waited (gate_read_late) */
	uint32_t gated_picture[GATE_PICTURES];   /* picture number + 1 of a gated read's frame, 0 for one not gated */
	uint32_t taken_seen, take_seen_at;   /* the takes counted and the last one's time at the last look */
	int takes_seen;
	unsigned int misses;                 /* gated pictures taken late, since the start */
};

void gate_start(struct present_gate *gate, uint32_t refresh, uint32_t ask_lag);
/* the display's refresh, as measured (ticks; 0: not known, the gate stays shut) */
void gate_refresh(struct present_gate *gate, uint32_t refresh);
/* G reads the controller for a frame now; it has waited `waited` ticks for T1 since the start. Each read takes a place
in the margin's window, so what is noted there ages out after GATE_FRAMES reads */
void gate_read(struct present_gate *gate, uint32_t now, uint32_t waited);
/* after gate_read: this read was gated and came `late` ticks after the time it waited for (gate_read_at, or the wait's
start if that was past); noted at most a refresh */
void gate_read_late(struct present_gate *gate, uint32_t late);
/* after gate_read, every read: the display has taken `taken` pictures, the last at `last_take`. A gated frame's picture
taken more than a refresh and a half after the one before doubles the margin (noted in this read's place, so it ages
out too): the margin starts at T1's poll and learns from the misses */
void gate_takes(struct present_gate *gate, uint32_t taken, uint32_t last_take);
/* what the two longest do not hold: the longest lateness of the last GATE_FRAMES gated reads and T1's poll period */
uint32_t gate_margin(const struct present_gate *gate);
/* (debug, for comparisons) a fixed margin in place of the measured one; 0: the measured one again */
void gate_fix_margin(struct present_gate *gate, uint32_t margin);
/* the longest a read waits: two refreshes */
uint32_t gate_longest_wait(const struct present_gate *gate);
/* G handed the frame over: `waited` as above, `kicked` the frames given to the GPU before this one; T1's last path
`tail` if `tail_count` is new; `armed`: a frame shown one a refresh (not saved, not at 30 a second) */
void gate_handed_over(struct present_gate *gate, uint32_t now, uint32_t waited, uint32_t kicked, uint32_t tail,
	uint32_t tail_count, int armed);
/* before the next read: the number of pictures the display must have taken first; 0: none, go on */
uint32_t gate_target(const struct present_gate *gate);
/* how long before that take G may read, so that the longest frame of the last GATE_FRAMES still fits in two refreshes
after the take: the path over two refreshes, 0 when it fits (halo_overlap10 read only at the take, and only when the
longest fitted: never in a10 or Wizard) */
uint32_t gate_lead(const struct present_gate *gate);
/* the time to read at the latest: a refresh after the display's last take (`last_take`, the time base's lower half;
the take waited for is due then), less the lead */
uint32_t gate_read_at(const struct present_gate *gate, uint32_t last_take);
/* (for the ten-second line) the longest G work and T1 path of the last GATE_FRAMES frames, ticks */
uint32_t gate_longest_game(const struct present_gate *gate);
uint32_t gate_longest_tail(const struct present_gate *gate);

#endif
