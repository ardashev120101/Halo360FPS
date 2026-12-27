/*
TAG_REFERENCE_HINT.H

Halo 360 FPS (second scan, 2026-12-15):
verify_tag_reference looks a reference up by name (tag_loaded, a walk of
every loaded tag) for each HUD element every frame. tag_loaded_by_hint first
looks at the tag at the index the reference keeps; tag_reference_hint.c says
when that answer is tag_loaded's.
*/

#ifndef __TAG_REFERENCE_HINT_H
#define __TAG_REFERENCE_HINT_H

/* tag_loaded(group_tag, name), answered from the tag at hint_index's absolute index when that is the one the walk
would find; otherwise the walk */
long tag_loaded_by_hint(long group_tag, char const *name, long hint_index);
/* after every change of the loaded tags' table (cache_files.c's tag_get_fast_table_update): whether a group and name
is found at most once in it */
void tag_reference_hint_table_update(void);

#endif
