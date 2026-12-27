/*
XBOX_TEXTURE_CACHE.C

symbols in this file:
001AE410 0020:
	_texture_cache_delete (0000)
001AE430 0010:
	_texture_cache_open (0000)
001AE440 0010:
	_texture_cache_idle (0000)
001AE450 0090:
	_texture_cache_bitmap_new (0000)
001AE4E0 0040:
	_texture_cache_bitmap_delete (0000)
001AE520 00e0:
	_texture_cache_steal_memory (0000)
001AE600 0060:
	_texture_cache_return_memory (0000)
001AE660 0030:
	_texture_cache_name_block_proc (0000)
001AE690 0090:
	_bitmap_format_to_d3d_format (0000)
001AE720 0090:
	_bitmap_format_to_d3d_linear_format (0000)
001AE7B0 0030:
	_compare (0000)
001AE7E0 0010:
	_IDirect3DDevice8_IsBusy@4 (0000)
001AE7F0 0010:
	_IDirect3DDevice8_KickPushBuffer@4 (0000)
001AE800 0010:
	_IDirect3DBaseTexture8_IsBusy@4 (0000)
001AE810 0010:
	_IDirect3DBaseTexture8_Register@8 (0000)
001AE820 0020:
	_texture_cache_flush (0000)
001AE840 0040:
	_texture_cache_locked_block_proc (0000)
001AE880 00a0:
	_texture_cache_delete_block_proc (0000)
001AE920 0150:
	_texture_cache_initialize_hardware_format (0000)
001AEA70 0100:
	_render_inverse_transform_screen_point (0000)
001AEB70 00b0:
	_texture_cache_new (0000)
001AEC20 0050:
	_texture_cache_close (0000)
001AEC70 00e0:
	_texture_cache_start_loading_bitmap (0000)
001AED50 0310:
	_texture_cache_debug_render (0000)
001AF060 01f0:
	__texture_cache_bitmap_get_hardware_format (0000)
002A7BD0 0090:
	_bitmap_d3d_format_tables (0000)
002A7C60 002e:
	??_C@_0CO@EKKOPCBA@?$CBTEST_FLAG?$CIbitmap?9?$DOflags?0?5_bitma@ (0000)
002A7C90 002a:
	??_C@_0CK@BDDINKJM@c?3?2halo?2SOURCE?2cache?2xbox_textur@ (0000)
002A7CBC 002a:
	??_C@_0CK@MBCIMJKB@?$CBxbox_texture_cache_globals?4stol@ (0000)
002A7CE8 0017:
	??_C@_0BH@KHBOCJGF@remaining_page_count?$DO0?$AA@ (0000)
002A7D00 0029:
	??_C@_0CJ@MMJPDHMC@xbox_texture_cache_globals?4stole@ (0000)
002A7D2C 0014:
	??_C@_0BE@ILIIMHBE@table?$FLformat?$FN?$CB?$DNNONE?$AA@ (0000)
002A7D40 0030:
	??_C@_0DA@KFGIBCJF@texture?9?$DObitmap?9?$DOcache_block_ind@ (0000)
002A7D70 0028:
	??_C@_0CI@OLENPGPB@xbox_texture_cache_globals?4base_@ (0000)
002A7D98 0021:
	??_C@_0CB@NHIMPHNC@xbox_texture_cache_globals?4cache@ (0000)
002A7DBC 0013:
	??_C@_0BD@GPJOJANJ@xbox?5texture?5cache?$AA@ (0000)
002A7DD0 0024:
	??_C@_0CE@IHAAKOAF@xbox_texture_cache_globals?4textu@ (0000)
002A7DF4 000d:
	??_C@_0N@HJPPIHML@xbox?5texture?$AA@ (0000)
002A7E04 0025:
	??_C@_0CF@LJFHGILO@new_texture_index?$DN?$DNcache_block_i@ (0000)
002A7E2C 000b:
	??_C@_0L@PCGBDGNI@?$HMt?$CFd?$HMt?$CFs?$CFs?$AA@ (0000)
002A7E38 0044:
	??_C@_0EE@BCDFBEJK@YOU?5GOT?5STABBED?$CB?$CB?$CB?$CB?5double?9click@ (0000)
004D1198 1618:
	_texture_cache_debug_bitmaps (0000)
	_xbox_texture_cache_globals (1600)
	_texture_cache_debug_options (1610)
	_debug_texture_cache (1612)
*/

/* ---------- headers */

#include "cseries/cseries.h"
#include "cseries/cseries_windows.h"
#include "cseries/errors.h"
#include "cseries/sort.h"
#include "bitmaps/bitmap_group.h"
#include "bitmaps/bitmaps.h"
#include "cache/cache_files.h"
#include "cache/texture_cache.h"
#include "cache/physical_memory_map.h"
#include "interface/interface.h"
#include "interface/terminal.h"
#include "main/console.h"
#include "math/integer_math.h"
#include "memory/data.h"
#include "memory/lruv_cache.h"
#include "levels/cache_no_room.h" /* port: game/source/levels/cache_no_room.c (Halo 360 FPS: one line in the log, no file) */
#include "rasterizer/rasterizer.h"
#include "rasterizer/rasterizer_swizzle.h"
#include "rasterizer/xbox/rasterizer_xbox.h"
#include "rasterizer/xbox/rasterizer_xbox_internal.h"
#include "render/render.h"
#include "render/render_debug.h"
#include "scenario/scenario.h"
#include "sound/sound_manager.h"
#include "tag_files/tag_files.h"
#include "tag_files/tag_groups.h"
#include "text/draw_string.h"
#include <xtl.h>
#include "other_maps/custom_edition_cache.h" /* port: game/source/other_maps/custom_edition_cache.c */
#include "other_maps/mcc_cache.h" /* port: game/source/other_maps/mcc_cache.h */
#include "other_maps/mcc_texture_cache.h" /* port: game/source/other_maps/mcc_texture_cache.h */

#ifdef HALO_ANDROID
#include "android_ce_texture_cache.h" /* port: port/linux/game/android_ce_texture_cache.c */
#include "../../port/android/include/android_render_policy.h" /* port: Android chip policy */
#endif
#include "drawing/draw_mt_particles.h" /* Halo 360 FPS: game/source/drawing/draw_mt_particles.c (HALO_XENON_DRAW_MT_PARTICLES) */
#include "drawing/draw_geometry_slots.h" /* Halo 360 FPS draw-blocks bit 0x8 */
#include "drawing/draw_parts.h" /* Halo 360 FPS: a texture missing while several threads draw */
#include "drawing/texture_cache_drawn_rule.h" /* Halo 360 FPS draw-reads 0x1000: the drawing's miss rule */
#include "bitmaps/bitmap_group_lookup.h" /* Halo 360 FPS: the planted default texture (below) */
#include "structures/structure_bsp_definitions.h" /* Halo 360 FPS: the planted default texture (below) */
#include "drawing/draw_reads.h" /* Halo 360 FPS: game/source/drawing/draw_reads.c (the drawing only draws) */
int tick_job_semantics(void); /* Halo 360 FPS: game/source/scheduler/tick_jobs.c (whether the step's jobs run) */
void tick_shared_enter(void); void tick_shared_leave(void); /* (and their lock) */
#include "levels/texture_ahead.h" /* Halo 360 FPS: game/source/levels/texture_ahead.c */
#ifdef HALO_XENON
#include "xbox360/graphics/xenon_stored_texture.h" /* Halo 360 FPS: textures in the GPU's form in the cache itself */
#include "drawing/sprite_box.h" /* port: game/source/drawing/sprite_box.c (Halo 360 FPS: the part of a sprite that shows) */
#endif

/* ---------- constants */

typedef char verify_xbox_texture_cache_size[
	HALO_PORT_TEXTURE_CACHE_SIZE == HALO_PORT_TEXTURE_CACHE_PAGE_COUNT * 0x4000 ? 1 : -1];

enum
{
	/* port: the native builds' larger cache (halo_port_capacity.h) */
	XBOX_TEXTURE_CACHE_PAGE_COUNT = HALO_PORT_TEXTURE_CACHE_PAGE_COUNT,
	XBOX_TEXTURE_CACHE_PAGE_SIZE_BITS = 14,
	XBOX_TEXTURE_CACHE_PAGE_SIZE = 1 << XBOX_TEXTURE_CACHE_PAGE_SIZE_BITS,
	XBOX_TEXTURE_CACHE_STEAL_GUARD_SIZE = 0x104000,
	XBOX_TEXTURE_CACHE_STEALABLE_PAGE_COUNT =
		XBOX_TEXTURE_CACHE_PAGE_COUNT -
		2 * (XBOX_TEXTURE_CACHE_STEAL_GUARD_SIZE / XBOX_TEXTURE_CACHE_PAGE_SIZE),
	XBOX_TEXTURE_CACHE_ENTRY_SIZE = 0x20,
	XBOX_TEXTURE_CACHE_SIZE = HALO_PORT_TEXTURE_CACHE_SIZE,
	XBOX_TEXTURE_CACHE_PROTECTION = 0x404,
};

enum
{
	_bitmap_type_2d,
	_bitmap_type_3d,
	_bitmap_type_cube_map,
	NUMBER_OF_BITMAP_TYPES,
};

enum
{
	_bitmap_format_a8,
	_bitmap_format_y8,
	_bitmap_format_ay8,
	_bitmap_format_a8y8,
	_bitmap_format_unused1,
	_bitmap_format_unused2,
	_bitmap_format_r5g6b5,
	_bitmap_format_unused3,
	_bitmap_format_a1r5g5b5,
	_bitmap_format_a4r4g4b4,
	_bitmap_format_x8r8g8b8,
	_bitmap_format_a8r8g8b8,
	_bitmap_format_unused4,
	_bitmap_format_unused5,
	_bitmap_format_dxt1,
	_bitmap_format_dxt3,
	_bitmap_format_dxt5,
	_bitmap_format_p8_bump,
	NUMBER_OF_BITMAP_FORMATS,
};

enum
{
	_bitmap_has_power_of_two_dimensions_bit,
	_bitmap_compressed_bit,
	_bitmap_palettized_bit,
	_bitmap_swizzled_bit,
	_bitmap_linear_bit,
	_bitmap_v16u16_bit,
	_bitmap_allocated_bit,
	_bitmap_cached_bit,
	NUMBER_OF_BITMAP_FLAGS,
};

enum
{
	_bitmap_d3d_format_table_regular,
	_bitmap_d3d_format_table_linear,
	NUMBER_OF_BITMAP_D3D_FORMAT_TABLES,
};

/* ---------- macros */

/* ---------- structures */

struct xbox_texture_cache_globals
{
	struct data_array *textures;
	byte *base_address;
	struct lruv_cache *cache;
	boolean stolen_memory;
};

struct xbox_texture_cache_texture
{
	short identifier;
	short read_request_handle;
	boolean loaded;
	boolean used;
	struct bitmap_data *bitmap;
	D3DBaseTexture hardware_format;
};

struct texture_cache_debug_options
{
	boolean graph;
	boolean list;
};

typedef char verify_xbox_texture_cache_textures_offset[
	offsetof(
		struct xbox_texture_cache_globals,
		textures) == 0 ? 1 : -1];
typedef char verify_xbox_texture_cache_base_address_offset[
	offsetof(
		struct xbox_texture_cache_globals,
		base_address) == 0x4 ? 1 : -1];
typedef char verify_xbox_texture_cache_cache_offset[
	offsetof(
		struct xbox_texture_cache_globals,
		cache) == 0x8 ? 1 : -1];
typedef char verify_xbox_texture_cache_stolen_memory_offset[
	offsetof(
		struct xbox_texture_cache_globals,
		stolen_memory) == 0xC ? 1 : -1];
typedef char verify_xbox_texture_cache_globals_size[
	sizeof(struct xbox_texture_cache_globals) == 0x10 ? 1 : -1];
#ifdef HALO_XENON
/* (defined with its explanation above texture_cache_start_loading_bitmap) */
extern volatile unsigned long xenon_texture_cache_generation;
#endif
typedef char verify_xbox_texture_cache_texture_loaded_offset[
	offsetof(
		struct xbox_texture_cache_texture,
		loaded) == 0x4 ? 1 : -1];
typedef char verify_xbox_texture_cache_texture_used_offset[
	offsetof(
		struct xbox_texture_cache_texture,
		used) == 0x5 ? 1 : -1];
typedef char verify_xbox_texture_cache_texture_bitmap_offset[
	offsetof(
		struct xbox_texture_cache_texture,
		bitmap) == 0x8 ? 1 : -1];
typedef char verify_xbox_texture_cache_texture_hardware_format_offset[
	offsetof(
		struct xbox_texture_cache_texture,
		hardware_format) == 0xC ? 1 : -1];
typedef char verify_xbox_texture_cache_texture_size[
	sizeof(struct xbox_texture_cache_texture) == 0x20 ? 1 : -1];
/* ---------- prototypes */

static boolean texture_cache_locked_block_proc(
	long block_index);
static void texture_cache_delete_block_proc(
	long block_index);
static const char *texture_cache_name_block_proc(
	long block_index);
long bitmap_format_to_d3d_format(
	short format,
	word flags);
long bitmap_format_to_d3d_linear_format(
	short format,
	word flags);
static boolean compare(
	struct bitmap_data *first,
	struct bitmap_data *second);
static void texture_cache_initialize_hardware_format(
	struct bitmap_data *bitmap,
	D3DBaseTexture *texture);
static void render_inverse_transform_screen_point(
	real_point2d const *screen_position,
	real_point3d *world_position,
	real_vector3d *world_vector);
static boolean texture_cache_start_loading_bitmap(
	struct bitmap_data *bitmap,
	boolean block);
static boolean texture_cache_bitmap_valid(
	struct bitmap_data *bitmap);

/* ---------- globals */

static const long bitmap_d3d_format_tables
	[NUMBER_OF_BITMAP_D3D_FORMAT_TABLES][NUMBER_OF_BITMAP_FORMATS] =
{
	{
		D3DFMT_A8,
		D3DFMT_L8,
		D3DFMT_AL8,
		D3DFMT_A8L8,
		NONE,
		NONE,
		D3DFMT_R5G6B5,
		NONE,
		D3DFMT_A1R5G5B5,
		D3DFMT_A4R4G4B4,
		D3DFMT_X8R8G8B8,
		D3DFMT_A8R8G8B8,
		NONE,
		NONE,
		D3DFMT_DXT1,
		D3DFMT_DXT3,
		D3DFMT_DXT5,
		D3DFMT_P8,
	},
	{
		D3DFMT_LIN_A8,
		D3DFMT_LIN_L8,
		D3DFMT_LIN_AL8,
		D3DFMT_LIN_A8L8,
		NONE,
		NONE,
		D3DFMT_LIN_R5G6B5,
		NONE,
		D3DFMT_LIN_A1R5G5B5,
		D3DFMT_LIN_A4R4G4B4,
		D3DFMT_LIN_X8R8G8B8,
		D3DFMT_LIN_A8R8G8B8,
		NONE,
		NONE,
		NONE,
		NONE,
		NONE,
		NONE,
	},
};
/* provisional name: the January map leaves this .bss array unnamed; it holds the debug
 * listing's cached bitmaps */
static struct bitmap_data *texture_cache_debug_bitmaps[XBOX_TEXTURE_CACHE_PAGE_COUNT];
static struct xbox_texture_cache_globals xbox_texture_cache_globals;
struct texture_cache_debug_options texture_cache_debug_options = {0};
boolean debug_texture_cache = FALSE;
static unsigned long texture_cache_last_failure_time = 0;

#ifdef HALO_XENON
/* Halo 360 FPS (2026-12-21): the GPU reads a texture where the cache holds it (xbox360/graphics/xenon_stored_texture.h). A block
given up that was drawn lately may still be read by it: it is waited for before the memory is written again. In a level whose
textures all fit, that is at the level's end only */
enum { FRAMES_THE_GPU_MAY_BE_BEHIND = 8 };
static boolean texture_cache_gpu_may_read = FALSE;

static void texture_cache_wait_for_gpu(
	void)
{
	if (texture_cache_gpu_may_read)
	{
		xenon_gpu_wait_drawn();
		texture_cache_gpu_may_read = FALSE;
	}

	return;
}

/* whether a bitmap's texels are put into the GPU's form as they arrive: not one the high-res HUD knows by them */
static boolean texture_cache_bitmap_is_placed(
	struct bitmap_data const *bitmap)
{
	extern boolean hud_hires_bitmap_known_by_texels(struct bitmap_data const *bitmap);

	return !hud_hires_bitmap_known_by_texels(bitmap);
}

/* (on the reading thread, the texels as the map's file has them) what shows of its sprites (game/source/drawing/sprite_box.h), then
the GPU's form */
static void texture_cache_read_finished(
	void *hardware_format)
{
	struct xbox_texture_cache_texture const *texture = (struct xbox_texture_cache_texture const *)
		((byte const *)hardware_format - offsetof(struct xbox_texture_cache_texture, hardware_format));

	sprite_boxes_make(texture->bitmap, texture->bitmap->base_address);
	xenon_stored_texture_place(hardware_format);

	return;
}
#endif

/* ---------- public code */

void texture_cache_delete(
	void)
{
#ifdef HALO_ANDROID
	/* port: release CE heap pixels before their bitmap owners disappear. */
	android_ce_texture_reset();
#endif
	data_dispose(xbox_texture_cache_globals.textures);
	lruv_delete(xbox_texture_cache_globals.cache);

	return;
}

void texture_cache_open(
	void)
{
	data_make_valid(xbox_texture_cache_globals.textures);

	return;
}

void texture_cache_idle(
	void)
{
	/* Halo 360 FPS draw-reads (bit 0x1000): not from the drawing, whose frame's begin asked: the frame's idle is the
	merge's (texture_cache_drawn_merge) */
	if (draw_reads_on(_draw_reads_texture_cache_bit) && draw_reads_in_drawing())
		return;
#ifdef HALO_ANDROID
	/* port: release the preceding frame's CE residency locks. */
	android_ce_texture_idle();
#endif
	lruv_idle(xbox_texture_cache_globals.cache);

	return;
}

void texture_cache_bitmap_new(
	long bitmap_tag_index,
	struct bitmap_data *bitmap)
{
	struct bitmap_group *bitmap_group;

	match_assert(
		"c:\\halo\\SOURCE\\cache\\xbox_texture_cache.c",
		157,
		!TEST_FLAG(bitmap->flags, _bitmap_cached_bit));
	SET_FLAG(bitmap->flags, _bitmap_cached_bit, TRUE);
	bitmap->cache_block_index = NONE;
	bitmap->base_address = NULL;
	bitmap->hardware_format = NULL;
	bitmap_group = bitmap_group_get(bitmap_tag_index);
	bitmap->pixels_offset += bitmap_group->pixel_data.file_offset;
	bitmap->pixels_size = bitmap_get_pixel_data_size(bitmap);
	bitmap->tag_index = bitmap_tag_index;
	bitmap->base_address = NULL;
	bitmap->hardware_format = NULL;
	bitmap->cache_block_index = NONE;

	return;
}

void texture_cache_bitmap_delete(
	struct bitmap_data *bitmap)
{
	long cache_block_index;

#ifdef HALO_ANDROID
	/* port: independent CE allocations have no Xbox LRU block index. */
	android_ce_texture_delete(bitmap);
#endif
	if (TEST_FLAG(bitmap->flags, _bitmap_cached_bit))
	{
		cache_block_index = bitmap->cache_block_index;
		if (cache_block_index != NONE)
		{
			lruv_block_delete(
				xbox_texture_cache_globals.cache,
				cache_block_index);
		}
		SET_FLAG(bitmap->flags, _bitmap_cached_bit, FALSE);
		bitmap->cache_block_index = NONE;
		bitmap->base_address = NULL;
	}

	return;
}

void *texture_cache_steal_memory(
	long size)
{
	long page_count = size / XBOX_TEXTURE_CACHE_PAGE_SIZE + 1;
	long remaining_page_count =
		XBOX_TEXTURE_CACHE_STEALABLE_PAGE_COUNT - page_count;
	byte *base_address =
		(byte *)physical_memory_get_texture_cache_base_address() +
		remaining_page_count * XBOX_TEXTURE_CACHE_PAGE_SIZE;
	long stolen_size = page_count * XBOX_TEXTURE_CACHE_PAGE_SIZE;
	byte *stolen_address =
		base_address + XBOX_TEXTURE_CACHE_STEAL_GUARD_SIZE;
	byte *end_guard_address =
		base_address + XBOX_TEXTURE_CACHE_STEAL_GUARD_SIZE + stolen_size;

	match_assert(
		"c:\\halo\\SOURCE\\cache\\xbox_texture_cache.c",
		0x13F,
		remaining_page_count>0);
	match_assert(
		"c:\\halo\\SOURCE\\cache\\xbox_texture_cache.c",
		0x140,
		!xbox_texture_cache_globals.stolen_memory);
	lruv_resize(
		xbox_texture_cache_globals.cache,
		remaining_page_count);
#ifdef HALO_XENON
	texture_cache_wait_for_gpu();
#endif
	XPhysicalProtect(
		stolen_address,
		stolen_size,
		PAGE_READWRITE);
	XPhysicalProtect(
		base_address,
		XBOX_TEXTURE_CACHE_STEAL_GUARD_SIZE,
		PAGE_READONLY);
	XPhysicalProtect(
		end_guard_address,
		XBOX_TEXTURE_CACHE_STEAL_GUARD_SIZE,
		PAGE_READONLY);
	xbox_texture_cache_globals.stolen_memory = TRUE;
#ifdef HALO_XENON
	xenon_texture_cache_generation++;
#endif

	return stolen_address;
}

void texture_cache_return_memory(
	void)
{
	match_assert(
		"c:\\halo\\SOURCE\\cache\\xbox_texture_cache.c",
		345,
		xbox_texture_cache_globals.stolen_memory);
	lruv_resize(
		xbox_texture_cache_globals.cache,
		XBOX_TEXTURE_CACHE_PAGE_COUNT);
	XPhysicalProtect(
		physical_memory_get_texture_cache_base_address(),
		XBOX_TEXTURE_CACHE_SIZE,
		XBOX_TEXTURE_CACHE_PROTECTION);
	xbox_texture_cache_globals.stolen_memory = FALSE;
#ifdef HALO_XENON
	xenon_texture_cache_generation++;
#endif

	return;
}

static const char *texture_cache_name_block_proc(
	long block_index)
{
	struct xbox_texture_cache_texture *texture = datum_get(
		xbox_texture_cache_globals.textures,
		block_index);

	return tag_get_name(texture->bitmap->tag_index);
}

long bitmap_format_to_d3d_format(
	short format,
	word flags)
{
	const long *table =
		bitmap_d3d_format_tables[_bitmap_d3d_format_table_regular];

	match_assert(
		"c:\\halo\\SOURCE\\cache\\xbox_texture_cache.c",
		481,
		format>=0 && format<NUMBER_OF_BITMAP_FORMATS);
	match_assert(
		"c:\\halo\\SOURCE\\cache\\xbox_texture_cache.c",
		482,
		table[format]!=NONE);
	if (TEST_FLAG(flags, _bitmap_v16u16_bit) &&
		(format == _bitmap_format_x8r8g8b8 || format == _bitmap_format_a8r8g8b8))
	{
		return D3DFMT_V16U16;
	}

	return table[format];
}

long bitmap_format_to_d3d_linear_format(
	short format,
	word flags)
{
	const long *table =
		bitmap_d3d_format_tables[_bitmap_d3d_format_table_linear];

	match_assert(
		"c:\\halo\\SOURCE\\cache\\xbox_texture_cache.c",
		518,
		format>=0 && format<NUMBER_OF_BITMAP_FORMATS);
	match_assert(
		"c:\\halo\\SOURCE\\cache\\xbox_texture_cache.c",
		519,
		table[format]!=NONE);
	if (TEST_FLAG(flags, _bitmap_v16u16_bit) &&
		(format == _bitmap_format_x8r8g8b8 || format == _bitmap_format_a8r8g8b8))
	{
		return D3DFMT_LIN_V16U16;
	}

	return table[format];
}

static boolean compare(
	struct bitmap_data *first,
	struct bitmap_data *second)
{
	long difference = rasterizer_xbox_bitmap_get_pixel_data_size(first) -
		rasterizer_xbox_bitmap_get_pixel_data_size(second);

	return difference > 0;
}

void texture_cache_flush(
	void)
{
	IDirect3DDevice8_KickPushBuffer(global_d3d_device);
	IDirect3DDevice8_IsBusy(global_d3d_device);
#ifdef HALO_ANDROID
	/* port: include CE pixels in map unload, reload and explicit flush. */
	android_ce_texture_reset();
#endif
	lruv_flush(xbox_texture_cache_globals.cache);
#ifdef HALO_XENON
	xenon_texture_cache_generation++;
	{
		extern void xenon_textures_level_gone(void);

		xenon_textures_level_gone();
	}
#endif

	return;
}

static boolean texture_cache_locked_block_proc(
	long block_index)
{
	struct xbox_texture_cache_texture *texture = datum_get(
		xbox_texture_cache_globals.textures,
		block_index);

	/* port (Halo 360 FPS): (a block that somebody is just making stays: xbox_sound_cache.c, sound_cache_locked_block_proc) */
	return !texture || !texture->loaded ||
		IDirect3DBaseTexture8_IsBusy(&texture->hardware_format);
}

static void texture_cache_delete_block_proc(
	long block_index)
{
	struct xbox_texture_cache_texture *texture;
	struct xbox_texture_cache_texture *cache_entry;

	texture = datum_get(
		xbox_texture_cache_globals.textures,
		block_index);
	do
	{
		cache_entry = datum_get(
			xbox_texture_cache_globals.textures,
			block_index);
	}
	while (!cache_entry->loaded ||
		IDirect3DBaseTexture8_IsBusy(&cache_entry->hardware_format));

	match_assert(
		"c:\\halo\\SOURCE\\cache\\xbox_texture_cache.c",
		0x187,
		texture->bitmap->cache_block_index==block_index);
#ifdef HALO_XENON
	/* (Halo 360 FPS: the GPU reads it where it is, and is at most a few frames behind the drawing) */
	if (XENON_TEXTURE_IS_PLACED(&texture->hardware_format) &&
		lruv_block_touched_lately(xbox_texture_cache_globals.cache, block_index, FRAMES_THE_GPU_MAY_BE_BEHIND))
	{
		texture_cache_gpu_may_read = TRUE;
	}
#endif
	texture->bitmap->cache_block_index = NONE;
	texture->bitmap->base_address = NULL;
	datum_delete(
		xbox_texture_cache_globals.textures,
		block_index);

	return;
}

static void texture_cache_initialize_hardware_format(
	struct bitmap_data *bitmap,
	D3DBaseTexture *texture)
{
	match_assert(
		"c:\\halo\\SOURCE\\cache\\xbox_texture_cache.c",
		532,
		bitmap);
	match_assert(
		"c:\\halo\\SOURCE\\cache\\xbox_texture_cache.c",
		533,
		texture);

	texture->Data = 0;
	texture->Lock = 0;
	texture->Common = D3DCOMMON_TYPE_TEXTURE | 1;
	if (TEST_FLAG(bitmap->flags, _bitmap_linear_bit))
	{
		texture->Format =
			(bitmap_format_to_d3d_linear_format(bitmap->format, bitmap->flags) << D3DFORMAT_FORMAT_SHIFT) |
			(1 << D3DFORMAT_MIPMAP_SHIFT) |
			(2 << D3DFORMAT_DIMENSION_SHIFT) |
			D3DFORMAT_BORDERSOURCE_COLOR |
			D3DFORMAT_DMACHANNEL_A;
		/* port: the pitch rounded up, as rasterizer_xbox_bitmap_rebuild_hardware_format
		pads the rows (an Xbox map's linear rows are whole multiples of it; a
		Custom Edition map's need not be) */
		texture->Size =
			(((bitmap_mipmap_get_row_pitch(bitmap, 0) + D3DTEXTURE_PITCH_ALIGNMENT - 1) / D3DTEXTURE_PITCH_ALIGNMENT - 1)
				<< D3DSIZE_PITCH_SHIFT) |
			((bitmap->height - 1) << D3DSIZE_HEIGHT_SHIFT) |
			(bitmap->width - 1);
	}
	else
	{
		texture->Format =
			(floor_log2(bitmap->depth) << D3DFORMAT_PSIZE_SHIFT) |
			(floor_log2(bitmap->height) << D3DFORMAT_VSIZE_SHIFT) |
			(floor_log2(bitmap->width) << D3DFORMAT_USIZE_SHIFT) |
			(bitmap_format_to_d3d_format(bitmap->format, bitmap->flags) << D3DFORMAT_FORMAT_SHIFT) |
			((bitmap->type == _bitmap_type_3d ? 3 : 2) << D3DFORMAT_DIMENSION_SHIFT) |
			((rasterizer_xbox_bitmap_get_max_mipmap_count(bitmap) + 1) << D3DFORMAT_MIPMAP_SHIFT) |
			(bitmap->type == _bitmap_type_cube_map ? D3DFORMAT_CUBEMAP : 0) |
			D3DFORMAT_BORDERSOURCE_COLOR |
			D3DFORMAT_DMACHANNEL_A;
		texture->Size = 0;
	}
	IDirect3DBaseTexture8_Register(texture, bitmap->base_address);

	return;
}

static void render_inverse_transform_screen_point(
	real_point2d const *screen_position,
	real_point3d *world_position,
	real_vector3d *world_vector)
{
	real screen_x;
	real screen_y;
	real_vector3d delta0;
	real_vector3d delta1;
	real_point3d point;

	screen_x = screen_position->x * (1.0f / 640.0f);
	screen_y = 1.0f - screen_position->y * (1.0f / 480.0f);
	add_vectors3d(
		(real_vector3d const *)&render.frustum.world_vertices[4],
		global_zero_vector3d,
		(real_vector3d *)world_position);

	delta0.i = render.frustum.world_vertices[1].n[0] - render.frustum.world_vertices[0].n[0];
	delta0.j = render.frustum.world_vertices[1].n[1] - render.frustum.world_vertices[0].n[1];
	delta0.k = render.frustum.world_vertices[1].n[2] - render.frustum.world_vertices[0].n[2];
	delta1.i = render.frustum.world_vertices[2].n[0] - render.frustum.world_vertices[0].n[0];
	delta1.j = render.frustum.world_vertices[2].n[1] - render.frustum.world_vertices[0].n[1];
	delta1.k = render.frustum.world_vertices[2].n[2] - render.frustum.world_vertices[0].n[2];

	point.x = delta0.i * screen_x + render.frustum.world_vertices[0].n[0];
	point.y = delta0.j * screen_x + render.frustum.world_vertices[0].n[1];
	point.z = delta0.k * screen_x + render.frustum.world_vertices[0].n[2];
	point.x = delta1.i * screen_y + point.x;
	point.y = delta1.j * screen_y + point.y;
	point.z = delta1.k * screen_y + point.z;

	world_vector->i = point.x - world_position->x;
	world_vector->j = point.y - world_position->y;
	world_vector->k = point.z - world_position->z;

	return;
}

void texture_cache_new(
	void)
{
	xbox_texture_cache_globals.textures = data_new(
		"xbox texture",
		XBOX_TEXTURE_CACHE_PAGE_COUNT,
		XBOX_TEXTURE_CACHE_ENTRY_SIZE);
	match_vassert(
		"c:\\halo\\SOURCE\\cache\\xbox_texture_cache.c",
		98,
		xbox_texture_cache_globals.textures != NULL,
		"xbox_texture_cache_globals.textures");
	xbox_texture_cache_globals.cache = lruv_new(
		"xbox texture cache",
		XBOX_TEXTURE_CACHE_PAGE_COUNT,
		XBOX_TEXTURE_CACHE_PAGE_SIZE_BITS,
		XBOX_TEXTURE_CACHE_PAGE_COUNT,
		texture_cache_delete_block_proc,
		texture_cache_locked_block_proc);
	match_vassert(
		"c:\\halo\\SOURCE\\cache\\xbox_texture_cache.c",
		102,
		xbox_texture_cache_globals.cache != NULL,
		"xbox_texture_cache_globals.cache");
	xbox_texture_cache_globals.base_address =
		physical_memory_get_texture_cache_base_address();
	match_vassert(
		"c:\\halo\\SOURCE\\cache\\xbox_texture_cache.c",
		105,
		xbox_texture_cache_globals.base_address != NULL,
		"xbox_texture_cache_globals.base_address");

	return;
}

void texture_cache_close(
	void)
{
	match_assert(
		"c:\\halo\\SOURCE\\cache\\xbox_texture_cache.c",
		133,
		!xbox_texture_cache_globals.stolen_memory);
	texture_cache_flush();
	data_make_invalid(xbox_texture_cache_globals.textures);

	return;
}

/* port: whether a map's bitmap is one the hardware format can describe and
the texture cache can size: a type and format the tables have, sizes up to
the device's (D3DDevice_GetDeviceCaps: 4096, a volume 512; retail's are 2048
and 32 at most), mipmaps its sizes have, the compressed flag its format's,
and a linear one's rows as Size can hold them. Its pixels are read and its
hardware format built from these; a bad one isn't loaded, said once. */
static boolean texture_cache_bitmap_valid(
	struct bitmap_data *bitmap)
{
	static boolean reported = FALSE;
	boolean linear = TEST_FLAG(bitmap->flags, _bitmap_linear_bit);
	short maximum_dimension = bitmap->type==_bitmap_type_3d ? 512 : 4096;
	boolean valid =
		VALID_INDEX(bitmap->type, NUMBER_OF_BITMAP_TYPES) &&
		VALID_INDEX(bitmap->format, NUMBER_OF_BITMAP_FORMATS) &&
		bitmap->width>0 && bitmap->width<=maximum_dimension &&
		bitmap->height>0 && bitmap->height<=maximum_dimension &&
		bitmap->depth>0 && bitmap->depth<=maximum_dimension &&
		bitmap->mipmap_count>=0 &&
		bitmap->mipmap_count<=floor_log2(MAX(bitmap->width, MAX(bitmap->height, bitmap->depth))) &&
		bitmap->pixels_size>=0;

	/* port: Only MCC-owned normalized resources take this admission path. Their
	linear rows have already been padded by the MCC bitmap adapter. */
	if (mcc_cache_tags_loaded() && mcc_cache_bitmap_valid(bitmap))
		return TRUE;

	if (valid)
	{
		boolean compressed_format =
			bitmap->format>=_bitmap_format_dxt1 && bitmap->format<=_bitmap_format_dxt5;
		boolean compressed_flag = TEST_FLAG(bitmap->flags, _bitmap_compressed_bit) ? TRUE : FALSE;

		valid =
			bitmap_d3d_format_tables[linear ? _bitmap_d3d_format_table_linear : _bitmap_d3d_format_table_regular][bitmap->format]!=NONE &&
			compressed_flag==compressed_format;
	}
	/* port: a Custom Edition map's linear rows need not be whole steps of the
	pitch, nor a mod's: they are padded to them as its pixels load
	(game/source/other_maps/custom_edition_bitmaps.c, mod_bitmaps.c) */
	if (valid && linear)
	{
		extern boolean mod_bitmaps_contain(struct bitmap_data const *bitmap);
		long row_pitch = bitmap_mipmap_get_row_pitch(bitmap, 0);
		long steps = (row_pitch+D3DTEXTURE_PITCH_ALIGNMENT-1)/D3DTEXTURE_PITCH_ALIGNMENT;

		valid =
			row_pitch>0 &&
			(row_pitch%D3DTEXTURE_PITCH_ALIGNMENT==0 || custom_edition_cache_tags_loaded() ||
				mod_bitmaps_contain(bitmap)) &&
			steps<=(long)((D3DSIZE_PITCH_MASK>>D3DSIZE_PITCH_SHIFT)+1);
	}
	if (!valid && !reported)
	{
		error(
			_error_silent,
			"### ERROR bitmap %s (#%dx#%dx#%d, format #%d, type #%d) can't be cached; it isn't drawn",
			tag_get_name(bitmap->tag_index),
			bitmap->width,
			bitmap->height,
			bitmap->depth,
			bitmap->format,
			bitmap->type);
		reported = TRUE;
	}

	return valid;
}

#ifdef HALO_ANDROID
/* port: CE/mod readers fill and convert pixels synchronously before the
 * independent hardware header is published to the renderer. */
static void texture_cache_read_android_ce(struct bitmap_data *bitmap, void *header)
{
	extern boolean mod_bitmaps_read(struct bitmap_data *bitmap, void *buffer);
	boolean loaded = FALSE;

	texture_cache_initialize_hardware_format(bitmap, header);
	if (!mod_bitmaps_read(bitmap, bitmap->base_address))
		cache_file_read(bitmap->tag_index, bitmap->pixels_offset, bitmap->pixels_size,
			bitmap->base_address, &loaded, TRUE);
}
#endif

#ifdef HALO_XENON
/* Halo 360 FPS, the Xbox 360's drawing hooks (xbox360/graphics/xenon_d3d.inl):
they keep a copy of each texture on the console's GPU and must notice when a
texture's pixels change. This number goes up whenever the pixels of any block
of this cache are about to change (a new load into a block, the cache
emptied, its memory lent out or given back), so a hook that has checked a
texture at the current number need not look at its pixels again. */
volatile unsigned long xenon_texture_cache_generation = 1;

boolean xenon_texture_cache_holds(
	const void *address)
{
	const byte *base = xbox_texture_cache_globals.base_address;

	return base && (const byte *)address >= base &&
		(const byte *)address < base + ((unsigned long)XBOX_TEXTURE_CACHE_PAGE_COUNT << XBOX_TEXTURE_CACHE_PAGE_SIZE_BITS);
}
#endif

/* port: the bytes the cache keeps for a bitmap: as the map stores it, or (Halo 360 FPS, the Xbox 360) in the GPU's form,
which its reader's thread puts it into (xbox360/graphics/xenon_stored_texture.h) */
static long texture_cache_bitmap_get_block_size(
	struct bitmap_data *bitmap)
{
	long size = rasterizer_xbox_bitmap_get_pixel_data_size(bitmap);

	size = MAX(size, bitmap->pixels_size);
#ifdef HALO_XENON
	if (texture_cache_bitmap_is_placed(bitmap))
	{
		D3DBaseTexture hardware_format;

		texture_cache_initialize_hardware_format(bitmap, &hardware_format);
		size = MAX(size, (long)xenon_stored_texture_bytes(hardware_format.Format, hardware_format.Size));
	}
#endif

	return size;
}

#ifdef HALO_XENON
/* Halo 360 FPS: where a texel of a cached bitmap lies when it is in the GPU's form (a compressed one's block of 4 by 4); NULL: it
is as its map stores it (xbox360/graphics/xenon_stored_texture.h) */
void const *texture_cache_bitmap_get_placed_texel(
	struct bitmap_data const *bitmap,
	short mipmap_index,
	short x,
	short y)
{
	struct xbox_texture_cache_texture *texture = !TEST_FLAG(bitmap->flags, _bitmap_cached_bit) ||
		bitmap->cache_block_index == NONE ? NULL :
		datum_try_and_get(xbox_texture_cache_globals.textures, bitmap->cache_block_index);

	return texture && texture->bitmap == bitmap && texture->loaded ?
		xenon_stored_texture_texel(&texture->hardware_format, mipmap_index, x, y) : NULL;
}

/* Halo 360 FPS: the tag of the texture the cache holds at an address, for the log */
char const *xenon_texture_cache_name(
	const void *address)
{
	struct data_iterator iterator;
	struct xbox_texture_cache_texture *texture;

	if (!xenon_texture_cache_holds(address))
		return "not the cache's";
	data_iterator_new(&iterator, xbox_texture_cache_globals.textures);
	while ((texture = data_iterator_next(&iterator)) != NULL)
	{
		if (texture->bitmap && texture->bitmap->base_address == address)
			return tag_get_name(texture->bitmap->tag_index);
	}

	return "not found in the cache";
}
#endif

static boolean texture_cache_start_loading_bitmap(
	struct bitmap_data *bitmap,
	boolean block)
{
	long cache_block_index;
	byte *base_address;
	long size;

	/* port: only a bitmap the hardware format and the cache can hold (a
	map's fields) */
	if (!texture_cache_bitmap_valid(bitmap))
	{
		return FALSE;
	}
	size = texture_cache_bitmap_get_block_size(bitmap);
	cache_block_index = lruv_block_new(
		xbox_texture_cache_globals.cache,
		size);
#ifdef HALO_XENON
	texture_cache_wait_for_gpu();
#endif
	if (cache_block_index != NONE)
	{
		long new_texture_index;
		struct xbox_texture_cache_texture *texture;

		base_address = xbox_texture_cache_globals.base_address +
			(unsigned long)lruv_block_get_address(
				xbox_texture_cache_globals.cache,
				cache_block_index);
		new_texture_index = datum_new_at_index(
			xbox_texture_cache_globals.textures,
			cache_block_index);
		texture = datum_get(
			xbox_texture_cache_globals.textures,
			cache_block_index);
		match_assert(
			"c:\\halo\\SOURCE\\cache\\xbox_texture_cache.c",
			431,
			new_texture_index==cache_block_index);
		bitmap->cache_block_index = cache_block_index;
		bitmap->base_address = base_address;
		texture->bitmap = bitmap;
#ifdef HALO_XENON
		xenon_texture_cache_generation++;
#endif
		texture_cache_initialize_hardware_format(bitmap, &texture->hardware_format);
		/* port: or, the bitmap of a mod played over the map's, from its
		file, at once (game/source/other_maps/mod_bitmaps.c) */
		{
			extern boolean mod_bitmaps_read(struct bitmap_data *bitmap, void *buffer);

			if (mod_bitmaps_read(bitmap, base_address))
			{
				texture->loaded = TRUE;
				texture->read_request_handle = NONE;
			}
			else
			{
#ifdef HALO_XENON
				if (texture_cache_bitmap_is_placed(bitmap))
					cache_file_next_read_finish(texture_cache_read_finished, &texture->hardware_format);
#endif
				texture->read_request_handle = cache_file_read(
					bitmap->tag_index,
					bitmap->pixels_offset,
					bitmap->pixels_size,
					base_address,
					&texture->loaded,
					block);
			}
		}

		return TRUE;
	}

	return FALSE;
}

/* port (Halo 360 FPS): a level's textures loaded before they are drawn (game/source/levels/texture_ahead.h) */
long texture_cache_bitmap_bytes(
	struct bitmap_data *bitmap)
{
	long size;

	if (!TEST_FLAG(bitmap->flags, _bitmap_cached_bit) || !texture_cache_bitmap_valid(bitmap))
		return 0;
	size = texture_cache_bitmap_get_block_size(bitmap);

	/* (in whole pages, as the cache holds it) */
	return (size + XBOX_TEXTURE_CACHE_PAGE_SIZE - 1) & ~(XBOX_TEXTURE_CACHE_PAGE_SIZE - 1);
}

int texture_cache_is_loaded(
	struct bitmap_data const *bitmap)
{
	struct xbox_texture_cache_texture *texture = bitmap->cache_block_index == NONE ? NULL :
		datum_try_and_get(xbox_texture_cache_globals.textures, bitmap->cache_block_index);

	return texture && texture->bitmap == bitmap && texture->loaded;
}

int texture_cache_load_ahead(
	struct bitmap_data *bitmap)
{
	/* (left free for what the level's own list does not hold) */
	enum { SPARE_PAGES = 32 };
	long bytes = texture_cache_bitmap_bytes(bitmap);

	if (bytes <= 0)
		return -1;
	if (bitmap->cache_block_index == NONE &&
		lruv_free_pages(xbox_texture_cache_globals.cache) < (bytes >> XBOX_TEXTURE_CACHE_PAGE_SIZE_BITS) + SPARE_PAGES)
		return 0;
	_texture_cache_bitmap_get_hardware_format(bitmap, FALSE, TRUE);

	return bitmap->cache_block_index != NONE;
}

void texture_cache_debug_render(
	void)
{
	if (texture_cache_debug_options.graph)
	{
		byte page_usage[XBOX_TEXTURE_CACHE_PAGE_COUNT];
		real_point3d world_positions[2];
		real_point2d screen_positions[2];
		real_point3d *world_position;
		real_point2d *screen_position;
		real_argb_color const *colors[4];
		short window_width;
		real distance;
		real scale;
		short x_offset;
		short y_offset;
		real_vector3d world_vector;
		long page_index;
		long state_index;
		long point_index;

		window_width = render.camera.window_bounds.x1 -
			render.camera.window_bounds.x0;
		colors[0] = global_real_argb_red;
		colors[1] = global_real_argb_green;
		colors[2] = global_real_argb_blue;
		colors[3] = NULL;
		lruv_cache_get_page_usage(xbox_texture_cache_globals.cache, page_usage);

		for (page_index = 0; page_index < XBOX_TEXTURE_CACHE_PAGE_COUNT; page_index++)
		{
			x_offset = render.camera.window_bounds.x0 -
				render.camera.viewport_bounds.x0;
			y_offset = (render.camera.window_bounds.y0 -
				render.camera.viewport_bounds.y0) * 4;

			for (state_index = 0; state_index < 3; state_index++)
			{
				if (page_usage[page_index] & FLAG(state_index))
				{
					screen_positions[0].x = (real)(x_offset + page_index % window_width);
					screen_positions[0].y = (real)(y_offset +
						(state_index + (page_index / window_width) * 4) * 10);
					screen_positions[1].x = (real)(x_offset + page_index % window_width);
					screen_positions[1].y = (real)(y_offset +
						(state_index + (page_index / window_width) * 4) * 10 + 10);
					distance = render.camera.z_near + 0.001f;

					world_position = world_positions;
					screen_position = screen_positions;
					for (point_index = 2; point_index; point_index--)
					{
						render_inverse_transform_screen_point(
							screen_position,
							world_position,
							&world_vector);
						scale = distance /
							dot_product3d(&render.camera.forward, &world_vector);
						world_position->x += world_vector.i * scale;
						world_position->y += world_vector.j * scale;
						world_position->z += world_vector.k * scale;
						screen_position++;
						world_position++;
					}

					render_debug_line(
						TRUE,
						&world_positions[0],
						&world_positions[1],
						colors[state_index]);
				}
			}
		}
	}

	if (texture_cache_debug_options.list)
	{
		char string[1024];
		struct data_iterator iterator;
		short tab_stops[2];
		rectangle2d bounds;
		struct xbox_texture_cache_texture *texture;
		short bitmap_count = 0;
		long font_index;
		long bitmap_index;

		data_iterator_new(&iterator, xbox_texture_cache_globals.textures);
		while ((texture = data_iterator_next(&iterator)) != NULL)
		{
			struct bitmap_data *bitmap = texture->bitmap;

			if (bitmap->tag_index != NONE)
			{
				texture_cache_debug_bitmaps[bitmap_count++] = bitmap;
			}
		}
		qsort_4byte(
			(long *)texture_cache_debug_bitmaps,
			bitmap_count,
			(boolean (*)(long, long))compare);

		font_index = interface_get_tag_index(_interface_font_terminal);
		tab_stops[0] = rasterizer_globals.reserved04.frame_bounds.x0;
		tab_stops[1] = rasterizer_globals.reserved04.frame_bounds.x0 + 110;
		draw_string_set_tab_stops(tab_stops, 2);
		if (font_index != NONE)
		{
			draw_string_set_font(font_index);
		}

		for (bitmap_index = bitmap_count - 1; bitmap_index >= 0; bitmap_index--)
		{
			char const *touched_string = lruv_block_touched(
				xbox_texture_cache_globals.cache,
				texture_cache_debug_bitmaps[bitmap_index]->cache_block_index) ? "" : "*";

			sprintf(
				string,
				"|t%d|t%s%s",
				rasterizer_xbox_bitmap_get_pixel_data_size(texture_cache_debug_bitmaps[bitmap_index]),
				touched_string,
				tag_get_name(texture_cache_debug_bitmaps[bitmap_index]->tag_index));
			bounds.y0 = (bitmap_count - bitmap_index) * 10 + 35;
			bounds.x0 = 10;
			bounds.y1 = bounds.x1 = SHORT_MAX;
			draw_string_set_color(global_real_argb_yellow);
			rasterizer_draw_string(&bounds, NULL, NULL, 0, string);
		}
	}

	return;
}

static void *texture_cache_bitmap_get_hardware_format_locked(
	struct bitmap_data *bitmap,
	boolean block,
	boolean load);

/* Halo 360 FPS draw-mt particles (game/source/drawing/draw_mt_particles.c): the particles job on the drawing's helper asks
for its sprites' and contrails' textures while the game's thread draws: the cache (its lists, the lruv blocks, the
data arrays) is kept under the jobs' lock while a job is out */
/* The job never loads: a load's block search asks the drawing layer whether a texture is still in use
(xenon_d3d_resource_busy), which on a thread other than the game's waits for the frame the game's thread is drawing:
a wait on the thread that waits for the job. The job asks without loading; a texture not there is noted and asked for
with loading by the game's thread at the join, in the order noted. A single thread's ask would not have drawn it either
(block is FALSE: a load is never finished by the ask), so this frame's picture is the same; the load starts a few
passes later. */
#define HELPER_TEXTURE_MISSES 256
static struct bitmap_data *helper_texture_misses[HELPER_TEXTURE_MISSES];
static long helper_texture_miss_count, helper_texture_misses_dropped;

/* Halo 360 FPS draw-reads (HALO_XENON_DRAW_READS bit 0x1000): the drawing only reads the
cache. Its lookups note what they would have changed in the drawing's own lists, one a scheduler slot (halo_side: a
drawing block's slot), and the game's thread applies them after the frame's drawing, in slot order
(texture_cache_drawn_merge): the frame's idle, the blocks the frame used (their recency, lruv_block_touch, and the
texture's "used"), and the misses, loaded in the order the drawing met them. A texture not there yet is drawn as
before when it was not waited for (nothing, the caller's own fallback); one the drawing would have waited for (its
first use) is loaded by the game's thread while the drawing waits (texture_cache_drawn_first_use), as the drawing
loaded it with the bit off: until 2026-12-18 it was drawn with the default texture for that frame, which the console's
pictures showed (striped red and green surfaces on a map's first frame). The cache's lists, blocks
and the bitmaps' block indices are then written by the game's thread only. 2.6 KB a slot: a bit a cache block (which
blocks the slot used, each noted once) and DRAWN_TEXTURE_MISSES misses (more are dropped: the next frame misses them
again). A "draw_lists_" name marks a designed hand-off for the shared-data audit's check. */
#define DRAWN_TEXTURE_MISSES 64
static struct
{
	boolean used;
	short miss_count;
	short misses_dropped;
	struct
	{
		struct bitmap_data *bitmap;
		boolean block;
	} misses[DRAWN_TEXTURE_MISSES];
	unsigned long touched[(XBOX_TEXTURE_CACHE_PAGE_COUNT + 31) / 32];
} __attribute__((aligned(128))) draw_lists_textures[HALO_SIDES];

static void texture_cache_drawn_note_miss(
	int side,
	struct bitmap_data *bitmap,
	boolean block)
{
	short index;

	for (index = 0; index < draw_lists_textures[side].miss_count; index++)
	{
		if (draw_lists_textures[side].misses[index].bitmap == bitmap)
		{
			draw_lists_textures[side].misses[index].block |= block;
			return;
		}
	}
	if (index < DRAWN_TEXTURE_MISSES)
	{
		draw_lists_textures[side].misses[index].bitmap = bitmap;
		draw_lists_textures[side].misses[index].block = block;
		draw_lists_textures[side].miss_count++;
	}
	else
	{
		draw_lists_textures[side].misses_dropped++;
	}
	return;
}

static unsigned long texture_cache_drawn_defaults, texture_cache_drawn_first_uses;

/* (the drawing, bit 0x1000) the default texture drawn this frame for one the drawing would have waited for; counted and
logged (any thread: the count is atomic) */
static void *texture_cache_drawn_default(
	struct bitmap_data *bitmap)
{
	unsigned long defaults = __sync_add_and_fetch(&texture_cache_drawn_defaults, 1);

	if (defaults == 1 || defaults % 100 == 0)
		printf("draw-reads: a drawing drew the default texture for one not loaded (%lu so far)\n", defaults);
	return rasterizer_get_bitmap_default_hardware_format(bitmap);
}

/* (the drawing, bit 0x1000) a cached bitmap's texture as the cache holds it, its block and miss noted for the merge;
the cache itself only read. A miss as texture_cache_drawn_miss_rule says (`slots`: the blocks are out with no lock on
their path); a first use is the caller's (no texture returned) */
static void *texture_cache_drawn_lookup(
	struct bitmap_data *bitmap,
	boolean block,
	boolean load,
	boolean slots)
{
	int side = halo_side();
	long block_index = bitmap->cache_block_index;
	void *hardware_format = NULL;

	if (side < 0 || side >= HALO_SIDES)
		side = 0;
	draw_lists_textures[side].used = TRUE;
	if (block_index != NONE)
	{
		struct xbox_texture_cache_texture *texture = datum_try_and_get(
			xbox_texture_cache_globals.textures,
			block_index);

		if (texture && texture->bitmap == bitmap)
		{
			short absolute_index = DATUM_INDEX_TO_ABSOLUTE_INDEX(block_index);

			draw_lists_textures[side].touched[absolute_index >> 5] |= 1UL << (absolute_index & 31);
			if (texture->loaded)
				hardware_format = &texture->hardware_format;
		}
	}
	if (!hardware_format)
	{
		int miss = texture_cache_drawn_miss_rule(block, load, slots);

		if (miss & TEXTURE_DRAWN_MISS_NOTE)
			texture_cache_drawn_note_miss(side, bitmap, block);
		/* (counted and logged where it stands for a load the drawing would have waited for: the slots' first use; the
		default for a look that would not have loaded, as with the bit off, is not) */
		if (miss & TEXTURE_DRAWN_MISS_DEFAULT)
			hardware_format = miss & TEXTURE_DRAWN_MISS_NOTE ? texture_cache_drawn_default(bitmap) :
				rasterizer_get_bitmap_default_hardware_format(bitmap);
	}
	return hardware_format;
}

/* (the drawing, bit 0x1000) a texture the drawing would have waited for and the cache does not hold yet (its first
use): loaded by the game's thread while the drawing waits (draw_reads_call_on_game_thread), as the drawing itself
loaded it with the bit off, so the frame never shows the default texture in its place. Only where the game's thread
cannot make the call (a helper of the drawing; the call not taken in time) the default texture is drawn this frame
and the miss noted for the merge, which waits for it, as before; counted and logged. */
struct texture_cache_drawn_first_use
{
	struct bitmap_data *bitmap;
	void *hardware_format;
};

static void texture_cache_drawn_first_use_load(
	void *argument)
{
	struct texture_cache_drawn_first_use *first_use = argument;

	/* (the game's thread's own path: draw_reads_in_drawing() is 0 here) */
	first_use->hardware_format = _texture_cache_bitmap_get_hardware_format(first_use->bitmap, TRUE, TRUE);
	return;
}

static void *texture_cache_drawn_first_use(
	struct bitmap_data *bitmap)
{
	struct texture_cache_drawn_first_use first_use = { bitmap, NULL };
	int side = halo_side();

	if (draw_reads_call_on_game_thread(texture_cache_drawn_first_use_load, &first_use) && first_use.hardware_format)
	{
		texture_cache_drawn_first_uses++;
		if (texture_cache_drawn_first_uses == 1 || texture_cache_drawn_first_uses % 100 == 0)
			printf("draw-reads: a texture's first use loaded by the game's thread while the drawing waited (%lu so far)\n",
				texture_cache_drawn_first_uses);
		return first_use.hardware_format;
	}
	if (side < 0 || side >= HALO_SIDES)
		side = 0;
	draw_mt_shared_enter();
	texture_cache_drawn_note_miss(side, bitmap, TRUE);
	draw_mt_shared_leave();
	return texture_cache_drawn_default(bitmap);
}

/* (the game's thread, after the frame's drawing jobs, bit 0x1000) the drawing's lists applied in slot order, and
emptied: the frame's idle, the used blocks touched, the misses asked for with loading (waited for if the drawing would
have waited) */
void texture_cache_drawn_merge(
	void)
{
	int side;

	if (!draw_reads_on(_draw_reads_texture_cache_bit) || !xbox_texture_cache_globals.cache)
		return;
	lruv_idle(xbox_texture_cache_globals.cache);
	for (side = 0; side < HALO_SIDES; side++)
	{
		short word;

		if (!draw_lists_textures[side].used)
			continue;
		for (word = 0; word < (short)NUMBEROF(draw_lists_textures[side].touched); word++)
		{
			unsigned long bits = draw_lists_textures[side].touched[word];

			while (bits)
			{
				const short bit = (short)__builtin_ctzl(bits);
				long block_index;

				bits &= bits - 1;
				block_index = datum_index_at_absolute_index(xbox_texture_cache_globals.textures,
					(short)(word * 32 + bit));
				if (block_index != NONE)
				{
					struct xbox_texture_cache_texture *texture = datum_get(
						xbox_texture_cache_globals.textures,
						block_index);

					lruv_block_touch(xbox_texture_cache_globals.cache, block_index);
					if (texture->loaded && !texture->used)
						texture->used = TRUE;
				}
			}
			draw_lists_textures[side].touched[word] = 0;
		}
	}
	for (side = 0; side < HALO_SIDES; side++)
	{
		short index;

		if (!draw_lists_textures[side].used)
			continue;
		for (index = 0; index < draw_lists_textures[side].miss_count; index++)
		{
			_texture_cache_bitmap_get_hardware_format(draw_lists_textures[side].misses[index].bitmap,
				draw_lists_textures[side].misses[index].block, TRUE);
		}
		draw_lists_textures[side].miss_count = 0;
		draw_lists_textures[side].misses_dropped = 0;
		draw_lists_textures[side].used = FALSE;
	}
	return;
}

void *_texture_cache_bitmap_get_hardware_format(
	struct bitmap_data *bitmap,
	boolean block,
	boolean load)
{
	void *hardware_format;

	/* Halo 360 FPS draw-reads (bit 0x1000): the drawing's lookups only read the cache (above). An MCC or Android
	map's textures are their own caches' (not this one's) */
	if (draw_reads_on(_draw_reads_texture_cache_bit) && draw_reads_in_drawing() &&
		TEST_FLAG(bitmap->flags, _bitmap_cached_bit) && !mcc_cache_tags_loaded()
#ifdef HALO_ANDROID
		&& !(android_texture_fixes && custom_edition_cache_tags_loaded())
#endif
		)
	{
		/* (draw-blocks bit 0x8: no lock while the blocks are out; each slot notes into its own lists, the cache is only
		read, and a write beside them is a FAULT, below) */
		if (draw_geometry_slots_active())
		{
			/* (a texture the drawing would wait for, not the particles' blocks: loaded by the game's thread once nobody
			else reads the cache, or the part that needs it is recorded again then: draw_parts.h) */
			if (block && load && !draw_mt_particles_on_helper())
			{
				hardware_format = texture_cache_drawn_lookup(bitmap, block, load, FALSE);
				if (hardware_format)
					return hardware_format;
				if (draw_parts_may_load())
					return texture_cache_drawn_first_use(bitmap);
			}
			return texture_cache_drawn_lookup(bitmap, block, load, TRUE);
		}
		draw_mt_shared_enter();
		hardware_format = texture_cache_drawn_lookup(bitmap, block, load, FALSE);
		draw_mt_shared_leave();
		/* (the drawing would have waited for it: its first use, after the lock is left, which the game's thread's
		load takes) */
		if (!hardware_format && block && load)
			hardware_format = texture_cache_drawn_first_use(bitmap);
		return hardware_format;
	}
	if (load && draw_mt_particles_on_helper())
	{
		draw_mt_shared_enter();
		hardware_format = texture_cache_bitmap_get_hardware_format_locked(bitmap, FALSE, FALSE);
		/* (the misses' list under the lock too: the job system's particles chunks note misses on several threads;
		their order then varies, a load's start only, never this frame's picture) */
		if (!hardware_format)
		{
			long index;

			for (index = 0; index < helper_texture_miss_count && helper_texture_misses[index] != bitmap; index++)
				;
			if (index == helper_texture_miss_count)
			{
				if (helper_texture_miss_count < HELPER_TEXTURE_MISSES)
					helper_texture_misses[helper_texture_miss_count++] = bitmap;
				else
					helper_texture_misses_dropped++;
			}
		}
		draw_mt_shared_leave();
		return hardware_format;
	}
	/* (draw-blocks bit 0x8: the blocks read the cache without the lock while they are out (bit 0x1000's lookups); a
	change made here then is a fault of the design, counted) */
	if (draw_reads_on(_draw_reads_texture_cache_bit) && draw_geometry_slots_active() &&
		TEST_FLAG(bitmap->flags, _bitmap_cached_bit)) /* (another's texture is its own: the cache is not asked) */
	{
		draw_geometry_slots_cache_write(__builtin_return_address(0));
	}
	/* (Halo 360 FPS, 2026-12-23) in a job of the step: under the step's shared lock, as a sound's request is (xbox_sound_cache.c).
	A texture's block and the texture that goes with it are made one after the other too, and a weapon taken in hand has its
	textures loaded ahead from its owner's job. Not while one waits for it: the loader's own work may ask for the lock */
	if (tick_job_semantics())
	{
		for (;;)
		{
			tick_shared_enter();
			hardware_format = texture_cache_bitmap_get_hardware_format_locked(bitmap, FALSE, load);
			tick_shared_leave();
			if (hardware_format || !block || !TEST_FLAG(bitmap->flags, _bitmap_cached_bit) || bitmap->cache_block_index == NONE)
			{
				return hardware_format;
			}
			SwitchToThread();
		}
	}
	draw_mt_shared_enter();
	hardware_format = texture_cache_bitmap_get_hardware_format_locked(bitmap, block, load);
	draw_mt_shared_leave();
	return hardware_format;
}

/* the game's thread, at the particles job's join: the job's misses asked for again, with loading (keep FALSE: a late
job's, forgotten). The number asked for, and in *dropped those past the room (asked again next frame) */
long texture_cache_helper_misses_join(
	boolean keep,
	long *dropped)
{
	long index, count = helper_texture_miss_count;

	for (index = 0; keep && index < count; index++)
		_texture_cache_bitmap_get_hardware_format(helper_texture_misses[index], FALSE, TRUE);
	*dropped = helper_texture_misses_dropped;
	helper_texture_miss_count = 0;
	helper_texture_misses_dropped = 0;
	return keep ? count : 0;
}

static void *texture_cache_bitmap_get_hardware_format_locked(
	struct bitmap_data *bitmap,
	boolean block,
	boolean load)
{
	void *hardware_format = NULL;


	/* port: an MCC map's textures have hardware headers of their own
	(game/source/other_maps/mcc_texture_cache.c) */
	if (mcc_cache_tags_loaded())
	{
		hardware_format = mcc_texture_cache_get(bitmap, load);
		if (hardware_format || mcc_cache_bitmap_valid(bitmap))
			return hardware_format;
	}

	match_assert(
		"c:\\halo\\SOURCE\\cache\\xbox_texture_cache.c",
		210,
		load || !block);
#ifdef HALO_ANDROID
	/* port: CE's frame working set is not bounded by the Xbox texture arena.
	 * Keep dynamic textures and both other map families on their own paths. */
	if (android_texture_fixes && custom_edition_cache_tags_loaded() && !mcc_cache_tags_loaded() &&
		TEST_FLAG(bitmap->flags, _bitmap_cached_bit))
	{
		if (texture_cache_bitmap_valid(bitmap))
			hardware_format = android_ce_texture_get(bitmap,
				MAX(rasterizer_xbox_bitmap_get_pixel_data_size(bitmap), bitmap->pixels_size),
				load, texture_cache_read_android_ce);
	}
	else
#endif
	if (TEST_FLAG(bitmap->flags, _bitmap_cached_bit))
	{
		/* port: a cache block that isn't this bitmap's (a map's stale index)
		is none */
		if (bitmap->cache_block_index != NONE)
		{
			struct xbox_texture_cache_texture *cached_texture = datum_try_and_get(
				xbox_texture_cache_globals.textures,
				bitmap->cache_block_index);

			if (!cached_texture || cached_texture->bitmap != bitmap)
			{
				bitmap->cache_block_index = NONE;
			}
		}
		if (bitmap->cache_block_index == NONE && load)
		{
			texture_cache_start_loading_bitmap(bitmap, block);
		}
		if (bitmap->cache_block_index != NONE)
		{
			struct xbox_texture_cache_texture *texture = datum_get(
				xbox_texture_cache_globals.textures,
				bitmap->cache_block_index);

			lruv_block_touch(
				xbox_texture_cache_globals.cache,
				bitmap->cache_block_index);
			if (block && !texture->loaded)
			{
				if (debug_texture_cache)
				{
					console_warning(
						"%s",
						tag_get_name(bitmap->tag_index));
				}
				cache_file_promote_read(texture->read_request_handle);
			}
			do
			{
				if (texture->loaded)
				{
					if (!texture->used)
					{
						texture->used = TRUE;
					}
					hardware_format = &texture->hardware_format;
				}
				else
				{
					/* port (Halo 360 FPS tick-mt): not from a job of the step. After a stall of 132 ms a soldier's job that
					only asks for a texture would do the whole sound's work, under the lock the other jobs wait for, and
					move other soldiers' mouths beside their own jobs; the game's thread does it as soon as the step is
					over (2026-12-22) */
					if (!tick_job_semantics() && system_milliseconds() - sound_render_time() > 132)
					{
						sound_idle();
					}
					/* port (Halo 360 FPS): and a turn for the loader not from such a job either, which only asks, with the step's shared lock in hand: the
					loader's reads, up to 286 ms of them on the maps for several players, stood before every job that wanted the lock (found in the logs of
					halo_dd97b and dd98a, 2026-12-23; the sound's request had the same: xbox_sound_cache.c) */
					if (block || !tick_job_semantics())
					{
						SwitchToThread();
					}
				}
			}
			while (!hardware_format && block);
		}
	}
	else
	{
		hardware_format = bitmap->hardware_format;
	}

	if (block && !hardware_format)
	{
		if (system_milliseconds() - texture_cache_last_failure_time > 10000)
		{
			/* (port: chatter, shown as config.toml's game.console_log says) */
			if (terminal_shows(_terminal_message_chatter))
			{
				terminal_printf(
					global_real_argb_purple,
					"!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!");
			}
			error(
				_error_silent,
				"YOU GOT STABBED!!!! double-click \"GETSTABBED.BAT\" on your PC now!!!");
			/* (port: chatter, shown as config.toml's game.console_log says) */
			if (terminal_shows(_terminal_message_chatter))
			{
				terminal_printf(
					global_real_argb_purple,
					"!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!");
			}
#ifdef HALO_XENON
			cache_no_room_say(xbox_texture_cache_globals.cache, tag_get_name(bitmap->tag_index), bitmap->pixels_size);
#else
			lruv_debug_to_file(
				"d:\\stabbed.txt",
				tag_get_name(bitmap->tag_index),
				bitmap->pixels_size,
				xbox_texture_cache_globals.cache,
				scenario_debug_to_file,
				texture_cache_name_block_proc);
#endif
			texture_cache_last_failure_time = system_milliseconds();
		}
		hardware_format = rasterizer_get_bitmap_default_hardware_format(bitmap);
		match_assert(
			"c:\\halo\\SOURCE\\cache\\xbox_texture_cache.c",
			295,
			hardware_format);
	}

	return hardware_format;
}
