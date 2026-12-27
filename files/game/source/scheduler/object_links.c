/*
OBJECT_LINKS.C

Halo 360 FPS (2026-12-22): do the objects' links agree? With HALO_XENON_LINKS=1, after every step's objects phase:
- an object that hangs on another: that one is there, and has it in its list of children if it is joined to the map;
- a list of children holds only objects that are there and hang on its owner;
- a cluster's list holds only objects that are there, are joined to the map and hang on nothing.
A step's jobs change all of these on several threads. Where one came out wrong the game hung or crashed some time later and
somewhere else, so that three crashes of The Pillar of Autumn looked like three different ones (halo_dd72 to dd76).

Every change is noted (the step, what, on which side, in the job of which root), so a wrong link can say how it came about: the
last notes of the objects concerned are logged with it. Then it is made right and the game plays on; the log's "object links"
lines are what a test run is judged by. The check looks at every object, some 0.1 ms a step on the console: for test runs.
*/

#include <stdlib.h>
#include <string.h>

#include "cseries.h"
#include "objects/objects.h"
#include "objects/reference_lists.h"
#include "structures/cluster_partitions.h"
#include "structures/structure_bsp_definitions.h"
#include "scenario/scenario.h"
#include "object_links.h"
#include "tick_jobs.h"

void platform_log(char const *format, ...);
long game_time_get(void);
int halo_side(void);

#define ABSOLUTE(index) DATUM_INDEX_TO_ABSOLUTE_INDEX(index)
#define NOTES 16384            /* (a power of two; a fight's step has some 600) */
#define FAULTS_TOLD 24         /* with their history, a run */
#define NOTES_TOLD 14          /* of each object */
#define LIST_AT_MOST 4096      /* longer: it goes round in a circle */

int object_links_mode;

struct note
{
	long tick, object_index, other_index;
	short root;
	unsigned char what, side;
};

static struct
{
	struct note *notes;
	unsigned long count;                /* ever */
	short *children;                    /* by absolute index: joined objects that hang on it */
	unsigned long steps, faults[NUMBER_OF_OBJECT_LINK_FAULTS], told;
	long line_at;
} links;

static char const *const changes[NUMBER_OF_OBJECT_LINK_CHANGES] = { "made", "its own update begins", "its own update is over",
	"hung on", "taken off", "joined", "left", "to be deleted", "deleted" };
static char const *const faults[NUMBER_OF_OBJECT_LINK_FAULTS] = { "hangs on one that is gone", "is not in the list of the one it hangs on",
	"has a child that is gone", "has a child that hangs on another", "stands in a cluster's list and is gone",
	"stands in a cluster's list and should not" };

void object_links_note(int what, long object_index, long other_index)
{
	struct note *note;

	if (!links.notes)
		return;
	note = &links.notes[__sync_fetch_and_add(&links.count, 1) % NOTES];
	note->tick = game_time_get();
	note->object_index = object_index;
	note->other_index = other_index;
	note->root = tick_job_root();
	note->what = (unsigned char)what;
	note->side = (unsigned char)halo_side();
}

/* the last notes of an object, the newest first */
static void tell_history(long object_index)
{
	unsigned long back, told = 0;

	for (back = 1; back <= links.count && back <= NOTES && told < NOTES_TOLD; back++)
	{
		struct note const *note = &links.notes[(links.count - back) % NOTES];

		if (note->object_index != object_index)
			continue;
		platform_log("object links:   %08lx, tick %ld, in the job of root %d on side %d: %s %08lx", object_index, note->tick,
			(int)note->root, (int)note->side, changes[note->what], note->other_index);
		told++;
	}
	if (!told)
		platform_log("object links:   %08lx: nothing noted", object_index);
}

static void found(int fault, long object_index, long other_index)
{
	struct object_header_datum const *header = object_header_try_and_get(object_index);

	links.faults[fault]++;
	if (links.told++ < FAULTS_TOLD)
	{
		platform_log("object links: FAULT at tick %ld: %08lx (%s) %s: %08lx", (long)game_time_get(), object_index,
			header ? tag_get_name(header->datum->definition_index) : "gone", faults[fault], other_index);
		tell_history(object_index);
		if (other_index != NONE)
			tell_history(other_index);
	}
	object_links_put_right(object_index, fault);
}

static void check_parents(void)
{
	struct object_header_datum const *header = (struct object_header_datum const *)object_header_data->data;
	int i;

	memset(links.children, 0, (size_t)object_header_data->count * sizeof(*links.children));
	for (i = 0; i < object_header_data->count; i++, header++)
	{
		long parent;

		if (!header->identifier || (parent = header->datum->object.parent_object_index) == NONE)
			continue;
		if (!object_header_try_and_get(parent))
			found(_object_link_parent_gone, DATUM_INDEX_NEW(i, header->identifier), parent);
		else if (TEST_FLAG(header->datum->object.flags, _object_connected_to_map_bit))
			links.children[ABSOLUTE(parent)]++;
	}
}

/* which of the joined objects that hang on it its list does not have */
static void find_missing_child(long parent_index)
{
	struct object_header_datum const *header = (struct object_header_datum const *)object_header_data->data;
	int i;

	for (i = 0; i < object_header_data->count; i++, header++)
	{
		long child, length = 0;

		if (!header->identifier || header->datum->object.parent_object_index != parent_index ||
			!TEST_FLAG(header->datum->object.flags, _object_connected_to_map_bit))
			continue;
		for (child = object_get(parent_index)->object.first_child_object_index;
			child != NONE && child != DATUM_INDEX_NEW(i, header->identifier) && length < LIST_AT_MOST; length++)
		{
			child = object_get(child)->object.next_object_index;
		}
		if (child == NONE)
			found(_object_link_not_in_parents_list, DATUM_INDEX_NEW(i, header->identifier), parent_index);
	}
}

static void check_children(void)
{
	struct object_header_datum const *header = (struct object_header_datum const *)object_header_data->data;
	int i;

	for (i = 0; i < object_header_data->count; i++, header++)
	{
		const long object_index = DATUM_INDEX_NEW(i, header->identifier);
		long child, count = 0;
		int wrong = NONE;

		if (!header->identifier || (header->datum->object.first_child_object_index == NONE && !links.children[i]))
			continue;
		for (child = header->datum->object.first_child_object_index; child != NONE && wrong == NONE; count++)
		{
			struct object_header_datum const *child_header = object_header_try_and_get(child);

			if (!child_header)
				wrong = _object_link_child_gone;
			else if (child_header->datum->object.parent_object_index != object_index || count > LIST_AT_MOST)
				wrong = _object_link_child_of_another;
			else
				child = child_header->datum->object.next_object_index;
		}
		if (wrong != NONE)
			found(wrong, object_index, child);
		else if (count != links.children[i])
			find_missing_child(object_index);
	}
}

static void check_clusters(struct cluster_partition const *partition)
{
	const long clusters = global_structure_bsp_get()->clusters.count;
	long cluster_index;

	for (cluster_index = 0; cluster_index < clusters; cluster_index++)
	{
		long reference_index = partition->cluster_first_data_references[cluster_index], length;

		for (length = 0; reference_index != NONE && length < LIST_AT_MOST; length++)
		{
			struct data_reference const *reference = datum_try_and_get(partition->data_reference_data, reference_index);
			struct object_header_datum const *header;

			if (!reference)
			{
				platform_log("object links: FAULT at tick %ld: cluster %ld's list leads to a reference that is gone (%08lx)",
					(long)game_time_get(), cluster_index, reference_index);
				links.faults[_object_link_cluster_has_gone]++;
				break;
			}
			header = object_header_try_and_get(reference->datum_index);
			reference_index = reference->next_reference_index;
			if (!header)
				found(_object_link_cluster_has_gone, reference->datum_index, NONE);
			else if (header->datum->object.parent_object_index != NONE ||
				!TEST_FLAG(header->datum->object.flags, _object_connected_to_map_bit))
			{
				found(_object_link_cluster_has_held, reference->datum_index, header->datum->object.parent_object_index);
			}
		}
	}
}

void object_links_check(void)
{
	static int asked;

	if (!asked)
	{
		char const *text = getenv("HALO_XENON_LINKS");

		asked = 1;
		if (!text || text[0] == '0')
			return;
		if (text[0] < '1' || text[0] > '4')
		{
			platform_log("object links: HALO_XENON_LINKS=%s is no mode: nothing is checked and no fault planted", text);
			return;
		}
		links.notes = calloc(NOTES, sizeof(*links.notes));
		links.children = calloc(MAXIMUM_OBJECTS_PER_MAP, sizeof(*links.children));
		if (!links.notes || !links.children)
		{
			platform_log("object links: no room for the check");
			return;
		}
		object_links_mode = text[0] - '0';
		platform_log("object links: checked after every step%s", object_links_mode == 2 ?
			"; what units carry has jobs of its own (the planted fault)" : object_links_mode == 3 ?
			"; what bursts out of a body is made in its job (the planted fault)" : object_links_mode == 4 ?
			"; a vehicle, a lift, a bullet and a blow reach into others in their own jobs (the planted fault)" : "");
	}
	if (!object_links_mode)
		return;
	check_parents();
	check_children();
	check_clusters(&collideable_object_cluster_partition);
	check_clusters(&noncollideable_object_cluster_partition);
	links.steps++;
	if (game_time_get() - links.line_at >= 300 || game_time_get() < links.line_at)
	{
		unsigned long all = 0;
		int fault;

		for (fault = 0; fault < NUMBER_OF_OBJECT_LINK_FAULTS; fault++)
			all += links.faults[fault];
		links.line_at = game_time_get();
		platform_log("object links: %lu steps checked, %lu faults: %lu parent gone, %lu not in the parent's list, %lu child gone, "
			"%lu another's child, %lu gone and %lu held in a cluster's list", links.steps, all, links.faults[0], links.faults[1],
			links.faults[2], links.faults[3], links.faults[4], links.faults[5]);
	}
}
