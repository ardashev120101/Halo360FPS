/*
HS_NODE_GC_SKIP.C

Halo 360 FPS (second scan, 2026-12-15).
hs_node_gc walks all of the script node array (hs_syntax_data) and deletes
each node without the permanent flag: the nodes of a console command or of an
expression compiled at run time, once done with. hs_runtime_update runs it
every 16th tick: a 1.64 ms spike in a30 on the console (call counter), for a
walk that nearly always deletes nothing.

After a walk no node is without the permanent flag. One comes again only
  - from datum_new(hs_syntax_data): every one in the compiler (hs_compile.c),
    through hs_syntax_node_new here;
  - with the array itself: a map's script data, which may carry nodes that are
    not permanent, or the compile of its scripts as the map begins
    (hs_initialize_for_new_map, and a recompile of the scripts);
  - when a game state is loaded: its script nodes are put back as they were
    when it was saved (hs_console_state_restore), a console command's among
    them.
No code clears the permanent flag of a node it did not just make. So the
periodic walk runs only when one of those happened since the last one;
otherwise it would delete nothing and is skipped. The other callers of
hs_node_gc (the compiler, the map's end) walk as before.

HALO_XENON_SCAN_VERIFY=1 walks anyway on every skip and counts the nodes it
deleted ("script node walks" DIFFERENT: a skipped walk that would have deleted
any; must stay 0), and logs what the first walk after each map's start
deleted.
*/

#include "cseries.h"
#include "memory/data.h"
#include "hs/hs.h"
#include "hs_node_gc_skip.h"

void platform_log(char const *format, ...);
extern struct data_array *hs_syntax_data;

/* (TRUE at first: nothing is known before the first walk) */
static boolean hs_nodes_came = TRUE;

long hs_syntax_node_new(
	void)
{
	hs_nodes_came = TRUE;
	return datum_new(hs_syntax_data);
}

void hs_node_gc_nodes_came(
	void)
{
	hs_nodes_came = TRUE;
}

/* hs_node_gc, and how many nodes it deleted */
static long hs_node_gc_counted(
	void)
{
	long before = hs_syntax_data->actual_count;

	hs_node_gc();
	return before - hs_syntax_data->actual_count;
}

void hs_node_gc_when_needed(
	void)
{
	if (hs_nodes_came)
	{
		{
			hs_node_gc();
		}
		hs_nodes_came = FALSE;
	}
}
