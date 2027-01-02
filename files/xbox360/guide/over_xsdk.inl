/* over_xsdk.inl: the system's own pictures over ours, inside the Xbox's own system: the Guide that the Xbox button opens (xbox360/guide/guide.c says what the system wants).
   Part of xbox360/graphics/xgpu.c, which #includes it: not compiled on its own.

   Each of our pictures is offered to the system at its end, on the thread that hands it over. While the system has nothing to show, that is 64 words in the ring. While the Guide is open, orders of the system's run there: they
   draw our picture and the Guide over it into a picture of the system's, another size than ours, and that one goes to the display in the place of ours. What they leave behind in the chip is nobody's: the state that
   libxenon set at the start is set again, and the chip's fast memory is cleared again, as our picture's copy had cleared it. */
#define OVER_WORDS 64u
#define OVER_ONLY_CLEARS 0x00200000   /* (with libxenon's 0x00100000 for a copy: RB_COPY_CONTROL's command 3, which copies nothing) */

void Xe_pGInit0(struct XenosDevice *xe), Xe_pGInit1(struct XenosDevice *xe, int arg), Xe_pGInit2(struct XenosDevice *xe), Xe_pGInit4(struct XenosDevice *xe), Xe_pGInit5(struct XenosDevice *xe), Xe_pGInit6(struct XenosDevice *xe),
	Xe_pGInit8(struct XenosDevice *xe), Xe_pGInit10(struct XenosDevice *xe);

static struct door_over over;
static int over_size;                 /* the display takes pictures of the system's size */

/* The state that everything of ours counts on, after orders of the system's. First libxenon's Xe_pGInit without its first order, which starts the reader of orders; it ends with libxenon's own share of the shader unit's registers, 16 for
   the pixel shaders. Then our share, 64 and 64, by the same sequence as at the start (xgpu.c, "The shader unit's register split": every word of it is needed there). Until 2026-12-26, 04:05, the second half was missing here: from the first
   page of the system's on, scenes with many layers that let light through took the chip twice as long for as long as the program ran (c40's canyon 28 ms a picture in the place of 15) */
static void over_state_again(void)
{
	Xe_pGInit4(xe);
	Xe_pGInit5(xe);
	Xe_pGInit6(xe);
	Xe_pGInit10(xe);
	Xe_pBlockUntilIdle(xe);
	Xe_pGInit0(xe);
	rput32(0x0000057e);
	rput32(0x00010019);
	Xe_pGInit1(xe, 0x00040400);
	Xe_pGInit2(xe);
	rput32(0x0000057e);
	rput32(0x0001001a);
	Xe_pGInit8(xe);
	Xe_pBlockUntilIdle(xe);
}

/* after the picture was copied to the screen's buffer, before its end is marked */
static void over_frame(void)
{
	unsigned int word;

	if (!direct_on)
		return;
	Xe_pBlockUntilIdle(xe);           /* (the system's orders read the picture) */
	direct_kick_pending();
	direct_ring_room(2u * OVER_WORDS);
	while (xe->rb_primary_wptr > RING_WORDS - OVER_WORDS)     /* (side by side, not round the ring's end) */
		direct_ring_put(RING_NOTHING);
	over.room = (volatile uint32_t *)((volatile char *)xe->rb_primary + xe->rb_primary_wptr * 4);
	over.picture = seen_address(screen->ptr);
	for (word = 0; word < OVER_WORDS; word++)
		direct_ring_put(RING_NOTHING);
	door_over(&over);
	if (!over.drawn)
		return;
	over_state_again();
	Xe_pInvalidateGpuCache(xe, 0, 0x20000000);
	Xe_InvalidateState(xe);
	small_forget_constants();
	hiz_resolve(xe->rt, OVER_ONLY_CLEARS | XE_SOURCE_COLOR, XE_CLEAR_COLOR | XE_CLEAR_DS);
	hiz_frame();
}

/* the picture that the display gets next has the other size */
static int over_size_changes(void)
{
	return (over.shown != 0) != over_size;
}

/* the address that the display is to have in the place of `ours`, which is the picture handed over last; and the size, when that changes. Under the lock of the display's registers */
static uint32_t over_address(uint32_t ours)
{
	const int system = over.shown != 0;

	if (system != over_size)
	{
		door_size((uint32_t)system);
		over_size = system;
	}
	return system ? over.shown : ours;
}
