/* sys_gpu: the system layer's pictures onto the console's screen (2026-12-15). */
#ifndef SYS_GPU_H
#define SYS_GPU_H

#include <xenos/xe.h>

/* once, after the program's Xe_Init (and its edram_init): the shaders, the font sheet and two vertex buffers.
   Returns 0, or -1 when something could not be made (then sys_draw draws nothing). */
int sys_gpu_start(struct XenosDevice *xe);
/* Each frame, just before the frame's last resolve to the screen, on whichever thread draws. When no menu is open
   (and the blade has slid out) it returns at once. When one is, it dims the picture and draws the menu over it, the
   blade sliding in or out (sys_slide.h), and leaves the GPU's state changed (shaders, constants, textures, blending):
   the program must set its own again. Returns 1 when it drew. Each stretch (sliding in, open, sliding out) ends with
   a log line of its frames and sys_draw's time on them. */
int sys_draw(struct XenosDevice *xe);

/* A picture of the program's own over its frames, with the layer's shaders and letters (Halo 360 FPS's performance overlay,
   2026-12-21): a list of triangles (sys_draw.h) in one of two buffers, made again only when the picture changes, never in
   the one the GPU may still be reading (so not in two frames running). Needs sys_gpu_start's 0. */
struct sys_list;
struct sys_over
{
	struct XenosVertexBuffer *buffers[2];
	int most, current, count;
};
/* room for `most` vertices, twice (44 bytes each). 0, or -1: no memory, or the layer cannot draw */
int sys_over_start(struct XenosDevice *xe, struct sys_over *over, int most);
/* an empty list to draw the picture into, then sys_over_end: from the next sys_over_draw on it is the picture */
void sys_over_begin(struct XenosDevice *xe, struct sys_over *over, struct sys_list *list);
void sys_over_end(struct XenosDevice *xe, struct sys_over *over, const struct sys_list *list);
/* the picture over the frame, as sys_draw's: leaves the GPU's state changed. motion (sys_slide.h): moved sideways by so much
   of the screen, and so opaque, without making its triangles again; NULL: as it was made */
struct sys_motion;
void sys_over_draw(struct XenosDevice *xe, const struct sys_over *over, const struct sys_motion *motion);
/* the same with shaders of the program's own (Halo 360 FPS's performance overlay comes out of the radar so, 2026-12-23): `set` is
   called when everything else is set, and puts them and their constants in place of the layer's. They get what the layer's get: struct
   sys_vertex (sys_vertex_format, for Xe_ShaderApplyVFetchPatches), the motion in vertex constant 0, the letters' sheet as texture 0 */
void sys_over_draw_by(struct XenosDevice *xe, const struct sys_over *over, const struct sys_motion *motion,
	void (*set)(struct XenosDevice *xe));
extern const struct XenosVBFFormat sys_vertex_format;

#endif
