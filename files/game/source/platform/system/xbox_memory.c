/*
XBOX_MEMORY.C

Xbox contiguous memory (XPhysicalAlloc) and page protection for the Linux
build.

On the Xbox, physical memory at address P is visible at virtual address
0x80000000 + P. The game asks for its game state and tag cache at fixed
addresses that way (physical_memory_map.c), and Direct3D resources carry
physical addresses in their Data fields. A 32-bit Linux process on a 64-bit
kernel owns the whole 4 GB address space, so the layer reserves the same
virtual window at start-up and allocates page-granular blocks inside it:
placed requests at exactly the address asked for, the rest top-down as the
Xbox kernel does.

Halo Custom Edition maps need the window their tag data is linked to,
0x40440000, reserved the same way when the game.custom_edition setting is on
(game/source/other_maps/custom_edition_cache.c).

The web build (HALO_WEB) has no pages to map or protect: WebAssembly's
memory is one block, made large enough that the window is its top 128 MB
(tools/web_build.py), and the C heap stays below it (port/web/src/web_main.c).
A block is cleared when it is allocated, as fresh pages would be, and
protection is only remembered. web_memory.c keeps the heap below the separate
Custom Edition tag window and initializes it after the page's settings.
*/

#include "platform.h"
#include "port_config.h"
#include "other_maps/cache_file_formats.h"
#ifdef HALO_XENON
#include "speed/fast_copy.h"
#endif

#include <errno.h>
#include <string.h>
#ifndef HALO_XENON
#include <sys/mman.h>
#endif
#include <unistd.h>

#ifdef HALO_WEB
#include "../../web/src/web_memory.h"
/* the memory's size: whether it covers the window */
#define web_memory_bytes() ((unsigned long long)__builtin_wasm_memory_size(0) << 16)
#endif

#define PAGE_SIZE_BYTES 0x1000UL
#define CONTIGUOUS_PAGE_COUNT (PLATFORM_CONTIGUOUS_SIZE / PAGE_SIZE_BYTES)

/* per page: 0 free, otherwise the protection of the block (PAGE_*); the
first page of a block also records the block length */
static DWORD page_protection[CONTIGUOUS_PAGE_COUNT];
static unsigned long block_page_count[CONTIGUOUS_PAGE_COUNT];
static BOOL arena_reserved = FALSE;
static pthread_mutex_t arena_lock = PTHREAD_MUTEX_INITIALIZER;
static void *custom_edition_tag_cache = NULL;

#ifndef HALO_XENON
static int protection_to_host(DWORD protect)
{
	switch (protect & 0xff)
	{
	case PAGE_NOACCESS: return PROT_NONE;
	case PAGE_READONLY: return PROT_READ;
	case PAGE_EXECUTE: return PROT_EXEC;
	case PAGE_EXECUTE_READ: return PROT_READ | PROT_EXEC;
	case PAGE_EXECUTE_READWRITE: return PROT_READ | PROT_WRITE | PROT_EXEC;
	default: return PROT_READ | PROT_WRITE;
	}
}
#endif

/* Halo 360 FPS, the Xbox 360 build (libxenon): the window is the console's
whole memory, the program, its heap and its stack included, so only two parts
of it are handed out: the maps' tag data, and the 144 MB of the game's own
memory. The rest is marked taken for good. Who lies where, and why:
game/include/halo_port_capacity.h, "the Xbox 360's memory".
There is no page protection: a block is cleared when it is handed out, and a
protection is only remembered, as in the web build. */
#ifdef HALO_XENON
#define XENON_GAME_STATE_END (HALO_PORT_GAME_STATE_BASE_ADDRESS + HALO_PORT_GAME_STATE_SIZE)
/* (the texture cache takes all of what is above the game state; everything else, 14 MB at the most so far, goes below it) */
typedef char xenon_memory_fits[XENON_ARENA_FIRST < HALO_PORT_GAME_STATE_BASE_ADDRESS &&
	XENON_GAME_STATE_END + HALO_PORT_TEXTURE_CACHE_SIZE <= XENON_ARENA_END ? 1 : -1];
#define XENON_PAGE_TAKEN 0x80000000UL /* (no PAGE_* value: never free, never handed out) */
/* (memfix, 2026-12-04: the game memory's high points, xenon_arena_peaks) */
static unsigned long arena_pages_used, arena_pages_most, arena_lowest_ever = XENON_ARENA_END;
#endif

/* Reserve the window before anything else can map into it. */
__attribute__((constructor(101)))
static void contiguous_arena_reserve(void)
{
#ifdef HALO_XENON
	unsigned long page;

	for (page = 0; page < CONTIGUOUS_PAGE_COUNT; page++)
	{
		unsigned long address = PLATFORM_CONTIGUOUS_BASE + page * PAGE_SIZE_BYTES;
		BOOL usable = (address >= XENON_TAG_CACHE_FIRST && address < XENON_TAG_CACHE_END) ||
			(address >= XENON_ARENA_FIRST && address < XENON_ARENA_END);

		page_protection[page] = usable ? 0 : XENON_PAGE_TAKEN;
	}
	arena_reserved = TRUE;
#elif defined(HALO_WEB)
	if (web_memory_bytes() >= (unsigned long long)PLATFORM_CONTIGUOUS_BASE + PLATFORM_CONTIGUOUS_SIZE)
		arena_reserved = TRUE;
	else
		platform_log("the WebAssembly memory (%llu bytes) does not cover the Xbox contiguous memory window",
			web_memory_bytes());
#else
	void *wanted = (void *)PLATFORM_CONTIGUOUS_BASE;
	void *result = mmap(wanted, PLATFORM_CONTIGUOUS_SIZE, PROT_NONE,
		MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE | MAP_FIXED_NOREPLACE, -1, 0);

	if (result == wanted)
	{
		arena_reserved = TRUE;
	}
	else
	{
		if (result != MAP_FAILED)
			munmap(result, PLATFORM_CONTIGUOUS_SIZE);
		platform_log("cannot reserve the Xbox contiguous memory window at %p (%s)",
			wanted, strerror(errno));
	}
#endif
}

/* The Custom Edition tag cache, reserved before anything else can map into
it (its pages are backed as they are touched); only when Custom Edition maps
may run, as it takes 23 MB of the address space. */
__attribute__((constructor(102)))
static void custom_edition_tag_cache_reserve(void)
{
	void *wanted = (void *)CUSTOM_EDITION_TAG_CACHE_ADDRESS;
	void *result;

#if defined(HALO_WEB) || defined(HALO_XENON)
	/* (and the settings are not read before the page's are in place:
	port/web/src/web_main.c) */
	(void)wanted;
	(void)result;
	return;
#else
	if (!config_boolean("game.custom_edition"))
		return;
	result = mmap(wanted, CUSTOM_EDITION_TAG_CACHE_BYTES, PROT_READ | PROT_WRITE,
		MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE | MAP_FIXED_NOREPLACE, -1, 0);
	if (result == wanted)
	{
		custom_edition_tag_cache = result;
	}
	else
	{
		if (result != MAP_FAILED)
			munmap(result, CUSTOM_EDITION_TAG_CACHE_BYTES);
		platform_log("cannot reserve the Custom Edition tag cache at %p (%s): Custom Edition maps cannot run",
			wanted, strerror(errno));
	}
#endif
}

void *halo_custom_edition_tag_cache(void)
{
#ifdef HALO_WEB
	return web_custom_edition_tag_cache();
#else
	return custom_edition_tag_cache;
#endif
}

BOOL platform_is_contiguous(const void *address)
{
	unsigned long value = (unsigned long)address;

	return value >= PLATFORM_CONTIGUOUS_BASE && value - PLATFORM_CONTIGUOUS_BASE < PLATFORM_CONTIGUOUS_SIZE;
}

/* the lowest page of `count` from first on that is taken; first + count: none is */
static unsigned long pages_first_taken(unsigned long first, unsigned long count)
{
	unsigned long page;

	for (page = first; page < first + count && !page_protection[page]; page++)
		;
	return page;
}

static BOOL pages_free(unsigned long first, unsigned long count)
{
	return first + count <= CONTIGUOUS_PAGE_COUNT && pages_first_taken(first, count) == first + count;
}

/* the highest free run of `count` pages in [from, end), its first a multiple of alignment_pages; CONTIGUOUS_PAGE_COUNT: none */
static unsigned long pages_find(unsigned long from, unsigned long end, unsigned long count, unsigned long alignment_pages)
{
	unsigned long candidate, taken;

	if (end < from + count)
		return CONTIGUOUS_PAGE_COUNT;
	for (candidate = end - count;; candidate = taken - count)
	{
		candidate -= candidate % alignment_pages;
		if (candidate < from)
			return CONTIGUOUS_PAGE_COUNT;
		taken = pages_first_taken(candidate, count);
		if (taken == candidate + count)
			return candidate;
		/* (every run that begins between has that page in it as well. Until 2026-12-23 the next one began a page lower: for the texture cache's 92 MB
		that were 12,288 runs with 17,000 pages looked at in each, 0.6 s of every start on the Xbox 360) */
		if (taken < count)
			return CONTIGUOUS_PAGE_COUNT;
	}
}

void *platform_contiguous_alloc(unsigned long size, unsigned long alignment,
	unsigned long physical_address, DWORD protect)
{
	unsigned long count = (size + PAGE_SIZE_BYTES - 1) / PAGE_SIZE_BYTES;
	unsigned long alignment_pages = alignment > PAGE_SIZE_BYTES ? alignment / PAGE_SIZE_BYTES : 1;
	unsigned long first = CONTIGUOUS_PAGE_COUNT;
	unsigned long page;
	void *address;

	if (!count)
		count = 1;
	protect &= ~(PAGE_WRITECOMBINE | PAGE_NOCACHE);
	if (!protect)
		protect = PAGE_READWRITE;

	pthread_mutex_lock(&arena_lock);
	if (!arena_reserved)
	{
		pthread_mutex_unlock(&arena_lock);
		return NULL;
	}
	if (physical_address != PLATFORM_ANY_PHYSICAL_ADDRESS)
	{
		unsigned long wanted = (physical_address & ~PLATFORM_CONTIGUOUS_BASE) / PAGE_SIZE_BYTES;

		if (pages_free(wanted, count))
			first = wanted;
	}
	else
	{
#ifdef HALO_XENON
		/* (Halo 360 FPS: below the game state first: what is above it is the texture cache's, all of it) */
		if (count < HALO_PORT_TEXTURE_CACHE_SIZE / PAGE_SIZE_BYTES)
			first = pages_find((XENON_ARENA_FIRST - PLATFORM_CONTIGUOUS_BASE) / PAGE_SIZE_BYTES,
				(HALO_PORT_GAME_STATE_BASE_ADDRESS - PLATFORM_CONTIGUOUS_BASE) / PAGE_SIZE_BYTES, count, alignment_pages);
#endif
		/* top-down first fit, like the Xbox contiguous allocator */
		if (first == CONTIGUOUS_PAGE_COUNT)
			first = pages_find(0, CONTIGUOUS_PAGE_COUNT, count, alignment_pages);
	}
	if (first == CONTIGUOUS_PAGE_COUNT)
	{
		pthread_mutex_unlock(&arena_lock);
		return NULL;
	}

	address = (void *)(PLATFORM_CONTIGUOUS_BASE + first * PAGE_SIZE_BYTES);
	memory_watch_forget(address, count * PAGE_SIZE_BYTES);
#if defined(HALO_XENON)
	/* (142 MB of it at the start; memset read each line from memory only to overwrite it) */
	fast_clear(address, count * PAGE_SIZE_BYTES);
#elif defined(HALO_WEB)
	memset(address, 0, count * PAGE_SIZE_BYTES);
#else
	/* map fresh zeroed pages over the reservation */
	if (mmap(address, count * PAGE_SIZE_BYTES, protection_to_host(protect),
		MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED, -1, 0) != address)
	{
		pthread_mutex_unlock(&arena_lock);
		return NULL;
	}
#endif
	for (page = first; page < first + count; page++)
		page_protection[page] = protect;
	block_page_count[first] = count;
#ifdef HALO_XENON
	if ((unsigned long)address >= XENON_ARENA_FIRST)
	{
		arena_pages_used += count;
		if (arena_pages_used > arena_pages_most)
			arena_pages_most = arena_pages_used;
		if ((unsigned long)address != HALO_PORT_GAME_STATE_BASE_ADDRESS && (unsigned long)address < arena_lowest_ever)
			arena_lowest_ever = (unsigned long)address;
	}
#endif
	pthread_mutex_unlock(&arena_lock);
	return address;
}

void platform_contiguous_free(void *address)
{
	unsigned long first, count, page;

	if (!platform_is_contiguous(address))
		return;
	first = ((unsigned long)address - PLATFORM_CONTIGUOUS_BASE) / PAGE_SIZE_BYTES;
	pthread_mutex_lock(&arena_lock);
	count = block_page_count[first];
	if (count)
	{
		memory_watch_forget(address, count * PAGE_SIZE_BYTES);
#if !defined(HALO_WEB) && !defined(HALO_XENON)
		mmap(address, count * PAGE_SIZE_BYTES, PROT_NONE,
			MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE | MAP_FIXED, -1, 0);
#endif
		for (page = first; page < first + count; page++)
			page_protection[page] = 0;
		block_page_count[first] = 0;
#ifdef HALO_XENON
		if ((unsigned long)address >= XENON_ARENA_FIRST)
			arena_pages_used -= count;
#endif
	}
	pthread_mutex_unlock(&arena_lock);
}

#ifdef HALO_XENON
/* (memfix, 2026-12-04: the game memory's high points since the start, kept as blocks are handed out:
the most pages in use at once, and the lowest block ever handed out above the game state) */

void xenon_arena_peaks(unsigned long *used, unsigned long *lowest)
{
	*used = arena_pages_most * PAGE_SIZE_BYTES;
	*lowest = arena_lowest_ever;
}

/* (Halo 360 FPS, HALO_XENON_MEMORY_LOG=1: the game memory's pages in use, and the lowest page in use
above the game state, for xbox360/system/xenon_memory.c's totals) */
void xenon_arena_use(unsigned long *used, unsigned long *lowest)
{
	unsigned long page, first = (XENON_ARENA_FIRST - PLATFORM_CONTIGUOUS_BASE) / PAGE_SIZE_BYTES;
	unsigned long end = (XENON_ARENA_END - PLATFORM_CONTIGUOUS_BASE) / PAGE_SIZE_BYTES;

	*used = 0;
	*lowest = XENON_ARENA_END;
	for (page = first; page < end; page++)
		if (page_protection[page])
		{
			++*used;
			if (*lowest == XENON_ARENA_END && (PLATFORM_CONTIGUOUS_BASE + page * PAGE_SIZE_BYTES < HALO_PORT_GAME_STATE_BASE_ADDRESS ||
				PLATFORM_CONTIGUOUS_BASE + page * PAGE_SIZE_BYTES >= XENON_GAME_STATE_END))
				*lowest = PLATFORM_CONTIGUOUS_BASE + page * PAGE_SIZE_BYTES;
		}
	*used *= PAGE_SIZE_BYTES;
}
#endif

/* ---------- XAPI */

LPVOID WINAPI XPhysicalAlloc(SIZE_T size, ULONG_PTR physical_address, ULONG_PTR alignment, DWORD protect)
{
	/* A highest-acceptable address inside the window places the block
	there, which is how the game gets its fixed game state and tag cache
	addresses; anything else may go anywhere. */
	void *result = platform_contiguous_alloc(size, alignment,
		physical_address < PLATFORM_CONTIGUOUS_SIZE ? physical_address : PLATFORM_ANY_PHYSICAL_ADDRESS,
		protect);

	if (!result)
	{
		platform_log("XPhysicalAlloc: cannot allocate %lu bytes (physical address 0x%08lx)",
			(unsigned long)size, (unsigned long)physical_address);
		SetLastError(ERROR_NOT_ENOUGH_MEMORY);
	}
	return result;
}

VOID WINAPI XPhysicalFree(LPVOID address)
{
	platform_contiguous_free(address);
}

BOOL WINAPI VirtualProtect(LPVOID address, SIZE_T size, DWORD new_protect, PDWORD old_protect)
{
	unsigned long start = (unsigned long)address & ~(PAGE_SIZE_BYTES - 1);
	unsigned long end = ((unsigned long)address + size + PAGE_SIZE_BYTES - 1) & ~(PAGE_SIZE_BYTES - 1);

	if (old_protect)
		*old_protect = platform_is_contiguous(address) ?
			page_protection[(start - PLATFORM_CONTIGUOUS_BASE) / PAGE_SIZE_BYTES] : PAGE_READWRITE;
	memory_watch_forget((void *)start, end - start);
#if !defined(HALO_WEB) && !defined(HALO_XENON)
	if (mprotect((void *)start, end - start, protection_to_host(new_protect)) != 0)
	{
		platform_set_last_error_from_errno(errno);
		return FALSE;
	}
#endif
	if (platform_is_contiguous((void *)start))
	{
		unsigned long page;

		pthread_mutex_lock(&arena_lock);
		for (page = (start - PLATFORM_CONTIGUOUS_BASE) / PAGE_SIZE_BYTES;
			page < (end - PLATFORM_CONTIGUOUS_BASE) / PAGE_SIZE_BYTES && page < CONTIGUOUS_PAGE_COUNT;
			page++)
		{
#ifdef HALO_XENON
			if (page_protection[page] == XENON_PAGE_TAKEN)
				continue; /* (the program's own memory: not a block of the window) */
#endif
			if (page_protection[page])
				page_protection[page] = new_protect & ~(PAGE_WRITECOMBINE | PAGE_NOCACHE);
		}
		pthread_mutex_unlock(&arena_lock);
	}
	return TRUE;
}

VOID WINAPI XPhysicalProtect(LPVOID address, SIZE_T size, DWORD new_protect)
{
	VirtualProtect(address, size, new_protect, NULL);
}

DWORD WINAPI XQueryMemoryProtect(LPVOID address)
{
	DWORD protect = PAGE_READWRITE;

	if (platform_is_contiguous(address))
	{
		pthread_mutex_lock(&arena_lock);
		protect = page_protection[((unsigned long)address - PLATFORM_CONTIGUOUS_BASE) / PAGE_SIZE_BYTES];
		pthread_mutex_unlock(&arena_lock);
#ifdef HALO_XENON
		if (protect == XENON_PAGE_TAKEN)
			protect = PAGE_READWRITE; /* (the program's own memory) */
#endif
		if (!protect)
			protect = PAGE_NOACCESS;
	}
	return protect;
}
