/*
LEVEL_PART_SCRIPT.C: see level_part_script.h.
*/
#include <stdlib.h>
#include <string.h>

#include "cseries.h"
#include "cutscene/cinematics.h"
#include "memory/data.h"
#include "hs/hs.h"
#include "hs/hs_scenario_definitions.h"
#include "scenario/scenario.h"
#include "scenario/scenario_definitions.h"
#include "tag_files/tag_groups.h"
#include "level_part_script.h"

void platform_log(char const *format, ...);

/* (hs_runtime.c's and hs_compile.c's own names for them) */
enum
{
	_hs_syntax_node_primitive_bit = 0,
	_hs_syntax_node_script_bit,
	_hs_syntax_node_global_bit
};

#define SCRIPTS 1024               /* (the engine's most is half of it) */
#define DEEPEST 96                 /* calls inside one another */
#define PLACES 40                  /* (a thread's stack holds fewer frames) */

/* what is known of a script: whether anything it does changes the part */
enum { SCRIPT_UNKNOWN, SCRIPT_LOOKED_AT, SCRIPT_CHANGES_NOTHING, SCRIPT_CHANGES_PART };
static unsigned char scripts[SCRIPTS];

extern struct data_array *hs_syntax_data;
extern struct data_array *hs_thread_data;

static struct { short switch_bsp, wake; int known; } functions;

struct search { short current; short *parts; int count, most; };

static struct hs_syntax_node const *node_get(long index)
{
	return index != NONE ? datum_try_and_get(hs_syntax_data, index) : NULL;
}

static int full(struct search const *search) { return search->count >= search->most; }

static void part_found(struct search *search, short part)
{
	int index;

	if (part == search->current || full(search) || !VALID_INDEX(part, global_scenario_get()->structure_bsp_references.count))
		return;
	for (index = 0; index < search->count; index++)
		if (search->parts[index] == part)
			return;
	search->parts[search->count++] = part;
}

static void expression_search(struct search *search, long index, int depth);

/* everything a script does. (One found to change nothing is not gone through again; one that calls itself is, in vain) */
static void script_search(struct search *search, short script_index, int depth)
{
	struct scenario const *scenario = global_scenario_get();

	if (!VALID_INDEX(script_index, scenario->hs_scripts.count) || script_index >= SCRIPTS ||
		scripts[script_index] == SCRIPT_CHANGES_NOTHING || scripts[script_index] == SCRIPT_LOOKED_AT)
		return;
	if (scripts[script_index] == SCRIPT_UNKNOWN)
	{
		/* (whether it does at all: any part counts, the present one too) */
		short part;
		struct search any = { NONE, &part, 0, 1 };

		scripts[script_index] = SCRIPT_LOOKED_AT;
		expression_search(&any, TAG_BLOCK_GET_ELEMENT(&scenario->hs_scripts, script_index, struct hs_script)->root_expression_index,
			depth + 1);
		scripts[script_index] = any.count ? SCRIPT_CHANGES_PART : SCRIPT_CHANGES_NOTHING;
		if (!any.count)
			return;
	}
	scripts[script_index] = SCRIPT_LOOKED_AT;
	expression_search(search, TAG_BLOCK_GET_ELEMENT(&scenario->hs_scripts, script_index, struct hs_script)->root_expression_index,
		depth + 1);
	scripts[script_index] = SCRIPT_CHANGES_PART;
}

static void list_search(struct search *search, long index, int depth)
{
	struct hs_syntax_node const *node;

	for (; !full(search) && (node = node_get(index)) != NULL; index = node->next_node_index)
		expression_search(search, index, depth);
}

static void expression_search(struct search *search, long index, int depth)
{
	struct hs_syntax_node const *node = node_get(index), *name, *argument;

	if (!node || TEST_FLAG(node->flags, _hs_syntax_node_primitive_bit) || full(search) || depth > DEEPEST)
		return;
	if (TEST_FLAG(node->flags, _hs_syntax_node_script_bit))
	{
		script_search(search, node->script_index, depth);
		return;
	}
	/* (a call's first child is its function's name) */
	name = node_get(node->data);
	if (!name)
		return;
	argument = node_get(name->next_node_index);
	if (node->function_index == functions.switch_bsp || node->function_index == functions.wake)
	{
		if (argument && TEST_FLAG(argument->flags, _hs_syntax_node_primitive_bit) &&
			!TEST_FLAG(argument->flags, _hs_syntax_node_global_bit))
		{
			if (node->function_index == functions.wake)
				script_search(search, argument->short_value, depth);
			else
				part_found(search, argument->short_value);
		}
		return;
	}
	list_search(search, name->next_node_index, depth + 1);
}

static void thread_search(struct search *search, long thread_index)
{
	long rests[PLACES], root;
	long count = hs_script_thread_rests(thread_index, rests, PLACES, &root), index;

	if (root != NONE)
		expression_search(search, root, 0);
	for (index = 0; index < count && !full(search); index++)
		list_search(search, rests[index], 0);
}

int level_part_script_next(short current, short *parts, int most)
{
	struct search search = { current, parts, 0, most };
	long thread_index, film;
	int waits;

	if (!hs_syntax_data || !hs_thread_data || !hs_thread_data->valid || !global_scenario_get())
		return 0;
	if (!functions.known)
	{
		functions.switch_bsp = hs_find_function_by_name("switch_bsp");
		functions.wake = hs_find_function_by_name("wake");
		functions.known = 1;
	}
	/* first the script whose film it is, then those that go on by themselves, then those that wait for something to happen */
	film = cinematic_script_thread();
	if (film != NONE)
		thread_search(&search, film);
	for (waits = 0; waits < 2; waits++)
		for (thread_index = data_next_index(hs_thread_data, NONE); thread_index != NONE && !full(&search);
			thread_index = data_next_index(hs_thread_data, thread_index))
			if (thread_index != film && !hs_script_thread_waits(thread_index) == !waits)
				thread_search(&search, thread_index);
	return search.count;
}

void level_part_script_map_gone(void)
{
	memset(scripts, SCRIPT_UNKNOWN, sizeof(scripts));
}
