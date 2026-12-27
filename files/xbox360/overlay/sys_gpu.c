/* sys_gpu: see sys_gpu.h. The drawing is the launcher's: one
   vertex and one pixel shader (shaders/sys.vert, sys.frag), the font sheet as an 8888 texture, blending source alpha
   over the picture. The menu's triangles are made again only when the menu changes, into the other of two vertex
   buffers, so a frame the GPU is still drawing never has its buffer written under it.

   The blade slides in and out (sys_slide.h) without making them again: each frame the vertex shader is given how
   far to move the menu and how opaque to make the dimming, and the two are drawn as two calls. While the blade
   slides out the menu is already closed (the program runs again at once), and the last picture is drawn. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <xenos/xenos.h>
#include <xenos/xe.h>
#include <ppc/timebase.h>
#include "sys_draw.h"
#include "sys_font.h"
#include "sys.h"
#include "sys_gpu.h"
#include "sys_look.h"
#include "xbox360/overlay/made/sys_shaders.h"
#include "sys_shared.h"
#include "sys_slide.h"

#define MOST_VERTICES SYS_MOST_VERTICES   /* 616 KB a buffer */

static struct XenosShader *vertex_shader, *pixel_shader;
static struct XenosVertexBuffer *buffers[2];
static struct XenosSurface *sheet;
static int ready, current = -1, counts[2], dimmings[2];
static float reaches[2];
static unsigned int drawn_serial = ~0u;
static int drawn_width, drawn_height;
static enum sys_screen seen = SYS_NONE;   /* the screen the last frame was drawn for */
static struct sys_slide slide;
const struct XenosVBFFormat sys_vertex_format = { 3, {   /* struct sys_vertex */
	{ XE_USAGE_POSITION, 0, XE_TYPE_FLOAT3 },
	{ XE_USAGE_COLOR, 0, XE_TYPE_FLOAT4 },
	{ XE_USAGE_TEXCOORD, 0, XE_TYPE_FLOAT3 } } };

int sys_gpu_start(struct XenosDevice *xe)
{
	const struct sys_font *font = sys_font();
	unsigned char *bytes, *pixels;
	int x, y, index;

	vertex_shader = Xe_LoadShaderFromMemory(xe, (void *)sys_vert_data);
	pixel_shader = Xe_LoadShaderFromMemory(xe, (void *)sys_frag_data);
	if (!vertex_shader || !pixel_shader)
		goto failed;
	Xe_InstantiateShader(xe, pixel_shader, 0);
	Xe_InstantiateShader(xe, vertex_shader, 0);
	Xe_ShaderApplyVFetchPatches(xe, vertex_shader, 0, &sys_vertex_format);
	for (index = 0; index < 2; index++)
	{
		buffers[index] = Xe_CreateVertexBuffer(xe, MOST_VERTICES * (int)sizeof(struct sys_vertex));
		if (!buffers[index] || !buffers[index]->base)
			goto failed;
	}
	sheet = Xe_CreateTexture(xe, (unsigned int)font->sheet_width, (unsigned int)font->sheet_height, 1,
		XE_FMT_8888 | XE_FMT_ARGB, 0);
	bytes = malloc((size_t)font->sheet_width * (size_t)font->sheet_height);
	if (!sheet || !sheet->base || !bytes)
	{
		free(bytes);
		goto failed;
	}
	sys_font_unpack(bytes);
	pixels = Xe_Surface_LockRect(xe, sheet, 0, 0, 0, 0, XE_LOCK_WRITE);
	for (y = 0; y < font->sheet_height; y++)
		for (x = 0; x < font->sheet_width; x++)
			memset(pixels + y * sheet->wpitch + x * 4, bytes[y * font->sheet_width + x], 4);
	Xe_Surface_Unlock(xe, sheet);
	free(bytes);
	sheet->use_filtering = 1;
	sheet->u_addressing = sheet->v_addressing = XE_TEXADDR_CLAMP;
	ready = 1;
	sys_drawing = 1;
	printf("system: drawing ready (%d vertices of room, twice)\n", MOST_VERTICES);
	return 0;
failed:
	/* (what was made is given back; libxenon has no call to free a loaded shader, so those two stay) */
	for (index = 0; index < 2; index++)
		if (buffers[index])
		{
			Xe_DestroyVertexBuffer(xe, buffers[index]);
			buffers[index] = NULL;
		}
	if (sheet)
	{
		Xe_DestroyTexture(xe, sheet);
		sheet = NULL;
	}
	printf("system: FAIL cannot draw (no shader, vertex buffer or texture): the Xbox button opens no menu\n");
	return -1;
}

/* ---------- the cost, said in the log (the layer's per-frame cost, 2026-12-16) */

#define TICKS_PER_US 49.875

/* frames of one stretch (sliding in, open and still, sliding out) and sys_draw's time on them */
static struct { const char *what; int frames, made; uint64_t ticks, most, press, first; } cost;

/* the stretch's line, and a new stretch; returns the time base's ticks the saying took (not the frame's cost) */
static uint64_t cost_say(void)
{
	uint64_t began = mftb();

	if (cost.frames)
		printf("system: %s: %d frames, sys_draw %.0f us a frame on average, %.0f us at most (%d made the triangles)\n",
			cost.what, cost.frames, (double)cost.ticks / cost.frames / TICKS_PER_US, (double)cost.most / TICKS_PER_US,
			cost.made);
	if (cost.frames && cost.press)
		printf("system: %s: the first frame drawn %.1f ms after the button was read\n", cost.what,
			(double)(cost.first - cost.press) / 1000.0);
	memset(&cost, 0, sizeof(cost));
	return mftb() - began;
}

/* press: when the button that began it was read (the Xbox button let go, or B or A pressed), 0 for none */
static uint64_t cost_begin(const char *what, uint64_t press)
{
	uint64_t said = cost_say();

	cost.what = what;
	cost.press = press;
	return said;
}

static void cost_add(uint64_t began, int made, uint64_t now_us)
{
	uint64_t ticks = mftb() - began;

	if (!cost.frames)
		cost.first = now_us;
	cost.frames++;
	cost.made += made;
	cost.ticks += ticks;
	if (ticks > cost.most)
		cost.most = ticks;
}

/* ---------- the frame */

static void screen_size(const struct XenosDevice *xe, int *width, int *height)
{
	*width = xe->rt ? (int)xe->rt->width : 1280;
	*height = xe->rt ? (int)xe->rt->height : 720;
}

/* the GPU ready for the layer's triangles */
static void draw_state(struct XenosDevice *xe)
{
	unsigned int index;

	/* (libxenon's defaults for everything, its control registers among them; then, said outright since a program
	   may have set them by its own means: no depth test or write, no stencil, no hierarchical depth test
	   (RB_HIZCONTROL, the control packet's fourth word: xbox360/graphics/xgpu.c hiz_frame)) */
	Xe_InvalidateState(xe);
	/* (of the shaders' constants and the textures only the layer's own are sent: Xe_InvalidateState marks all 512 and 96
	   to be, 0.2 to 0.3 ms of the processor's time a frame; what else a program's own draws need it sets again anyway,
	   sys_gpu.h. Halo 360 FPS's performance overlay, 2026-12-21) */
	xe->alu_dirty = xe->fetch_dirty = 0;
	xe->controlpacket[3] = 0;
	Xe_SetCullMode(xe, XE_CULL_NONE);
	Xe_SetZEnable(xe, 0);
	Xe_SetZWrite(xe, 0);
	Xe_SetStencilEnable(xe, 0);
	Xe_SetAlphaTestEnable(xe, 0);
	Xe_SetBlendControl(xe, XE_BLEND_SRCALPHA, XE_BLENDOP_ADD, XE_BLEND_INVSRCALPHA, XE_BLEND_ONE, XE_BLENDOP_ADD, XE_BLEND_ZERO);
	for (index = 0; index < sys_vert_constant_count; index++)
		Xe_SetVertexShaderConstantF(xe, (int)sys_vert_constants[index].index, sys_vert_constants[index].value, 1);
	for (index = 0; index < sys_frag_constant_count; index++)
		Xe_SetPixelShaderConstantF(xe, (int)sys_frag_constants[index].index, sys_frag_constants[index].value, 1);
	Xe_SetShader(xe, SHADER_TYPE_PIXEL, pixel_shader, 0);
	Xe_SetShader(xe, SHADER_TYPE_VERTEX, vertex_shader, 0);
	Xe_SetTexture(xe, 0, sheet);
}

/* the dimming, then the menu, each moved and faded as the slide says */
static void draw_parts(struct XenosDevice *xe, float at)
{
	struct sys_motion dimming = sys_slide_dimming(at), menu = sys_slide_menu(at, reaches[current]);

	draw_state(xe);
	Xe_SetStreamSource(xe, 0, buffers[current], 0, 0);
	/* (vertex constant 0: shaders/sys.vert's motion) */
	if (dimmings[current] >= 3)
	{
		Xe_SetVertexShaderConstantF(xe, 0, &dimming.shift, 1);
		Xe_DrawPrimitive(xe, XE_PRIMTYPE_TRIANGLELIST, 0, dimmings[current] / 3);
	}
	if (counts[current] - dimmings[current] >= 3)
	{
		Xe_SetVertexShaderConstantF(xe, 0, &menu.shift, 1);
		Xe_DrawPrimitive(xe, XE_PRIMTYPE_TRIANGLELIST, dimmings[current], (counts[current] - dimmings[current]) / 3);
	}
}

int sys_draw(struct XenosDevice *xe)
{
	struct sys_menu menu;
	struct sys_texts texts;
	unsigned int serial;
	uint64_t began = mftb(), screen_at, now;
	int width, height, made = 0;
	float at;

	if (!ready)
		return 0;
	serial = sys_shared_copy(&sys_shared, &menu, &texts, &screen_at);
	now = sys_now_us();
	if (menu.screen != seen)
	{
		sys_slide_screen(&slide, seen, menu.screen, screen_at);
		if (seen == SYS_NONE && menu.screen == SYS_BLADE)
			began += cost_begin("the blade sliding in", screen_at);
		else if (seen == SYS_BLADE && menu.screen == SYS_NONE)
			began += cost_begin("the blade sliding out", screen_at);
		else
			began += cost_begin(menu.screen == SYS_POWER ? "the power menu" : menu.screen == SYS_BLADE ? "the blade" : "closed", 0);
		seen = menu.screen;
	}
	at = sys_slide_at(&slide, now);
	/* (closed and slid out, or never drawn: nothing) */
	if (menu.screen == SYS_NONE && (at <= 0.0f || current < 0))
	{
		if (cost.frames)
			cost_say();
		return 0;
	}
	screen_size(xe, &width, &height);
	/* (made again when the menu changed; not for a closed one, whose last picture slides out) */
	if (menu.screen != SYS_NONE && (serial != drawn_serial || width != drawn_width || height != drawn_height))
	{
		struct sys_list list;
		int next = current < 0 ? 0 : current ^ 1;
		void *room = Xe_VB_Lock(xe, buffers[next], 0, MOST_VERTICES * (int)sizeof(struct sys_vertex), XE_LOCK_WRITE);

		sys_draw_begin(&list, room, MOST_VERTICES, width, height);
		dimmings[next] = sys_look_draw(&list, &menu, &texts);
		reaches[next] = sys_slide_reach(list.vertices + dimmings[next], list.count - dimmings[next]);
		Xe_VB_Unlock(xe, buffers[next]);
		if (list.full)
			printf("system: the menu needs more than %d vertices: part of it is not drawn\n", MOST_VERTICES);
		counts[next] = list.count;
		current = next;
		drawn_serial = serial;
		drawn_width = width;
		drawn_height = height;
		made = 1;
	}
	draw_parts(xe, at);
	cost_add(began, made, now);
	/* (in place: what follows is the open, still menu's cost) */
	if (cost.press && !sys_slide_moving(&slide, now) && menu.screen != SYS_NONE)
		cost_begin("the blade open, still", 0);
	return 1;
}

/* ---------- a program's own picture (sys_gpu.h) */

int sys_over_start(struct XenosDevice *xe, struct sys_over *over, int most)
{
	int index;

	memset(over, 0, sizeof(*over));
	if (!ready)
		return -1;
	for (index = 0; index < 2; index++)
	{
		over->buffers[index] = Xe_CreateVertexBuffer(xe, most * (int)sizeof(struct sys_vertex));
		if (!over->buffers[index] || !over->buffers[index]->base)
		{
			while (index >= 0)
			{
				if (over->buffers[index])
					Xe_DestroyVertexBuffer(xe, over->buffers[index]);
				over->buffers[index--] = NULL;
			}
			return -1;
		}
	}
	over->most = most;
	return 0;
}

void sys_over_begin(struct XenosDevice *xe, struct sys_over *over, struct sys_list *list)
{
	int width, height;

	screen_size(xe, &width, &height);
	sys_draw_begin(list, Xe_VB_Lock(xe, over->buffers[over->current ^ 1], 0, over->most * (int)sizeof(struct sys_vertex),
		XE_LOCK_WRITE), over->most, width, height);
}

void sys_over_end(struct XenosDevice *xe, struct sys_over *over, const struct sys_list *list)
{
	static int said;

	Xe_VB_Unlock(xe, over->buffers[over->current ^ 1]);
	if (list->full && !said++)
		printf("system: a program's picture needs more than its %d vertices: part of it is not drawn\n", over->most);
	over->current ^= 1;
	over->count = list->count;
}

void sys_over_draw_by(struct XenosDevice *xe, const struct sys_over *over, const struct sys_motion *motion,
	void (*set)(struct XenosDevice *xe))
{
	static const struct sys_motion still = { 0.0f, 1.0f, { 0.0f, 0.0f } };

	if (over->count < 3)
		return;
	draw_state(xe);
	if (set)
		set(xe);
	Xe_SetStreamSource(xe, 0, over->buffers[over->current], 0, 0);
	Xe_SetVertexShaderConstantF(xe, 0, motion ? &motion->shift : &still.shift, 1);
	Xe_DrawPrimitive(xe, XE_PRIMTYPE_TRIANGLELIST, 0, over->count / 3);
}

void sys_over_draw(struct XenosDevice *xe, const struct sys_over *over, const struct sys_motion *motion)
{
	sys_over_draw_by(xe, over, motion, NULL);
}
