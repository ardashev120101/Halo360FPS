/*
RASTERIZER_XBOX_MOTION_SENSOR.C

symbols in this file:
0015D220 01b0:
	_code_0015d220 (D3DDevice_SetRenderState)
0015D3D0 0050:
	_code_0015d3d0 (D3DDevice_SetTextureStageState)
0015D420 0220:
	_code_0015d420 (IDirect3DDevice8_SetRenderState)
0015D640 0060:
	_code_0015d640 (IDirect3DDevice8_SetTextureStageState)
0015D6A0 0010:
	_code_0015d6a0 (IDirect3DDevice8_SetVertexShaderConstant)
0015D6B0 0020:
	_code_0015d6b0 (IDirect3DDevice8_SetVertexData2f)
0015D6D0 0030:
	_code_0015d6d0 (IDirect3DDevice8_SetVertexData4f)
0015D700 0010:
	_code_0015d700 (IDirect3DDevice8_SetVertexData2s)
0015D710 0010:
	_code_0015d710 (IDirect3DDevice8_Begin)
0015D720 0010:
	_code_0015d720 (IDirect3DDevice8_End)
0015D730 0280:
	__rasterizer_hud_motion_sensor_blip_begin (0000)
0015D9B0 0180:
	__rasterizer_hud_motion_sensor_blip_draw (0000)
0015DB30 0780:
	__rasterizer_hud_motion_sensor_blip_end (0000)
00291ECC 003f:
	??_C@_0DP@DPMIHOMG@c?3?2halo?2SOURCE?2rasterizer?2xbox?2r@ (0000)
00291F0C 0004:
	__real@bd000000 (0000)
00465E27 0001:
	_bss_00465e27 (0000)
*/

/* ---------- headers */

#include "draw_recorder.h" /* Halo 360 FPS */
#include "cseries.h"
#include "cache/texture_cache.h"
#include "cseries/errors.h"
#include "bitmaps/bitmap_group.h"
#include "game/players.h"
#include "interface/interface.h"
#include "math/real_math.h"
#include "rasterizer/rasterizer.h"
#include "rasterizer/rasterizer_console_vars.h"
#include <xtl.h>
#include "rasterizer/xbox/rasterizer_xbox_pixel_shader.h"

/* ---------- constants */

/* ---------- macros */

/* ---------- structures */

/* ---------- prototypes */

struct bitmap_data *bitmap_group_try_and_get_bitmap(
	long bitmap_group_index,
	short bitmap_index);

void rasterizer_set_target(
	word target,
	boolean use_depth_buffer,
	boolean clear_color,
	boolean clear_depth,
	boolean clear_stencil);

void rasterizer_set_target_as_texture(
	short stage,
	long target,
	boolean filtered);

/* port: the definition's type (rasterizer_xbox.h), which WebAssembly calls
it by */
boolean rasterizer_set_texture_bitmap_data(
	short stage,
	struct bitmap_data const *bitmap);

void rasterizer_set_vertex_shader_permutation(
	short vertex_type,
	short permutation,
	boolean one_node);

void rasterizer_set_pixel_shader(
	struct pixel_shader_definition const *definition);

void SetRenderStateSmart(
	unsigned long state,
	unsigned long value);

/* ---------- globals */

extern void *global_d3d_device;
extern RECORDER_LOCAL struct pixel_shader_definition pixel_shader;

static boolean bss_00465e27 = {0};

/* port (Halo 360 FPS): the blips not yet drawn, all of one bitmap: drawn together. Each was a draw of its own, 20 us of the
console's game thread, and a fight has thirty of them */
#define MOTION_SENSOR_BLIPS_AT_ONCE 64
static struct
{
	struct bitmap_data *bitmap;
	short count;
	struct
	{
		real_point2d position;
		real radius;
		real_rgb_color color;
	} blips[MOTION_SENSOR_BLIPS_AT_ONCE];
} motion_sensor_blips;

static void motion_sensor_blips_draw(
	void)
{
	short index;

	if (motion_sensor_blips.count)
	{
		rasterizer_set_texture_bitmap_data(0, motion_sensor_blips.bitmap);
		IDirect3DDevice8_Begin(global_d3d_device, D3DPT_QUADLIST);
		for (index = 0; index < motion_sensor_blips.count; index++)
		{
			real x = motion_sensor_blips.blips[index].position.x;
			real y = motion_sensor_blips.blips[index].position.y;
			real radius = motion_sensor_blips.blips[index].radius;
			real_rgb_color const *color = &motion_sensor_blips.blips[index].color;

			IDirect3DDevice8_SetVertexData4f(global_d3d_device, 9, color->red, color->green, color->blue, 1.0f);
			IDirect3DDevice8_SetVertexData2s(global_d3d_device, 4, 0, 0);
			IDirect3DDevice8_SetVertexData2f(global_d3d_device, 0, x - radius, y + radius);
			IDirect3DDevice8_SetVertexData2s(global_d3d_device, 4, 1, 0);
			IDirect3DDevice8_SetVertexData2f(global_d3d_device, 0, x + radius, y + radius);
			IDirect3DDevice8_SetVertexData2s(global_d3d_device, 4, 1, 1);
			IDirect3DDevice8_SetVertexData2f(global_d3d_device, 0, x + radius, y - radius);
			IDirect3DDevice8_SetVertexData2s(global_d3d_device, 4, 0, 1);
			IDirect3DDevice8_SetVertexData2f(global_d3d_device, 0, x - radius, y - radius);
		}
		IDirect3DDevice8_End(global_d3d_device);
	}
	motion_sensor_blips.count = 0;

	return;
}

#ifdef HALO_XENON
/* port (Halo 360 FPS, 2026-12-24): the sweep, its texture scale times as small as the sensor, on a chip that has a black or a white border only.
Around the texture the Xbox has the border's colour, 0x46000000: nothing is added, and the blips stay at 0x46 of 255. With a black border they
went out: until the ring had come to them, at the start of every sweep, the enemies outside it were gone from the sensor. So the texture is drawn
where it lies, and the frame around it with its corner's texel, which is black with 0x44. (Its edge as a clamped texture has it will not do: the
ring touches it, and would leave four streaks) */
static void motion_sensor_sweep_vertex(
	real x,
	real y,
	real u,
	real v)
{
	IDirect3DDevice8_SetVertexData2f(global_d3d_device, 4, u, v);
	IDirect3DDevice8_SetVertexData2f(global_d3d_device, 0, x, y);

	return;
}

static void motion_sensor_sweep_quad(
	real left,
	real right,
	real bottom,
	real top,
	real u_left,
	real u_right,
	real v_bottom,
	real v_top)
{
	if (left < right && bottom < top)
	{
		motion_sensor_sweep_vertex(left, top, u_left, v_top);
		motion_sensor_sweep_vertex(right, top, u_right, v_top);
		motion_sensor_sweep_vertex(right, bottom, u_right, v_bottom);
		motion_sensor_sweep_vertex(left, bottom, u_left, v_bottom);
	}

	return;
}

static void motion_sensor_sweep_draw(
	real scale)
{
	/* (the sensor's edges, as the sweep's one quad has them elsewhere: u falls from left to right, v grows from top to bottom) */
	real const left = -1.015625f, right = 1.046875f, bottom = -1.015625f, top = 1.046875f;
	real const reach = scale > 1.0f ? 0.5f : scale * 0.5f; /* how far from its middle the texture is seen */
	real const margin = scale > 1.0f ? (right - left) * (1.0f - 1.0f / scale) * 0.5f : 0.0f; /* the frame's width */
	real const corner = 0.5f / 64.0f; /* (the middle of the corner's texel) */

	IDirect3DDevice8_SetTextureStageState(global_d3d_device, 0, D3DTSS_ADDRESSU, D3DTADDRESS_CLAMP);
	IDirect3DDevice8_SetTextureStageState(global_d3d_device, 0, D3DTSS_ADDRESSV, D3DTADDRESS_CLAMP);
	IDirect3DDevice8_Begin(global_d3d_device, D3DPT_QUADLIST);
	IDirect3DDevice8_SetVertexData4f(global_d3d_device, 9, 0.4588f, 0.7294f, 1.0f, 1.0f);
	motion_sensor_sweep_quad(left + margin, right - margin, bottom + margin, top - margin,
		0.5f + reach, 0.5f - reach, 0.5f + reach, 0.5f - reach);
	motion_sensor_sweep_quad(left, left + margin, bottom, top, corner, corner, corner, corner);
	motion_sensor_sweep_quad(right - margin, right, bottom, top, corner, corner, corner, corner);
	motion_sensor_sweep_quad(left + margin, right - margin, top - margin, top, corner, corner, corner, corner);
	motion_sensor_sweep_quad(left + margin, right - margin, bottom, bottom + margin, corner, corner, corner, corner);
	IDirect3DDevice8_End(global_d3d_device);

	return;
}
#endif

/* ---------- public code */

void _rasterizer_hud_motion_sensor_blip_begin(
	void)
{
	struct bitmap_data *blip_bitmap;
	struct bitmap_data *large_blip_bitmap;
	real vertex_constants[5][4];

	blip_bitmap = bitmap_group_try_and_get_bitmap(
		interface_get_tag_index(_interface_bitmap_motion_blip),
		0);
	large_blip_bitmap = bitmap_group_try_and_get_bitmap(
		interface_get_tag_index(_interface_bitmap_iface_map1),
		0);

	match_assert(
		"c:\\halo\\SOURCE\\rasterizer\\xbox\\rasterizer_xbox_motion_sensor.c",
		27,
		global_d3d_device);

	bss_00465e27 = FALSE;
	motion_sensor_blips.count = 0; /* port (Halo 360 FPS) */
	if (rasterizer_debug_options.draw_hud_motion_sensor &&
		_texture_cache_bitmap_get_hardware_format(blip_bitmap, FALSE, TRUE) &&
		_texture_cache_bitmap_get_hardware_format(large_blip_bitmap, FALSE, TRUE))
	{
		bss_00465e27 = TRUE;
		rasterizer_set_target(4, FALSE, FALSE, TRUE, FALSE);
		rasterizer_set_texture_bitmap_data(0, blip_bitmap);

		IDirect3DDevice8_SetTextureStageState(
			global_d3d_device,
			0,
			D3DTSS_ADDRESSU,
			D3DTADDRESS_BORDER);
		IDirect3DDevice8_SetTextureStageState(
			global_d3d_device,
			0,
			D3DTSS_ADDRESSV,
			D3DTADDRESS_BORDER);
		IDirect3DDevice8_SetTextureStageState(
			global_d3d_device,
			0,
			D3DTSS_MAGFILTER,
			D3DTEXF_LINEAR);
		IDirect3DDevice8_SetTextureStageState(
			global_d3d_device,
			0,
			D3DTSS_MINFILTER,
			D3DTEXF_LINEAR);
		IDirect3DDevice8_SetTextureStageState(
			global_d3d_device,
			0,
			D3DTSS_MIPFILTER,
			D3DTEXF_POINT);

		IDirect3DDevice8_SetRenderState(
			global_d3d_device,
			D3DRS_CULLMODE,
			0x901);
		IDirect3DDevice8_SetRenderState(
			global_d3d_device,
			D3DRS_COLORWRITEENABLE,
			D3DCOLORWRITEENABLE_RED |
			D3DCOLORWRITEENABLE_GREEN |
			D3DCOLORWRITEENABLE_BLUE);
		IDirect3DDevice8_SetRenderState(
			global_d3d_device,
			D3DRS_ALPHABLENDENABLE,
			TRUE);
		IDirect3DDevice8_SetRenderState(
			global_d3d_device,
			D3DRS_SRCBLEND,
			D3DBLEND_ONE);
		IDirect3DDevice8_SetRenderState(
			global_d3d_device,
			D3DRS_DESTBLEND,
			D3DBLEND_ONE);
		IDirect3DDevice8_SetRenderState(
			global_d3d_device,
			D3DRS_BLENDOP,
			D3DBLENDOP_ADD);
		IDirect3DDevice8_SetRenderState(
			global_d3d_device,
			D3DRS_ALPHATESTENABLE,
			FALSE);
		IDirect3DDevice8_SetRenderState(
			global_d3d_device,
			D3DRS_ZENABLE,
			FALSE);
		IDirect3DDevice8_SetRenderState(
			global_d3d_device,
			D3DRS_ZBIAS,
			0);

		rasterizer_set_vertex_shader_permutation(4, 8, FALSE);

		vertex_constants[0][0] = 1.0f;
		vertex_constants[0][1] = 0.0f;
		vertex_constants[0][2] = 0.0f;
		vertex_constants[0][3] = 0.0f;
		vertex_constants[1][0] = 0.0f;
		vertex_constants[1][1] = 1.0f;
		vertex_constants[1][2] = 0.0f;
		vertex_constants[1][3] = 0.0f;
		vertex_constants[2][0] = 0.0f;
		vertex_constants[2][1] = 0.0f;
		vertex_constants[2][2] = 1.0f;
		vertex_constants[2][3] = 0.0f;
		vertex_constants[3][0] = 0.0f;
		vertex_constants[3][1] = 0.0f;
		vertex_constants[3][2] = 0.0f;
		vertex_constants[3][3] = 1.0f;
		vertex_constants[4][0] = 1.0f;
		vertex_constants[4][1] = 1.0f;
		vertex_constants[4][2] = 0.0f;
		vertex_constants[4][3] = 1.0f;
		IDirect3DDevice8_SetVertexShaderConstant(
			global_d3d_device,
			-68,
			vertex_constants,
			5);

		csmemset(&pixel_shader, 0, sizeof(pixel_shader));
		pixel_shader.texture_modes = 1;
		pixel_shader.combiner_count = 1;
		pixel_shader.final_combiner_inputs_abcd = 0x08040000;
		rasterizer_set_pixel_shader(&pixel_shader);
	}

	return;
}

void _rasterizer_hud_motion_sensor_blip_draw(
	real_point2d const *position,
	real intensity,
	real size,
	real_rgb_color const *color,
	boolean large_blip)
{
	struct bitmap_data *blip_bitmap;
	struct bitmap_data *large_blip_bitmap;
	real_point2d scaled_position;
	real radius;

	blip_bitmap = bitmap_group_try_and_get_bitmap(
		interface_get_tag_index(_interface_bitmap_motion_blip),
		0);
	large_blip_bitmap = bitmap_group_try_and_get_bitmap(
		interface_get_tag_index(_interface_bitmap_iface_map1),
		0);

	match_assert(
		"c:\\halo\\SOURCE\\rasterizer\\xbox\\rasterizer_xbox_motion_sensor.c",
		109,
		global_d3d_device);

	if (rasterizer_debug_options.draw_hud_motion_sensor && bss_00465e27)
	{
		struct bitmap_data *bitmap = large_blip ? large_blip_bitmap : blip_bitmap;

		/* port (Halo 360 FPS): kept until the next with another bitmap, or the last (motion_sensor_blips_draw) */
		if (motion_sensor_blips.count &&
			(motion_sensor_blips.bitmap != bitmap || motion_sensor_blips.count == MOTION_SENSOR_BLIPS_AT_ONCE))
		{
			motion_sensor_blips_draw();
		}
		radius = size * 0.0625f;
		scaled_position.x = position->x * -0.03125f;
		scaled_position.y = position->y * -0.03125f;
		motion_sensor_blips.bitmap = bitmap;
		motion_sensor_blips.blips[motion_sensor_blips.count].position = scaled_position;
		motion_sensor_blips.blips[motion_sensor_blips.count].radius = radius;
		motion_sensor_blips.blips[motion_sensor_blips.count].color.red = color->red * intensity;
		motion_sensor_blips.blips[motion_sensor_blips.count].color.green = color->green * intensity;
		motion_sensor_blips.blips[motion_sensor_blips.count].color.blue = color->blue * intensity;
		motion_sensor_blips.count++;
	}

	return;
}

void _rasterizer_hud_motion_sensor_blip_end(
	real_point2d const *center,
	real scale)
{
	struct bitmap_data *sweep_bitmap;
	struct bitmap_data *sweep_mask_bitmap;
	real vertex_constants[5][4];
	real half_scale;
	real high;
	real low;
	real radius;
	short height;
	short width;

	sweep_bitmap = bitmap_group_try_and_get_bitmap(
		interface_get_tag_index(_interface_bitmap_motion_sweep),
		0);
	sweep_mask_bitmap = bitmap_group_try_and_get_bitmap(
		interface_get_tag_index(_interface_bitmap_motion_sweep_mask),
		0);

	match_assert(
		"c:\\halo\\SOURCE\\rasterizer\\xbox\\rasterizer_xbox_motion_sensor.c",
		156,
		global_d3d_device);

	if (rasterizer_debug_options.draw_hud_motion_sensor)
	{
		motion_sensor_blips_draw(); /* port (Halo 360 FPS) */
		if (bss_00465e27 &&
			_texture_cache_bitmap_get_hardware_format(sweep_bitmap, FALSE, TRUE) &&
			_texture_cache_bitmap_get_hardware_format(sweep_mask_bitmap, FALSE, TRUE))
		{
			rasterizer_set_texture_bitmap_data(0, sweep_bitmap);
			IDirect3DDevice8_SetTextureStageState(
				global_d3d_device,
				0,
				D3DTSS_ADDRESSU,
				D3DTADDRESS_BORDER);
			IDirect3DDevice8_SetTextureStageState(
				global_d3d_device,
				0,
				D3DTSS_ADDRESSV,
				D3DTADDRESS_BORDER);
			IDirect3DDevice8_SetTextureStageState(
				global_d3d_device,
				0,
				D3DTSS_BORDERCOLOR,
				0x46000000);
			IDirect3DDevice8_SetTextureStageState(
				global_d3d_device,
				0,
				D3DTSS_MAGFILTER,
				D3DTEXF_LINEAR);
			IDirect3DDevice8_SetTextureStageState(
				global_d3d_device,
				0,
				D3DTSS_MINFILTER,
				D3DTEXF_LINEAR);
			IDirect3DDevice8_SetTextureStageState(
				global_d3d_device,
				0,
				D3DTSS_MIPFILTER,
				D3DTEXF_POINT);

			IDirect3DDevice8_SetRenderState(
				global_d3d_device,
				D3DRS_CULLMODE,
				0x901);
			IDirect3DDevice8_SetRenderState(
				global_d3d_device,
				D3DRS_COLORWRITEENABLE,
				D3DCOLORWRITEENABLE_RED |
				D3DCOLORWRITEENABLE_GREEN |
				D3DCOLORWRITEENABLE_BLUE);
			IDirect3DDevice8_SetRenderState(
				global_d3d_device,
				D3DRS_ALPHABLENDENABLE,
				TRUE);
			IDirect3DDevice8_SetRenderState(
				global_d3d_device,
				D3DRS_SRCBLEND,
				D3DBLEND_ONE);
			IDirect3DDevice8_SetRenderState(
				global_d3d_device,
				D3DRS_DESTBLEND,
				D3DBLEND_SRCALPHA);
			IDirect3DDevice8_SetRenderState(
				global_d3d_device,
				D3DRS_BLENDOP,
				D3DBLENDOP_ADD);
			IDirect3DDevice8_SetRenderState(
				global_d3d_device,
				D3DRS_ALPHATESTENABLE,
				FALSE);
			IDirect3DDevice8_SetRenderState(
				global_d3d_device,
				D3DRS_ZENABLE,
				FALSE);
			IDirect3DDevice8_SetRenderState(
				global_d3d_device,
				D3DRS_ZBIAS,
				0);
			rasterizer_set_vertex_shader_permutation(4, 8, FALSE);

			vertex_constants[0][0] = 1.0f;
			vertex_constants[0][1] = 0.0f;
			vertex_constants[0][2] = 0.0f;
			vertex_constants[0][3] = 0.0f;
			vertex_constants[1][0] = 0.0f;
			vertex_constants[1][1] = 1.0f;
			vertex_constants[1][2] = 0.0f;
			vertex_constants[1][3] = 0.0f;
			vertex_constants[2][0] = 0.0f;
			vertex_constants[2][1] = 0.0f;
			vertex_constants[2][2] = 1.0f;
			vertex_constants[2][3] = 0.0f;
			vertex_constants[3][0] = 0.0f;
			vertex_constants[3][1] = 0.0f;
			vertex_constants[3][2] = 0.0f;
			vertex_constants[3][3] = 1.0f;
			vertex_constants[4][0] = 1.0f;
			vertex_constants[4][1] = 1.0f;
			vertex_constants[4][2] = 0.0f;
			vertex_constants[4][3] = 1.0f;
			IDirect3DDevice8_SetVertexShaderConstant(
				global_d3d_device,
				-68,
				vertex_constants,
				5);

			csmemset(&pixel_shader, 0, sizeof(pixel_shader));
			pixel_shader.texture_modes = 1;
			pixel_shader.combiner_count = 1;
			pixel_shader.rgb_inputs[0] = 0x08040000;
			pixel_shader.rgb_outputs[0] = 0xC0;
			pixel_shader.alpha_inputs[0] = 0x18140000;
			pixel_shader.alpha_outputs[0] = 0xC0;
			pixel_shader.final_combiner_inputs_abcd = 0xC;
			pixel_shader.final_combiner_inputs_efg = 0x1C00;
			rasterizer_set_pixel_shader(&pixel_shader);

#ifdef HALO_XENON
			motion_sensor_sweep_draw(scale);
#else
			IDirect3DDevice8_Begin(global_d3d_device, D3DPT_TRIANGLEFAN);
			IDirect3DDevice8_SetVertexData4f(
				global_d3d_device,
				9,
				0.4588f,
				0.7294f,
				1.0f,
				1.0f);
			half_scale = scale * 0.5f;
			low = 0.5f - half_scale;
			high = 0.5f + half_scale;
			IDirect3DDevice8_SetVertexData2f(global_d3d_device, 4, high, low);
			IDirect3DDevice8_SetVertexData2f(global_d3d_device, 0, -1.015625f, 1.046875f);
			IDirect3DDevice8_SetVertexData2f(global_d3d_device, 4, low, low);
			IDirect3DDevice8_SetVertexData2f(global_d3d_device, 0, 1.046875f, 1.046875f);
			IDirect3DDevice8_SetVertexData2f(global_d3d_device, 4, low, high);
			IDirect3DDevice8_SetVertexData2f(global_d3d_device, 0, 1.046875f, -1.015625f);
			IDirect3DDevice8_SetVertexData2f(global_d3d_device, 4, high, high);
			IDirect3DDevice8_SetVertexData2f(global_d3d_device, 0, -1.015625f, -1.015625f);
			IDirect3DDevice8_End(global_d3d_device);
#endif

			rasterizer_set_texture_bitmap_data(0, sweep_mask_bitmap);
			IDirect3DDevice8_SetRenderState(
				global_d3d_device,
				D3DRS_ALPHABLENDENABLE,
				TRUE);
			IDirect3DDevice8_SetRenderState(
				global_d3d_device,
				D3DRS_SRCBLEND,
				D3DBLEND_ZERO);
			IDirect3DDevice8_SetRenderState(
				global_d3d_device,
				D3DRS_DESTBLEND,
				D3DBLEND_SRCALPHA);

			csmemset(&pixel_shader, 0, sizeof(pixel_shader));
			pixel_shader.texture_modes = 1;
			pixel_shader.combiner_count = 1;
			pixel_shader.final_combiner_inputs_abcd = 8;
			pixel_shader.final_combiner_inputs_efg = 0x1800;
			rasterizer_set_pixel_shader(&pixel_shader);

			IDirect3DDevice8_Begin(global_d3d_device, D3DPT_TRIANGLEFAN);
			IDirect3DDevice8_SetVertexData4f(
				global_d3d_device,
				9,
				0.4f,
				0.8f,
				0.4f,
				1.0f);
			IDirect3DDevice8_SetVertexData2f(global_d3d_device, 4, 1.0f, 0.0f);
			IDirect3DDevice8_SetVertexData2f(global_d3d_device, 0, -1.015625f, 1.046875f);
			IDirect3DDevice8_SetVertexData2f(global_d3d_device, 4, 0.0f, 0.0f);
			IDirect3DDevice8_SetVertexData2f(global_d3d_device, 0, 1.046875f, 1.046875f);
			IDirect3DDevice8_SetVertexData2f(global_d3d_device, 4, 0.0f, 1.0f);
			IDirect3DDevice8_SetVertexData2f(global_d3d_device, 0, 1.046875f, -1.015625f);
			IDirect3DDevice8_SetVertexData2f(global_d3d_device, 4, 1.0f, 1.0f);
			IDirect3DDevice8_SetVertexData2f(global_d3d_device, 0, -1.015625f, -1.015625f);
			IDirect3DDevice8_End(global_d3d_device);

			rasterizer_set_target(
				global_window_parameters.rasterizer_target,
				FALSE,
				FALSE,
				FALSE,
				TRUE);
			rasterizer_set_target_as_texture(0, 4, FALSE);
			IDirect3DDevice8_SetTextureStageState(global_d3d_device, 0, D3DTSS_ADDRESSU, D3DTADDRESS_CLAMP);
			IDirect3DDevice8_SetTextureStageState(global_d3d_device, 0, D3DTSS_ADDRESSV, D3DTADDRESS_CLAMP);
			IDirect3DDevice8_SetTextureStageState(global_d3d_device, 0, D3DTSS_MAGFILTER, D3DTEXF_LINEAR);
			IDirect3DDevice8_SetTextureStageState(global_d3d_device, 0, D3DTSS_MINFILTER, D3DTEXF_LINEAR);
			IDirect3DDevice8_SetTextureStageState(global_d3d_device, 0, D3DTSS_MIPFILTER, D3DTEXF_POINT);
			IDirect3DDevice8_SetTextureStageState(global_d3d_device, 0, D3DTSS_BORDERCOLOR, 0);
			IDirect3DDevice8_SetRenderState(global_d3d_device, D3DRS_CULLMODE, 0x901);
			IDirect3DDevice8_SetRenderState(
				global_d3d_device,
				D3DRS_COLORWRITEENABLE,
				D3DCOLORWRITEENABLE_RED |
				D3DCOLORWRITEENABLE_GREEN |
				D3DCOLORWRITEENABLE_BLUE);
			SetRenderStateSmart(0x3B, TRUE);
			SetRenderStateSmart(0x3E, TRUE);
			SetRenderStateSmart(0x3F, 0x303);
			SetRenderStateSmart(0x4A, 0x8006);
			SetRenderStateSmart(0x3C, FALSE);
			SetRenderStateSmart(0x7B, FALSE);
			IDirect3DDevice8_SetRenderState(global_d3d_device, D3DRS_ZBIAS, 0);
			rasterizer_set_vertex_shader_permutation(4, 8, FALSE);

			width = global_window_parameters.camera.viewport_bounds.x1 - global_window_parameters.camera.viewport_bounds.x0;
			height = global_window_parameters.camera.viewport_bounds.y1 - global_window_parameters.camera.viewport_bounds.y0;
			vertex_constants[0][0] = 2.0f / width;
			vertex_constants[0][1] = 0.0f;
			vertex_constants[0][2] = 0.0f;
			vertex_constants[0][3] = -1.0f - 1.0f / width;
			vertex_constants[1][0] = 0.0f;
			vertex_constants[1][1] = -2.0f / height;
			vertex_constants[1][2] = 0.0f;
			vertex_constants[1][3] = 1.0f + 1.0f / height;
			vertex_constants[2][0] = 0.0f;
			vertex_constants[2][1] = 0.0f;
			vertex_constants[2][2] = 0.0f;
			vertex_constants[2][3] = 0.5f;
			vertex_constants[3][0] = 0.0f;
			vertex_constants[3][1] = 0.0f;
			vertex_constants[3][2] = 0.0f;
			vertex_constants[3][3] = 1.0f;
			vertex_constants[4][0] = 1.0f;
			vertex_constants[4][1] = 1.0f;
			vertex_constants[4][2] = 0.0f;
			vertex_constants[4][3] = 1.0f;
			IDirect3DDevice8_SetVertexShaderConstant(
				global_d3d_device,
				-68,
				vertex_constants,
				5);

			csmemset(&pixel_shader, 0, sizeof(pixel_shader));
			pixel_shader.texture_modes = 1;
			pixel_shader.combiner_count = 1;
			pixel_shader.final_combiner_inputs_abcd = 8;
			pixel_shader.final_combiner_inputs_efg = 0x1800;
			rasterizer_set_pixel_shader(&pixel_shader);

			radius = local_player_count() > 1 ? 32.0f : 42.0f;
			IDirect3DDevice8_Begin(global_d3d_device, D3DPT_TRIANGLEFAN);
			IDirect3DDevice8_SetVertexData2s(global_d3d_device, 4, 0, 0);
			IDirect3DDevice8_SetVertexData2f(
				global_d3d_device,
				0,
				center->x - radius,
				center->y - radius);
			IDirect3DDevice8_SetVertexData2s(global_d3d_device, 4, 1, 0);
			IDirect3DDevice8_SetVertexData2f(
				global_d3d_device,
				0,
				center->x + radius,
				center->y - radius);
			IDirect3DDevice8_SetVertexData2s(global_d3d_device, 4, 1, 1);
			IDirect3DDevice8_SetVertexData2f(
				global_d3d_device,
				0,
				center->x + radius,
				center->y + radius);
			IDirect3DDevice8_SetVertexData2s(global_d3d_device, 4, 0, 1);
			IDirect3DDevice8_SetVertexData2f(
				global_d3d_device,
				0,
				center->x - radius,
				center->y + radius);
			IDirect3DDevice8_End(global_d3d_device);
			return;
		}
	}

	if (rasterizer_debug_options.draw_hud_motion_sensor && bss_00465e27)
	{
		rasterizer_set_target(
			global_window_parameters.rasterizer_target,
			FALSE,
			FALSE,
			FALSE,
			TRUE);
	}

	return;
}

/* ---------- private code */
