/*
TAG_REFERENCE_HINT.C

Halo 360 FPS (second scan, 2026-12-15).
verify_tag_reference (tag_groups.c) answers with tag_loaded(group, name):
the walk of the loaded tags' table finds the first tag of exactly that group
whose name is the same, case aside, and gives its index (with its salt), or
NONE. The HUD asks it for each of its elements every frame: 0.43 ms a frame in
a30 on the console, 52.7 us a call.

A reference keeps the index of the tag it names. When the tag at that index
(its absolute part) has that group and that name, and no other tag of the
table has both, it is the one the walk finds, and its own index (not the
reference's, whose salt may differ) is the answer. Otherwise the walk runs as
before. Whether a group and name are found twice in the table is worked out
once for each table (tag_reference_hint_table_update, a sort by both): when
any are, the table is always walked.

HALO_XENON_SCAN_VERIFY=1 checks both ways, every tag of each table as it is
loaded (tag_reference_hint_verify, by its own index and by wrong ones), and
every answer of verify_tag_reference ("tag references" DIFFERENT: must stay
0).
*/

#include "cseries.h"
#include "tag_files/tag_groups.h"
#include "tag_reference_hint.h"

#include <stdlib.h>
#include <string.h>

void platform_log(char const *format, ...);

/* the table now loaded has no group and name twice (FALSE while none is loaded) */
static boolean tag_reference_names_unique = FALSE;

long tag_loaded_by_hint(
	long group_tag,
	char const *name,
	long hint_index)
{
	short absolute_index = (short)hint_index;

	if (tag_reference_names_unique && absolute_index >= 0 && absolute_index < tag_get_fast_count)
	{
		struct tag_get_fast_instance const *instance = &tag_get_fast_instances[absolute_index];

		if (instance->group_tag == group_tag && instance->name && name && !_stricmp(name, instance->name))
		{
			return instance->tag_index;
		}
	}
	return tag_loaded(group_tag, name);
}

/* qsort's order of the table's tags: by group, then by name as tag_loaded compares them */
static int tag_reference_hint_compare(
	void const *a,
	void const *b)
{
	struct tag_get_fast_instance const *left = *(struct tag_get_fast_instance const *const *)a;
	struct tag_get_fast_instance const *right = *(struct tag_get_fast_instance const *const *)b;

	if (left->group_tag != right->group_tag)
		return left->group_tag < right->group_tag ? -1 : 1;
	return _stricmp(left->name, right->name);
}

void tag_reference_hint_table_update(
	void)
{
	struct tag_get_fast_instance const **sorted;
	long index, count = tag_get_fast_count;

	tag_reference_names_unique = FALSE;
	if (!tag_get_fast_instances || count <= 0)
		return;
	sorted = (struct tag_get_fast_instance const **)malloc(count * sizeof(*sorted));
	if (!sorted)
		return;
	for (index = 0; index < count; index++)
	{
		sorted[index] = &tag_get_fast_instances[index];
		/* (a tag without a name: the table is walked) */
		if (!sorted[index]->name)
		{
			free(sorted);
			return;
		}
	}
	qsort(sorted, count, sizeof(*sorted), tag_reference_hint_compare);
	tag_reference_names_unique = TRUE;
	for (index = 1; index < count; index++)
	{
		if (!tag_reference_hint_compare(&sorted[index - 1], &sorted[index]))
		{
			tag_reference_names_unique = FALSE;
			break;
		}
	}
	free(sorted);
	if (!tag_reference_names_unique)
		platform_log("tag references: a table of %ld tags has a group and name twice: references are looked up by name", count);
}

