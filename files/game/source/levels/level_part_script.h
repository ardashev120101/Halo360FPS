/*
LEVEL_PART_SCRIPT.H

Halo 360 FPS (2026-12-22): which part of the level a script will change to next, for level_part_ahead.c.

In play the player walks into the next part and the scenario's switch volumes say which that is. In a film the script changes
it, at a cut: The Pillar of Autumn's first film does so three times, each of which stood the picture still for 0.3 to 0.84 s
(halo_dd72, whole level); the films of nine of the ten levels do. The script says beforehand which: from the place where a
script's thread stands, the next switch_bsp in the order things are done.

Looked for: in each `begin` the thread is inside of, the innermost first, the calls it has yet to do, with what they call
themselves (scripts, and scripts that are woken). (Until halo_dd79 the calls after the one the thread stood in: but a thread
that sleeps stands in none, so the film's own next change was not seen, and two of its three cuts stood still.) A branch not
taken yet is looked at as if it were taken: a part prepared for nothing costs only memory.

In this order: the script whose film is shown, then those that go on by themselves, then those that wait for something to happen
(a `sleep_until`). (Until halo_dd93 in the order of the threads' table: The Maw has two scripts that wait from its start for its two
ends, parts 8 and 7, which took both places; three cuts of its films stood still for 0.5 to 0.8 s: halo_dd92, whole level.)
*/
#ifndef __LEVEL_PART_SCRIPT_H
#define __LEVEL_PART_SCRIPT_H

/* (the game's thread) the parts other than `current` that the running scripts change to next, the soonest first, at most
`most`; how many */
int level_part_script_next(short current, short *parts, int most);

/* (at a level's end) nothing is known of its scripts any more */
void level_part_script_map_gone(void);

#endif
