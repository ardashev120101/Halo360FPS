/* xbox360/graphics/chip_address.h (2026-12-25): a byte's address as the graphics chip has it, and as the processor sees it. All that the chip reads or writes lies in one piece of memory
   that the processor sees at XGPU_WINDOW + the chip's address, whatever is under the program: libxenon's window is the one below, the Xbox's own system has another (xbox360/places.h in the game's tree,
   XENON_WINDOW; scripts/xbox360/objects.sh gives it). A thing that lies elsewhere, such as the program's own data inside the Xbox's system, has no such address. */
#ifndef XGPU_CHIP_ADDRESS_H
#define XGPU_CHIP_ADDRESS_H
#include <stdint.h>
#ifndef XGPU_WINDOW
#define XGPU_WINDOW 0x80000000u
#endif
#ifndef XGPU_CHIP_BITS
#define XGPU_CHIP_BITS 0x1FFFFFFFu   /* 512 MB */
#endif

static inline uint32_t chip_address(const volatile void *seen)
{
	return (uint32_t)(uintptr_t)seen & XGPU_CHIP_BITS;
}

static inline void *seen_address(uint32_t chip)
{
	return (void *)(uintptr_t)(chip | XGPU_WINDOW);
}

#endif
