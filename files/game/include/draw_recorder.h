/*
DRAW_RECORDER.H

Halo 360 FPS (2026-12-21): the drawing is recorded by several threads, each a part
of the frame. What the drawing code keeps from one call to the next (the Direct3D state, the rasterizer's own caches, the
window it draws) is then a recorder's, not the program's: one copy a thread.

  RECORDER_LOCAL       before such a variable's type, where it is defined and in every declaration of it. On the console a
                       thread-local variable (its address is one register and an offset, as cheap as any other); elsewhere
                       nothing, because there one thread draws
  draw_recorder_copy   a part starts from the state where the parts began (draw_parts.h). Each file that has recorder's
                       variables has a function *_recorder_copy that names them with draw_recorder_part; it is called with
                       a copy that saves (the thread the parts begin on) or loads (the thread a part starts on)

A variable whose value never matters from one call to the next (a scratch array) is a recorder's too, but is not copied.
*/
#ifndef __DRAW_RECORDER_H
#define __DRAW_RECORDER_H

#ifdef HALO_XENON
#define RECORDER_LOCAL __thread
#else
#define RECORDER_LOCAL
#endif

struct draw_recorder_copy
{
	unsigned char *at;       /* on 16 bytes: the next variable's place */
	unsigned long left;      /* bytes after it */
	int load;                /* 0: the variables into the copy; 1: the copy into the variables */
	int short_of_room;       /* the copy is too small (draw_parts.c says so; nothing more is copied) */
};

static __inline__ void draw_recorder_part(struct draw_recorder_copy *copy, void *variable, unsigned long bytes)
{
	const unsigned long whole = (bytes + 15ul) & ~15ul;

	if (whole > copy->left)
	{
		copy->short_of_room = 1;
		return;
	}
	if (copy->load)
		__builtin_memcpy(variable, copy->at, bytes);
	else
		__builtin_memcpy(copy->at, variable, bytes);
	copy->at += whole;
	copy->left -= whole;
}

#define DRAW_RECORDER_PART(copy, variable) draw_recorder_part((copy), &(variable), sizeof(variable))

#endif
