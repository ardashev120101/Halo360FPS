/* xgpu_lean.h: Halo 360 FPS drawing-layer check mode (HALO_XENON_LAYER's 8). After Xe_pSetState of each of the game's draws, the command buffer written since is read into a register file and
compared with libxenon's arrays: the control packet (0x2200-0x2208), the four stages' fetch constants (0x4800-0x4817) and
the shader constants (0x4000-0x47FF). libxenon's invariant is that a group not marked holds on the GPU what its array
holds; a difference means other code wrote the GPU's registers without the arrays (or the arrays without the GPU).

(2026-12-17: change 4's lean registers, HALO_XENON_LAYER's 2, and the fixed registers, 16 and 32, were taken out: no gain on the console.)
Uses the caller's `xe` (libxenon's xe_internal.h). Tested on the Mac with libxenon's own upload code.
*/

#ifndef XGPU_LEAN_H
#define XGPU_LEAN_H

#include <stdint.h>
#include <string.h>
#include <stdlib.h>

#define XGPU_LEAN_FETCH_GROUPS 4   /* (the four texture stages: fetch constants 0-23, one group of 6 words each) */

/* HALO_XENON_LAYER's bits (read once): 8 the check mode */
static inline int xgpu_lean_setting(void)
{
	static int bits = -1;

	if (bits < 0)
	{
		const char *setting = getenv("HALO_XENON_LAYER");

		bits = setting ? (int)strtol(setting, NULL, 0) : 0;
		if (bits < 0)
			bits = 0;
	}
	return bits;
}

/* ---------- check mode (HALO_XENON_LAYER's 8): the command buffer read back as the GPU will read it, into a
register file, up to each of our draws; just after Xe_pSetState the registers must hold what libxenon's arrays hold
(the old way's guarantee: every changed group uploaded before the draw). A kick (libxenon's last_wptr moves) or a
buffer started again forgets the file; registers not written since are not compared. */
#define XGPU_LEAN_REGS 0x4900
struct xgpu_lean_check
{
	uint32_t *reg;
	unsigned char *known;
	int pos, last;
	unsigned long checked, differ, forgotten;
	/* (by kind of register: control, texture fetch, shader constants; and the first few differences, said once) */
	unsigned long differ_control, differ_fetch, differ_alu;
	struct { unsigned long draw; unsigned int reg; uint32_t gpu, array; } first[8];
	unsigned int first_count;
};

static inline void xgpu_lean_check_reset(struct xgpu_lean_check *c, int pos, int last)
{
	memset(c->known, 0, XGPU_LEAN_REGS);
	c->pos = pos;
	c->last = last;
	c->forgotten++;
}

static inline void xgpu_lean_check_note(struct xgpu_lean_check *c, unsigned int reg, uint32_t gpu, uint32_t array)
{
	if (c->first_count < 8)
	{
		c->first[c->first_count].draw = c->checked;
		c->first[c->first_count].reg = reg;
		c->first[c->first_count].gpu = gpu;
		c->first[c->first_count].array = array;
		c->first_count++;
	}
}

/* the command buffer read into the register file up to now. 0: nothing to compare (no memory, or the file was just
forgotten: a kick or a buffer started again) */
static inline int xgpu_lean_check_read(struct xgpu_lean_check *c, struct XenosDevice *xe)
{
	const uint32_t *w = (const uint32_t *)xe->rb_secondary;
	int at, end = xe->rb_secondary_wptr;
	unsigned int r;

	if (!c->reg)
	{
		c->reg = (uint32_t *)malloc(XGPU_LEAN_REGS * 4);
		c->known = (unsigned char *)malloc(XGPU_LEAN_REGS);
		if (!c->reg || !c->known)
			return 0;
		xgpu_lean_check_reset(c, end, xe->last_wptr);
		return 0;
	}
	if (xe->last_wptr != c->last || end < c->pos)
	{
		xgpu_lean_check_reset(c, end, xe->last_wptr);
		return 0;
	}
	for (at = c->pos; at < end; )
	{
		uint32_t h = w[at];
		unsigned int type = h >> 30, count = ((h >> 16) & 0x3FFF) + 1, base = h & 0x7FFF, i;

		if (type == 0)
		{
			for (i = 0; i < count && at + 1 + (int)i < end; i++)
			{
				r = (h & 0x8000) ? base : base + i;
				if (r < XGPU_LEAN_REGS)
				{
					c->reg[r] = w[at + 1 + i];
					c->known[r] = 1;
				}
			}
			at += 1 + (int)count;
		}
		else if (type == 1)
		{
			unsigned int r0 = h & 0x7FF, r1 = (h >> 11) & 0x7FF;

			if (at + 2 < end)
			{
				c->reg[r0] = w[at + 1]; c->known[r0] = 1;
				c->reg[r1] = w[at + 2]; c->known[r1] = 1;
			}
			at += 3;
		}
		else if (type == 2)
			at++;
		else
			at += 1 + (int)count;
	}
	c->pos = end;
	return 1;
}

/* after Xe_pSetState of one of our draws. FALSE: no memory for the register file */
static inline int xgpu_lean_check(struct xgpu_lean_check *c, struct XenosDevice *xe)
{
	int bad = 0;
	unsigned int r;

	if (!xgpu_lean_check_read(c, xe))
		return c->reg != NULL;
	c->checked++;
	{
		int control = 0, fetch = 0, alu = 0;

		for (r = 0; r < 9; r++)
			if (c->known[0x2200 + r] && c->reg[0x2200 + r] != xe->controlpacket[r])
			{
				control++;
				xgpu_lean_check_note(c, 0x2200 + r, c->reg[0x2200 + r], xe->controlpacket[r]);
			}
		for (r = 0; r < XGPU_LEAN_FETCH_GROUPS * 6; r++)
			if (c->known[0x4800 + r] && c->reg[0x4800 + r] != xe->fetch_constants[r])
			{
				fetch++;
				xgpu_lean_check_note(c, 0x4800 + r, c->reg[0x4800 + r], xe->fetch_constants[r]);
			}
		for (r = 0; r < 2048; r++)
		{
			uint32_t word;

			memcpy(&word, &xe->alu_constants[r], 4);
			if (c->known[0x4000 + r] && c->reg[0x4000 + r] != word)
			{
				alu++;
				xgpu_lean_check_note(c, 0x4000 + r, c->reg[0x4000 + r], word);
			}
		}
		c->differ_control += control != 0;
		c->differ_fetch += fetch != 0;
		c->differ_alu += alu != 0;
		bad = control + fetch + alu;
	}
	c->differ += bad != 0;
	return 1;
}



#endif
