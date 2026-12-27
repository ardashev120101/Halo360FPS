/*
TAG_VALIDATE_REPORT.C

Where the tag validator's messages go in the game (tag_validate.c): the
debug log. (tools/map_validate.c prints them.)
*/

/* ---------- headers */

#include "cseries.h"
#include "errors.h"
#include "tag_schema.h"

void platform_log(char const *format, ...);

/* ---------- public code */

void tag_validate_report(
	char const *message)
{
	/* (the debug log is the game's thread's) */
	if (tag_validate_is_ahead())
		platform_log("level part ahead: %s", message);
	else
		error(_error_silent, "%s", message);

	return;
}
