/*
XENON_IMMEDIATE_PACKED.H

Halo 360 FPS drawing-layer change 1 (2026-12-16; HALO_XENON_LAYER's
1, off unless set): immediate-mode vertices (decals, the HUD, menus) made in the GPU's own layout as they are given,
on the game's thread, instead of a copy of all sixteen input registers (256 bytes) a vertex that the hooks' thread
then gathers.

The layout is decided once a primitive, at Begin, from the vertex shader's inputs (the hooks' entry for the program:
a bit for each input register, and the stride, 16 bytes an input, in register order): a table gives each register its
place (slot) or none. A packed "current vertex" holds the registers' values; it starts as the registers are at Begin,
a write stores into its slot (one table look-up), and completing a vertex copies it whole (stride bytes, 16 at a time
with the vector unit) to the end of the vertex list. Every vertex is then byte for byte what the old way gave the
GPU: the old copy took every register as it was when the vertex completed, and the hooks kept the inputs, in register
order (xenon_hook_immediate). No per-vertex loop over registers, no bit counting (what made drawopt's bit 8 slower:
its layout was the registers written so far, found while the primitive was being made).

Pure functions on a state of their own.
*/

#ifndef XENON_IMMEDIATE_PACKED_H
#define XENON_IMMEDIATE_PACKED_H

#include <stdlib.h>
#include <string.h>
#ifdef HALO_XENON
/* (newlib's; its malloc.h is not the one on this include path) */
extern void *memalign(size_t alignment, size_t bytes);
#endif
#ifdef __ALTIVEC__
#include <altivec.h>
#endif

#define XENON_IP_REGISTERS 16

struct xenon_ip
{
	/* this primitive's vertices are packed (set at Begin, cleared at End) */
	int active;
	unsigned int inputs, stride, slots;
	signed char slot_of[XENON_IP_REGISTERS];
	/* the vertex being made, in the packed layout */
	float current[XENON_IP_REGISTERS][4] __attribute__((aligned(16)));
	/* the vertices made since Begin: count of them, room for capacity, 16-byte aligned */
	float *vertices;
	unsigned long count, capacity_bytes;
	/* the vertex program at Begin (compared at End and when the shader is set) */
	const void *program;
};

/* the inputs' count: 16 at most, a loop of at most 16 turns once a primitive */
static __inline__ unsigned int xenon_ip_popcount(unsigned int bits)
{
	unsigned int count = 0;

	for (; bits; bits &= bits - 1)
		count++;
	return count;
}

/* at Begin: the layout of a vertex shader with these inputs and stride, the registers as they are now. FALSE (not
active): no input, more than 16, or a stride that is not 16 bytes an input (then the old way is taken) */
static __inline__ int xenon_ip_begin(struct xenon_ip *ip, unsigned int inputs, unsigned int stride,
	const float (*registers)[4], const void *program)
{
	unsigned int reg, slot = 0;

	ip->active = 0;
	ip->count = 0;
	inputs &= (1u << XENON_IP_REGISTERS) - 1;
	if (!inputs || stride != xenon_ip_popcount(inputs) * 16)
		return 0;
	for (reg = 0; reg < XENON_IP_REGISTERS; reg++)
	{
		if (inputs & (1u << reg))
		{
			ip->slot_of[reg] = (signed char)slot;
			memcpy(ip->current[slot], registers[reg], 16);
			slot++;
		}
		else
			ip->slot_of[reg] = -1;
	}
	ip->inputs = inputs;
	ip->stride = stride;
	ip->slots = slot;
	ip->program = program;
	ip->active = 1;
	return 1;
}

/* a register written (reg already checked to be 0-15 by the caller, as set_attribute does) */
static __inline__ void xenon_ip_set(struct xenon_ip *ip, int reg, float a, float b, float c, float d)
{
	int slot = ip->slot_of[reg];

	if (slot >= 0)
	{
		ip->current[slot][0] = a;
		ip->current[slot][1] = b;
		ip->current[slot][2] = c;
		ip->current[slot][3] = d;
	}
}

/* the current vertex to the end of the list. FALSE: no memory (the vertex is dropped, as the old way did) */
static __inline__ int xenon_ip_emit(struct xenon_ip *ip)
{
	unsigned long at = ip->count * ip->stride;
	float *out;
	unsigned int slot;

	if (at + ip->stride > ip->capacity_bytes)
	{
		unsigned long bytes = ip->capacity_bytes ? ip->capacity_bytes * 2 : 256 * 64;
		void *grown = NULL;

		while (bytes < at + ip->stride)
			bytes *= 2;
#ifdef HALO_XENON
		/* (the console's C library has memalign, not posix_memalign: the first build failed to link) */
		grown = memalign(128, bytes);
#else
		if (posix_memalign(&grown, 128, bytes))
			grown = NULL;
#endif
		if (!grown)
			return 0;
		if (ip->vertices)
		{
			memcpy(grown, ip->vertices, at);
			free(ip->vertices);
		}
		ip->vertices = (float *)grown;
		ip->capacity_bytes = bytes;
	}
	out = (float *)((unsigned char *)ip->vertices + at);
	for (slot = 0; slot < ip->slots; slot++)
	{
#ifdef __ALTIVEC__
		vec_st(vec_ld(0, ip->current[slot]), 0, out + slot * 4);
#else
		memcpy(out + slot * 4, ip->current[slot], 16);
#endif
	}
	ip->count++;
	return 1;
}

/* register reg of vertex v as packed, or NULL when it is not an input */
static __inline__ const float *xenon_ip_value(const float *vertices, const signed char *slot_of, unsigned int slots,
	unsigned long v, int reg)
{
	int slot = reg >= 0 && reg < XENON_IP_REGISTERS ? slot_of[reg] : -1;

	return slot < 0 ? NULL : vertices + (v * slots + (unsigned int)slot) * 4;
}

/* the old way, for the tests and the game's check mode: count whole vertices (16 registers each, as
immediate_emit copied them) gathered into the GPU's layout as xenon_hook_immediate does (inputs in register
order, 16 bytes each) */
static __inline__ void xenon_ip_gather_whole(unsigned char *out, const float *whole, unsigned long count,
	unsigned int inputs, unsigned int stride)
{
	unsigned int location, slot = 0;
	unsigned long vertex;

	for (location = 0; location < XENON_IP_REGISTERS; location++)
	{
		if (!(inputs & (1u << location)))
			continue;
		for (vertex = 0; vertex < count; vertex++)
			memcpy(out + vertex * stride + slot * 16, whole + (vertex * XENON_IP_REGISTERS + location) * 4, 16);
		slot++;
	}
}

#endif
