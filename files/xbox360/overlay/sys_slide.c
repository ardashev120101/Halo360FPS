/* sys_slide: see sys_slide.h. */
#include "sys_slide.h"

/* fast at first, settling at the end (a cubic ease-out: a third of the way after a ninth of the time) */
static float ease(float t)
{
	float left = 1.0f - t;

	return 1.0f - left * left * left;
}

void sys_slide_start(struct sys_slide *slide)
{
	slide->from = slide->to = 0.0f;
	slide->start = 0;
	slide->length = 0;
}

static void slide_to(struct sys_slide *slide, float to, uint64_t at)
{
	float here = sys_slide_at(slide, at), way = to > here ? to - here : here - to;

	slide->from = here;
	slide->to = to;
	slide->start = at;
	slide->length = (uint64_t)((float)(to > here ? SYS_SLIDE_IN_US : SYS_SLIDE_OUT_US) * way);
}

void sys_slide_screen(struct sys_slide *slide, enum sys_screen before, enum sys_screen after, uint64_t at)
{
	if (before == after)
		return;
	if (before == SYS_NONE && after == SYS_BLADE)
		slide_to(slide, 1.0f, at);
	else if (before == SYS_BLADE && after == SYS_NONE)
		slide_to(slide, 0.0f, at);
	else
	{
		slide->from = slide->to = after == SYS_NONE ? 0.0f : 1.0f;
		slide->start = at;
		slide->length = 0;
	}
}

float sys_slide_at(const struct sys_slide *slide, uint64_t now)
{
	float t;

	if (!slide->length || now >= slide->start + slide->length)
		return slide->to;
	/* (a moment before the start: the pad read and the draw may be on two threads, the start read on one) */
	if (now <= slide->start)
		return slide->from;
	t = (float)(now - slide->start) / (float)slide->length;
	return slide->from + (slide->to - slide->from) * ease(t);
}

int sys_slide_moving(const struct sys_slide *slide, uint64_t now)
{
	return slide->length && now < slide->start + slide->length;
}

float sys_slide_reach(const struct sys_vertex *vertices, int count)
{
	float most = -1.0f;
	int index;

	for (index = 0; index < count; index++)
		if (vertices[index].x > most)
			most = vertices[index].x;
	return most + 1.0f;
}

struct sys_motion sys_slide_menu(float at, float reach)
{
	struct sys_motion motion = { -(1.0f - at) * reach, 1.0f, { 0.0f, 0.0f } };

	return motion;
}

struct sys_motion sys_slide_dimming(float at)
{
	struct sys_motion motion = { 0.0f, at, { 0.0f, 0.0f } };

	return motion;
}
