/*
XBOX_ENDIAN.C

Halo 360 FPS: the Xbox maps' byte order on a big-endian build (32-bit PowerPC,
the Xbox 360 port). An Xbox map is little endian throughout; the game reads
its header, tag data and structure bsps straight into memory and uses them in
place. This file is where OpenCE's loader hands each of them, right after it
is read and before anything checks or reads it, to PowerSpark's conversion
(xbox_swap.c, xbox_tag_walk.c, xbox_tag_tables.c, xbox_blob.c,
xbox_geometry.c: CC0, from https://github.com/Spartan0285/PowerSpark), which
turns every scalar to the host's order and leaves pointers as they are.

On a little-endian build every function here leaves the data alone, unless
HALO_MAC_XBOX_SELFTEST=1 is set: then each region is converted on a copy and
read back through the same tables, to check the conversion on every map
without a big-endian machine (xbox_swap.c).

PowerSpark built the map's summary (struct mac_xbox_map_info) by inflating
the whole map file itself (its xbox_map.c). Here it is built from what the
loader has already read: the header, then the tag data (the scenario's bsp
references), then each bsp's own header when that bsp is read.
*/

#include "cseries.h"
#include "cseries/errors.h"
#include "xbox_endian.h"
#include "xbox_map.h"
#include "xbox_swap.h"
#include "xbox_geometry.h"

#include <stdlib.h>
#include <string.h>

static struct mac_xbox_map_info xbox_info;
static boolean xbox_info_valid = FALSE;

static boolean host_is_big_endian(
	void)
{
	union { uint32_t value; unsigned char bytes[4]; } probe;

	probe.value = 1;
	return probe.bytes[0] == 0;
}

/* whether the conversion runs at all: on a big-endian host, or for the
self test on a little-endian one */
static boolean xbox_endian_active(
	void)
{
	const char *selftest = getenv("HALO_MAC_XBOX_SELFTEST");

	return host_is_big_endian() || (selftest && !strcmp(selftest, "1"));
}

static uint32_t le32(
	const unsigned char *p)
{
	return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static boolean fits(
	uint32_t offset,
	uint32_t bytes,
	uint32_t total)
{
	return offset <= total && bytes <= total - offset;
}

/* ---------- the header */

/* the numbers of the 0x800-byte header: the words (signature, version, file
length, tag data offset and size, checksum, footer signature) and one 16-bit
number, the scenario type at 0x60 (cache_files_windows.c's struct
cache_file_header reads it to choose a cache slot; cache_files.c's calls
those bytes reserved). The rest is bytes. PowerSpark's
mac_xbox_cache_header_to_native leaves the scenario type as it is, so the
header is converted here instead (found 2026-11-30: a PowerPC run stopped at
cache_files_windows.c's check 1172, a scenario type no slot is for). */
static const unsigned short header_words[] = { 0x00, 0x04, 0x08, 0x10, 0x14, 0x64, 0x7FC };
#define HEADER_SCENARIO_TYPE 0x60

void xbox_endian_header_from_disk(
	void *header)
{
	unsigned char *bytes = (unsigned char *)header;
	unsigned int index;

	if (!host_is_big_endian())
		return;
	/* (a header already in the host's order, its signature 'head' reading as
	that value, is left as it is) */
	if (bytes[0] != 'd' || bytes[1] != 'a' || bytes[2] != 'e' || bytes[3] != 'h')
		return;
	for (index = 0; index < sizeof(header_words) / sizeof(header_words[0]); index++)
	{
		uint32_t value = le32(bytes + header_words[index]);

		memcpy(bytes + header_words[index], &value, 4);
	}
	{
		uint16_t value = (uint16_t)(bytes[HEADER_SCENARIO_TYPE] | (bytes[HEADER_SCENARIO_TYPE + 1] << 8));

		memcpy(bytes + HEADER_SCENARIO_TYPE, &value, 2);
	}
	return;
}

void xbox_endian_header_to_disk(
	void const *header,
	void *disk)
{
	const unsigned char *native = (const unsigned char *)header;
	unsigned char *out = (unsigned char *)disk;
	unsigned int index;

	memcpy(out, native, 0x800);
	if (!host_is_big_endian())
		return;
	for (index = 0; index < sizeof(header_words) / sizeof(header_words[0]); index++)
	{
		uint32_t value;

		memcpy(&value, native + header_words[index], 4);
		out[header_words[index] + 0] = (unsigned char)(value);
		out[header_words[index] + 1] = (unsigned char)(value >> 8);
		out[header_words[index] + 2] = (unsigned char)(value >> 16);
		out[header_words[index] + 3] = (unsigned char)(value >> 24);
	}
	{
		uint16_t value;

		memcpy(&value, native + HEADER_SCENARIO_TYPE, 2);
		out[HEADER_SCENARIO_TYPE] = (unsigned char)(value);
		out[HEADER_SCENARIO_TYPE + 1] = (unsigned char)(value >> 8);
	}
	return;
}

/* ---------- the tag data */

/* the map's summary from its header and tag data, still in the map's order
(as PowerSpark's mac_xbox_map_inspect, but over the tag data read to the tag
cache rather than over the whole map) */
static boolean xbox_info_from_tags(
	const unsigned char *tags,
	uint32_t tag_data_offset,
	uint32_t tag_data_size,
	uint32_t file_length,
	struct mac_xbox_map_info *out,
	const char **why)
{
	struct mac_xbox_map_info info;
	const unsigned char *instances, *scenario, *references;
	uint32_t index, address;

#define REJECT(message) do { *why = (message); return FALSE; } while (0)
	memset(&info, 0, sizeof(info));
	info.file_length = file_length;
	info.tag_data_offset = tag_data_offset;
	info.tag_data_size = tag_data_size;
	if (tag_data_size < 0x24 || tag_data_size > MAC_XBOX_TAG_CACHE_BYTES)
		REJECT("tag data size");
	if (le32(tags + 0x20) != UINT32_C(0x74616773))
		REJECT("tag header signature");
	info.tag_count = le32(tags + 0x0C);
	if (!info.tag_count || info.tag_count > 65535)
		REJECT("tag count");
	info.scenario_handle = le32(tags + 4);
	info.checksum = le32(tags + 8);
	address = le32(tags);
	if (address < MAC_XBOX_TAG_BASE || (address & 3) ||
		!fits(address - MAC_XBOX_TAG_BASE, info.tag_count * 32, tag_data_size))
		REJECT("tag table");
	instances = tags + (address - MAC_XBOX_TAG_BASE);
	info.vertex_buffers = le32(tags + 0x10);
	info.index_buffers = le32(tags + 0x18);
	if ((info.scenario_handle & 0xFFFF) >= info.tag_count)
		REJECT("scenario handle");
	{
		const unsigned char *instance = instances + (info.scenario_handle & 0xFFFF) * 32;

		if (le32(instance + 12) != info.scenario_handle || le32(instance) != UINT32_C(0x73636E72))
			REJECT("scenario tag");
		info.scenario_address = le32(instance + 20);
		if (info.scenario_address < MAC_XBOX_TAG_BASE ||
			!fits(info.scenario_address - MAC_XBOX_TAG_BASE, 0x5B0, tag_data_size))
			REJECT("scenario range");
		scenario = tags + (info.scenario_address - MAC_XBOX_TAG_BASE);
	}
	info.bsp_count = le32(scenario + 0x5A4);
	address = le32(scenario + 0x5A8);
	if (info.bsp_count > MAC_XBOX_MAX_BSPS)
		REJECT("bsp count");
	if (info.bsp_count && (address < MAC_XBOX_TAG_BASE || (address & 3) ||
		!fits(address - MAC_XBOX_TAG_BASE, info.bsp_count * 32, tag_data_size)))
		REJECT("bsp references");
	references = info.bsp_count ? tags + (address - MAC_XBOX_TAG_BASE) : NULL;
	for (index = 0; index < info.bsp_count; index++)
	{
		struct mac_xbox_bsp *bsp = &info.bsps[index];
		const unsigned char *reference = references + index * 32;

		bsp->file_offset = le32(reference);
		bsp->size = le32(reference + 4);
		bsp->base = le32(reference + 8);
		bsp->handle = le32(reference + 28);
		if (bsp->file_offset < MAC_XBOX_MAP_HEADER_BYTES || bsp->size < 0x18 ||
			bsp->size > MAC_XBOX_TAG_CACHE_BYTES || !fits(bsp->file_offset, bsp->size, file_length))
			REJECT("bsp file range");
		if (bsp->base < MAC_XBOX_TAG_BASE + tag_data_size ||
			!fits(bsp->base - MAC_XBOX_TAG_BASE, bsp->size, MAC_XBOX_TAG_CACHE_BYTES))
			REJECT("bsp virtual range");
		/* (its buffer counts are read from its own header when it is read) */
	}
	*out = info;
	return TRUE;
#undef REJECT
}

boolean xbox_endian_tags_read(
	void *tag_data,
	long tag_data_size,
	long tag_data_offset,
	long file_length,
	char const *map_name)
{
	const char *why = NULL;

	xbox_info_valid = FALSE;
	if (!xbox_endian_active())
		return TRUE;
	if (!xbox_info_from_tags((const unsigned char *)tag_data, (uint32_t)tag_data_offset,
		(uint32_t)tag_data_size, (uint32_t)file_length, &xbox_info, &why))
	{
		error(_error_silent, "xbox endian: '%s' refused: %s", map_name, why);
		return FALSE;
	}
	xbox_info_valid = TRUE;
	if (!mac_xbox_tag_data_to_native((unsigned char *)tag_data, (uint32_t)tag_data_size, &xbox_info, &why) ||
		!mac_xbox_geometry_tags_to_native((unsigned char *)tag_data, (uint32_t)tag_data_size, &xbox_info, &why))
	{
		error(_error_silent, "xbox endian: '%s' tags refused: %s", map_name, why ? why : "?");
		return FALSE;
	}
	return TRUE;
}

/* ---------- a structure bsp */

boolean xbox_endian_bsp_read(
	void *bsp_data,
	long file_offset,
	long size,
	char const *map_name)
{
	const unsigned char *header = (const unsigned char *)bsp_data;
	struct mac_xbox_bsp *bsp = NULL;
	const char *why = NULL;
	uint32_t index;

	if (!xbox_endian_active())
		return TRUE;
	if (!xbox_info_valid)
	{
		error(_error_silent, "xbox endian: a bsp of '%s' read before its tags", map_name);
		return FALSE;
	}
	for (index = 0; index < xbox_info.bsp_count; index++)
	{
		if (xbox_info.bsps[index].file_offset == (uint32_t)file_offset && xbox_info.bsps[index].size == (uint32_t)size)
		{
			bsp = &xbox_info.bsps[index];
			break;
		}
	}
	if (!bsp)
	{
		error(_error_silent, "xbox endian: '%s' read a bsp the scenario does not list", map_name);
		return FALSE;
	}
	/* its buffer tables' counts, from its header in the map's order (as
	mac_xbox_map_inspect reads them) */
	if (le32(header + 0x14) != UINT32_C(0x73627370))
	{
		error(_error_silent, "xbox endian: '%s' bsp header signature", map_name);
		return FALSE;
	}
	bsp->vertex_buffers = le32(header + 4);
	bsp->index_buffers = le32(header + 0x0C);
	if (!mac_xbox_bsp_to_native((unsigned char *)bsp_data, (uint32_t)size, bsp, &xbox_info, &why))
	{
		error(_error_silent, "xbox endian: '%s' bsp refused: %s", map_name, why ? why : "?");
		return FALSE;
	}
	/* (its addresses are those of its place by now, which may lie further on than the file says: xbox_map.h) */
	{
		struct mac_xbox_bsp there = *bsp;

		there.base += MAC_XBOX_TAGS_MOVED_BY;
		if (!mac_xbox_geometry_bsp_to_native((unsigned char *)bsp_data, (uint32_t)size, &there, &why))
		{
			error(_error_silent, "xbox endian: '%s' bsp refused: %s", map_name, why ? why : "?");
			return FALSE;
		}
	}
	return TRUE;
}

boolean xbox_endian_bsp_read_ahead(
	void *at,
	long file_offset,
	long size,
	void const *place,
	void (*breathe)(void))
{
	const unsigned char *header = (const unsigned char *)at;
	uint32_t index;

	if (!xbox_endian_active() || !xbox_info_valid || le32(header + 0x14) != UINT32_C(0x73627370))
		return FALSE;
	for (index = 0; index < xbox_info.bsp_count; index++)
	{
		if (xbox_info.bsps[index].file_offset == (uint32_t)file_offset && xbox_info.bsps[index].size == (uint32_t)size &&
			xbox_info.bsps[index].base + MAC_XBOX_TAGS_MOVED_BY == (uint32_t)(uintptr_t)place)
		{
			struct mac_xbox_bsp bsp = xbox_info.bsps[index];
			const char *why = NULL;

			bsp.vertex_buffers = le32(header + 4);
			bsp.index_buffers = le32(header + 0x0C);
			if (!mac_xbox_bsp_to_native_at((unsigned char *)at, (uint32_t)size, &bsp, &xbox_info,
				(uint32_t)(uintptr_t)at - bsp.base, breathe, &why))
				return FALSE;
			bsp.base = (uint32_t)(uintptr_t)at;
			return mac_xbox_geometry_bsp_to_native((unsigned char *)at, (uint32_t)size, &bsp, &why) != 0;
		}
	}
	return FALSE;
}

boolean xbox_endian_bsp_move(
	void *at,
	long size,
	void const *place,
	void (*breathe)(void))
{
	const char *why = NULL;

	return mac_xbox_bsp_move((unsigned char *)at, (uint32_t)size, (uint32_t)(uintptr_t)at,
		(uint32_t)((uintptr_t)place - (uintptr_t)at), breathe, &why) != 0;
}
