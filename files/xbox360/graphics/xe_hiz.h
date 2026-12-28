/* The frame's resolve (the picture copied to the screen, colour and depth
   cleared) with the GPU's hierarchical depth buffer cleared too: libxenon's
   Xe_ResolveInto (xe.c), word for word, but for RB_HIZ_CLEAR set and
   RB_HIZCONTROL 1 where libxenon has 0; and of a part of the screen alone,
   when one is asked for (from, to: left and top, then the first column and row
   past it, each a word, the row in the upper half; to 0: all of it): the chip
   copies that part to its own place, clears it, and touches nothing beside it
   (xsdk, docs/HARDWARE.md, "Resolving part of a target": the window's scissor
   does that). Shared by the game's drawing
   (xbox360/graphics/xgpu.c, whose comment at hiz_frame says what the registers
   do and where that is from) and the bench. 2026-12-01.

   Needs "xe" to be the struct XenosDevice pointer where it is included
   (libxenon's rput32 writes through that name), and <xenos/xe_internal.h>. */
#ifndef XE_HIZ_H
#define XE_HIZ_H

void Xe_pSetSurfaceClip(struct XenosDevice *xe, int offset_x, int offset_y, int sc_left, int sc_top, int sc_right, int sc_bottom);
void Xe_pSetEDRAMLayout(struct XenosDevice *xe);
void Xe_pSetClearValues(struct XenosDevice *xe);
void Xe_pInvalidateGpuCacheAll(struct XenosDevice *xe, int base, int size);

static void hiz_resolve_within(struct XenosSurface *surface, int source, int clear, unsigned int from, unsigned int to)
{
	/* (a copy that clears no depth leaves the hierarchical buffer as it is, as libxenon's does) */
	const int hiz = (clear & XE_CLEAR_DS) != 0;

	if (to)
		Xe_pSetSurfaceClip(xe, 0, 0, (int)(from & 0xFFFFu), (int)(from >> 16), (int)(to & 0xFFFFu), (int)(to >> 16));
	else
		Xe_pSetSurfaceClip(xe, 0, 0, 0, 0, surface->width, surface->height);
	
	Xe_VBBegin(xe, 2);
	float vbdata[6] = 
	{
		-.5, -.5, /* never ever dare to mess with these values. NO, you can not resolve arbitrary areas or even shapes. */
		 surface->width - .5,
		 0,
		 surface->width - .5,
		 surface->height - .5
	};
	
	Xe_VBPut(xe, vbdata, sizeof(vbdata) / 4);
	struct XenosVertexBuffer *vb = Xe_VBEnd(xe);
	Xe_VBPoolAdd(xe, vb);

	Xe_pSetEDRAMLayout(xe);

	rput32(0x00002104); 
		rput32(0x0000000f); // colormask 
	rput32(0x0005210f); 
		rput32(0x44000000); rput32(0x44000000);
		rput32(0xc3b40000); rput32(0x43b40000); 
		rput32(0x3f800000); rput32(0x00000000); 

	int msaavals[] = {0,4,6};
	int pitch;
	switch (surface->format & XE_FMT_MASK)
	{
		case XE_FMT_8888: pitch = surface->wpitch / 4; break;
		case XE_FMT_16161616: pitch = surface->wpitch / 8; break;
		default: pitch = surface->wpitch / 4; break;
	}
	rput32(0x00032318); 
		rput32(0x00100000 | (msaavals[xe->msaa_samples]<<4) | (clear << 8) | source ); // 300 = color,depth clear enabled!
		rput32(surface->ptr);
		rput32((u32)pitch | ((u32)surface->height << 16));
		rput32(0x01000000 | ((surface->format&XE_FMT_MASK)<<7) | ((surface->format&~XE_FMT_MASK)>>6));

	/* (RB_HIZ_CLEAR: what this clear sets the hierarchical buffer to, depth in 2048ths) */
	if (hiz)
	{
		rput32(0x0000231c); rput32((xe->clear_stencil_z >> 8) >> 13);
	}
	Xe_pSetClearValues(xe);
		
	// edram copy
	
	rput32(0x00002208); rput32(0x00000006);
	rput32(0x00002208); rput32((clear&XE_CLEAR_COLOR || surface->base)?6:5);
	rput32(0x00002200); rput32(0x8777);
	rput32(0x000005c8); rput32(0x00020000);
	
	// invalidate state
	
	rput32(0xc0003b00); rput32(0x00000100);

	// load a shader
	
	rput32(0xc0102b00); rput32(0x00000000);
		rput32(0x0000000f); 

		rput32(0x10011002); rput32(0x00001200); rput32(0xc4000000);
		rput32(0x00000000); rput32(0x1003c200); rput32(0x22000000); 
		rput32(0x00080000);	rput32(0x00253b48); rput32(0x00000002); 
		rput32(0xc80f803e); rput32(0x00000000);	rput32(0xc2000000); 
		rput32(0x00000000); rput32(0x00000000); rput32(0x00000000);

	rput32(0x00012180); rput32(0x00010002); rput32(0x00000000); 

	// prepare draw edram FB to real dram FB
	
	rput32(0x00002203); rput32(hiz ? 0x00000001 : 0x00000000);   /* (RB_HIZCONTROL: write the buffer; libxenon has 0) */
	rput32(0x00022100); rput32(0x0000ffff); rput32(0x00000000); rput32(0x00000000); 
	rput32(0x00022204); rput32(0x00010000); rput32(0x00010000); rput32(0x00000300); 
	rput32(0x00002312); rput32(0x0000ffff); 
	rput32(0x0000200d); rput32(0x00000000);

	rput32(0x00054800); rput32((vb->phys_base) | 3); rput32(0x1000001a); rput32(0x00000000); rput32(0x00000000); rput32(0x00000000); rput32(0x00000000);

	rput32(0x00025000); rput32(0x00000000); rput32(0x00000000); rput32(0x00000000);

	// draw command
	
	rput32(0xc0003600); rput32(0x00030088); 
	rput32(0xc0004600); rput32(0x00000006); 
	rput32(0x00002007); rput32(0x00000000); 
	
	// flush dram FB
	
	Xe_pInvalidateGpuCacheAll(xe, surface->ptr, surface->wpitch * surface->height);

	// cleanup
	
	rput32(0x0000057e); rput32(0x00010001); 
	rput32(0x00002318); rput32(0x00000000);
	rput32(0x0000231b); rput32(0x00000000);

	xe->dirty = ~0;
}

static inline void hiz_resolve(struct XenosSurface *surface, int source, int clear)
{
	hiz_resolve_within(surface, source, clear, 0, 0);
}

#endif
