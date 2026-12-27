/* Halo 360 FPS: from PowerSpark (https://github.com/Spartan0285/PowerSpark, branch mac-port,
   commit 061dd384), CC0: the types and constants only. PowerSpark opened and
   inflated whole maps itself; OpenCE reads them, and xbox_endian.c builds the map's summary
   (struct mac_xbox_map_info) from the header and tag data it has read. */
#ifndef HALO_MAC_XBOX_MAP_H
#define HALO_MAC_XBOX_MAP_H
#include <stddef.h>
#include <stdint.h>
/* Xbox cache files (version 5). Everything in a map is little endian. */
#define MAC_XBOX_MAP_VERSION 5
#define MAC_XBOX_MAP_HEADER_BYTES 0x800
#define MAC_XBOX_MAP_MAX_BYTES UINT32_C(0x11600000)
/* where the tag cache is in the console's memory (physical_memory_map.c) and its size */
#define MAC_XBOX_TAG_BASE UINT32_C(0x803A6000)
#define MAC_XBOX_TAG_CACHE_BYTES UINT32_C(0x01600000)
#define MAC_XBOX_MAX_BSPS 32
/* (Halo 360 FPS) how much further on in memory the tag cache lies than every map's file says: on the Xbox 360 what is under
   the game may give another place (xbox360/places.h). A map's addresses are moved by it as its bytes are turned around.
   0 everywhere else (a test gives its own) */
#ifndef MAC_XBOX_TAGS_MOVED_BY
#ifdef HALO_XENON
#include "xbox360/places.h"
#define MAC_XBOX_TAGS_MOVED_BY ((uint32_t)(XENON_TAG_CACHE_FIRST - MAC_XBOX_TAG_BASE))
#else
#define MAC_XBOX_TAGS_MOVED_BY UINT32_C(0)
#endif
#endif

struct mac_xbox_bsp {
    uint32_t file_offset, size, base, handle;
    uint32_t vertex_buffers, index_buffers; /* counts of the bsp's own buffer tables */
};
struct mac_xbox_map_info {
    uint32_t file_length, tag_data_offset, tag_data_size, tag_count, checksum;
    uint32_t scenario_handle, scenario_address, scenario_type;
    uint32_t vertex_buffers, index_buffers;
    uint32_t bsp_count;
    struct mac_xbox_bsp bsps[MAC_XBOX_MAX_BSPS];
    int compressed_on_disc;
    char name[32], build[32];
};

#endif
