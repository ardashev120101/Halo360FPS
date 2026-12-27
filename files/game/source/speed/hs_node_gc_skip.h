/*
HS_NODE_GC_SKIP.H

Halo 360 FPS (second scan, 2026-12-15):
the script runtime's node collection every 16th tick (hs_node_gc, which walks
every script node and deletes the ones not marked permanent) is skipped when
no node can have come since the last walk. hs_node_gc_skip.c says how.
*/

#ifndef __HS_NODE_GC_SKIP_H
#define __HS_NODE_GC_SKIP_H

/* datum_new(hs_syntax_data), the only way the compiler makes a node: marks that one came */
long hs_syntax_node_new(void);
/* nodes came another way: a map began (its script data, the compile of its scripts), a game state's script nodes
were put back (hs_console_state_restore) */
void hs_node_gc_nodes_came(void);
/* hs_runtime_update's collection every 16th tick: hs_node_gc, or nothing when no node came since its last walk */
void hs_node_gc_when_needed(void);

#endif
