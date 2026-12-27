/*
RELINK_QUEUE.C

Halo 360 FPS tick-mt (2026-12-17): the map's per-cluster lists of objects
and lights re-linked after the objects phase, not inside its jobs.

While the phase's jobs run, an object that moves, or a light that follows its object, leaves its clusters' lists and
joins new ones (cluster_partition_disconnect, _reconnect). Other jobs walk the same lists (collision against nearby
objects, lights for an object), and the list's own data arrays are shared: so far one lock held both. Now a job's
disconnect and reconnect go to its thread's queue (the clusters a reconnect joins found in the job, a read of the
map), the lists stay as they were at the phase's start for every reader, and after the phase the game's thread applies
the queues in the jobs' order (the root's place in the phase's list, then the job's own count): the lists come out the
same at any thread count and in any order the jobs ran.

That order is not the clock's, and an object can have two jobs' hands on it: a weapon that lies on the ground moves (it leaves
the lists and joins them), and a soldier whose job comes earlier in the list picks it up a moment later (it leaves them for
good). Applied by place, the weapon joined the lists again after it had been picked up; deleted later as the soldier's, it was
not taken out of them, and a cluster's list led to an object that was gone, or round in a circle once its place was used again:
The Pillar of Autumn hung or crashed 5 to 6 minutes in (halo_dd72, dd75, dd76, 2026-12-22). So at the end every object that was
re-linked is looked at once more: the lists are made to agree with what it is by then (object_cluster_lists_settle).

Not queued: a light's disconnect while it is being deleted (its datum goes away at once: done at once, under the
lock, as before), and anything outside the phase. An object deleted during the phase is only marked (the original
game's object_delete) and goes away after the phase, so its disconnect is queued like any other. An entry whose object or light is gone by the apply pass is
skipped. A queue that is full does the change at once under the lock (counted).

HALO_XENON_TICK_MT_RELINK=0 turns it off (with HALO_XENON_TICK_MT=2 it is on).
*/

#include <stdlib.h>
#include <string.h>

#include "cseries.h"
#include "math/real_math.h"
#include "objects/objects.h"
#include "structures/cluster_partitions.h"
#include "structures/structures.h"

void platform_log(char const *format, ...);
int tick_job_place(void);
int halo_side(void);
void cluster_partition_disconnect_unguarded(struct cluster_partition *partition, long datum_index,
	long *first_cluster_reference);
void cluster_partition_reconnect_unguarded(struct cluster_partition *partition, long datum_index,
	long *first_cluster_reference, real_point3d const *position, float radius, struct location const *location);
void cluster_partition_reconnect_clusters(struct cluster_partition *partition, long datum_index,
	long *first_cluster_reference, short const *cluster_indices, short cluster_count);
/* the head of an object's or a light's list of clusters, NULL when it is gone (objects.c, object_lights.c) */
long *object_cluster_reference_of(long object_index);
long *light_cluster_reference_of(long light_index);
int object_cluster_lists_settle(long object_index, long *type, long *definition_index);
extern struct cluster_partition light_cluster_partition;

#define RELINK_PER_SIDE 2048
#define RELINK_CLUSTERS 12
#define RELINK_PLACES 4096

enum { RELINK_DISCONNECT, RELINK_RECONNECT };

struct relink
{
	short place, op;
	short cluster_count;   /* -1: more than RELINK_CLUSTERS, found again when applied */
	short clusters[RELINK_CLUSTERS];
	long datum_index;
	struct cluster_partition *partition;
	real_point3d position;
	real radius;
	struct location location;
};

struct relink_side
{
	struct relink entries[RELINK_PER_SIDE];
	long count;
	int deleting;
} __attribute__((aligned(128)));

static int relink_on = -1;
static volatile int relink_phase;
static struct relink_side *sides;
static unsigned long full_count, applied_count, skipped_count, settled_counts[3];
/* (on the heap with the queues, made at the first phase on the game's thread: in the program's data they took the
console's program past the loader's limit) */
static unsigned short *place_counts;
static struct relink **ordered;

static struct relink_side *side_queue(void)
{
	int side = halo_side();

	return side >= 0 && side < HALO_SIDES && side != 1 ? &sides[side] : NULL;
}

/* a light is being deleted on this thread: its disconnect is done at once */
void relink_deleting(int enter)
{
	struct relink_side *queue;

	if (!relink_phase || !(queue = side_queue()))
		return;
	queue->deleting += enter ? 1 : -1;
}

static struct relink *relink_entry(struct cluster_partition *partition, long datum_index, int op)
{
	struct relink_side *queue;
	struct relink *entry;
	int place;

	if (!relink_phase || !(queue = side_queue()) || queue->deleting)
		return NULL;
	place = tick_job_place();
	if (place < 0 || place >= RELINK_PLACES)
		return NULL;
	if (queue->count >= RELINK_PER_SIDE)
	{
		__sync_fetch_and_add(&full_count, 1);
		return NULL;
	}
	entry = &queue->entries[queue->count++];
	entry->place = (short)place;
	entry->op = (short)op;
	entry->datum_index = datum_index;
	entry->partition = partition;
	return entry;
}

/* whether this thread's re-links are queued now (a light's own re-link then needs no lock: object_lights.c) */
int relink_queue_active(void)
{
	struct relink_side *queue;

	return relink_phase && (queue = side_queue()) && !queue->deleting && tick_job_place() >= 0;
}

/* cluster_partition_disconnect during the phase: 1 when queued (the list and its head untouched until applied) */
int relink_queue_disconnect(struct cluster_partition *partition, long datum_index, long *first_cluster_reference)
{
	(void)first_cluster_reference;
	return relink_entry(partition, datum_index, RELINK_DISCONNECT) != NULL;
}

/* cluster_partition_reconnect during the phase: 1 when queued; the clusters it joins found now */
int relink_queue_reconnect(struct cluster_partition *partition, long datum_index, long *first_cluster_reference,
	real_point3d const *position, float radius, struct location const *location)
{
	struct relink *entry = relink_entry(partition, datum_index, RELINK_RECONNECT);
	short clusters[64], count;

	(void)first_cluster_reference;
	if (!entry)
		return 0;
	entry->position = *position;
	entry->radius = radius;
	entry->location = *location;
	count = structure_clusters_in_sphere(location->cluster_index, position, radius, NUMBEROF(clusters), clusters);
	if (count >= 0 && count <= RELINK_CLUSTERS)
	{
		memcpy(entry->clusters, clusters, count * sizeof(short));
		entry->cluster_count = count;
	}
	else
		entry->cluster_count = -1;
	return 1;
}

/* the phase begins (1) or ends (0, on the game's thread after the jobs: the queues applied in the jobs' order) */
void relink_queue_phase(int begin)
{
	long side, index, total = 0;
	int place;

	if (relink_on < 0)
		relink_on = !(getenv("HALO_XENON_TICK_MT_RELINK") && getenv("HALO_XENON_TICK_MT_RELINK")[0] == '0');
	if (begin)
	{
		if (relink_on && !sides)
		{
			place_counts = calloc(RELINK_PLACES + 1, sizeof(*place_counts));
			ordered = calloc(RELINK_PER_SIDE * HALO_SIDES, sizeof(*ordered));
			if (place_counts && ordered)
				sides = calloc(HALO_SIDES, sizeof(struct relink_side));
		}
		relink_phase = relink_on && sides;
		return;
	}
	if (!relink_phase)
		return;
	relink_phase = 0;
	/* (a root's entries are all on the side that ran its job, in its order: a counting sort by place keeps them so) */
	/* (over the places in use only, the counts all 0 between phases: as phase_queue.c's apply) */
	{
		int low = RELINK_PLACES, high = -1;

		for (side = 0; side < HALO_SIDES; side++)
			for (index = 0; index < sides[side].count; index++)
			{
				int at = sides[side].entries[index].place;

				place_counts[at + 1]++;
				if (at < low)
					low = at;
				if (at > high)
					high = at;
			}
		for (place = low; place <= high; place++)
			place_counts[place + 1] += place_counts[place];
		for (side = 0; side < HALO_SIDES; side++)
		{
			for (index = 0; index < sides[side].count; index++)
			{
				struct relink *entry = &sides[side].entries[index];

				ordered[place_counts[entry->place]++] = entry;
			}
			total += sides[side].count;
			sides[side].count = 0;
			sides[side].deleting = 0;
		}
		if (high >= 0)
			memset(&place_counts[low], 0, (size_t)(high - low + 2) * sizeof(*place_counts));
	}
	for (index = 0; index < total; index++)
	{
		struct relink *entry = ordered[index];
		long *head = entry->partition == &light_cluster_partition ?
			light_cluster_reference_of(entry->datum_index) :
			object_cluster_reference_of(entry->datum_index);

		if (!head)
		{
			skipped_count++;
			continue;
		}
		applied_count++;
		if (entry->op == RELINK_DISCONNECT)
			cluster_partition_disconnect_unguarded(entry->partition, entry->datum_index, head);
		else if (*head != NONE)
			/* (a reconnect with no disconnect before it: the original would have stopped at its check; left as is) */
			skipped_count++;
		else if (entry->cluster_count >= 0)
			cluster_partition_reconnect_clusters(entry->partition, entry->datum_index, head, entry->clusters,
				entry->cluster_count);
		else
			cluster_partition_reconnect_unguarded(entry->partition, entry->datum_index, head, &entry->position,
				entry->radius, &entry->location);
	}
	for (index = 0; index < total; index++)
	{
		static int said;
		struct relink const *entry = ordered[index];
		long type, definition_index;
		int was;

		if (entry->partition == &light_cluster_partition || !object_cluster_reference_of(entry->datum_index))
			continue;
		was = object_cluster_lists_settle(entry->datum_index, &type, &definition_index);
		settled_counts[was]++;
		if (was && said++ < 40)
			platform_log("tick jobs: re-link: object %08lx (type %ld, %s) %s the clusters' lists after the jobs' changes: put right",
				entry->datum_index, type, tag_get_name(definition_index), was == 1 ? "was still in" : "was missing from");
	}
}

/* for the "tick jobs" line */
void relink_queue_counts(unsigned long *applied, unsigned long *skipped, unsigned long *full)
{
	*applied = applied_count;
	*skipped = skipped_count;
	*full = full_count;
	applied_count = skipped_count = full_count = 0;
	if (settled_counts[1] || settled_counts[2])
		platform_log("tick jobs: re-link: objects whose lists the jobs' order had left wrong, put right: %lu still in them, %lu missing",
			settled_counts[1], settled_counts[2]);
	memset(settled_counts, 0, sizeof(settled_counts));
}
