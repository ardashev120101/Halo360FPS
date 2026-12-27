/* xgpu_ring.inl: from Play in the launcher to the game, the launcher's loading ring stays on the screen until the game
   draws, dims to black, and the game fades in (2026-12-16: no black flashes, no old start-up picture).
   Part of xbox360/graphics/xgpu.c, which #includes it at its end: not compiled on its own.

   The ring is painted by the processor straight into libxenon's screen buffer, screen_address[0], on hardware thread 2
   (started by the game, only when the launcher said its ring is
   on the screen). While it holds the screen:
     - the start resolves into the second buffer, never into the shown one;
     - every frame is resolved as before (the colour and depth are cleared by it), into the second buffer, but not
       shown: screen_ready stays 0, so neither screen_wait nor the early flip gives the display a new address, and
       the buffers do not swap. The frame counts as taken at once, for the game's present gate (take_seen);
     - the first frame the game draws starts the ring's dimming (RING_DIM_MS); its frames stay hidden until a black
       ring picture is out (or RING_DIM_LIMIT_MS, or the ring stopped by itself), then the ring is stopped (before
       anything is resolved into its buffer, which the swap makes the next back buffer);
     - from that frame on, frames are shown, with black over them fading out over RING_FADE_IN_MS.
   A program without the ring (sent from the Mac, an older launcher, a setting that stopped it early) never holds: its
   screen is black until the game draws. */

/* weak: programs without the ring link none of them */
extern int bootring_turning(void) __attribute__((weak));
extern void bootring_fade_out(unsigned int milliseconds) __attribute__((weak));
extern int bootring_faded(void) __attribute__((weak));
extern int bootring_stop(void) __attribute__((weak));

#define RING_DIM_MS 250u
#define RING_DIM_LIMIT_MS 1000u
#define RING_FADE_IN_MS 500u
#define RING_TICKS_A_MS 49875ull

enum ring_state { RING_NONE, RING_HOLDING, RING_DIMMING, RING_FADING_IN };
static enum ring_state ring_state;
static uint64_t ring_since;
static unsigned int ring_hidden;               /* frames resolved and not shown while it held */
static struct XenosVertexBuffer *ring_black;   /* the fade's square, the whole screen */

static int ring_turning(void)
{
	return bootring_turning && bootring_turning();
}

static unsigned int ring_ms(void)
{
	return (unsigned int)((mftb() - ring_since) / RING_TICKS_A_MS);
}

/* The start: 1 if the ring is on the screen and the layer holds it (frames go to the second buffer, unseen). Before
   screen_setup; ring_start_done after it. */
static int ring_start(void)
{
	static const float corners[6][5] = {
		{ -1, 1, 0, 0, 0 }, { 1, 1, 0, 0, 0 }, { -1, -1, 0, 0, 0 },
		{ 1, 1, 0, 0, 0 }, { 1, -1, 0, 0, 0 }, { -1, -1, 0, 0, 0 } };

	if (!ring_turning() || !bootring_fade_out || !bootring_faded || !bootring_stop)
		return 0;
	blit_load();
	ring_black = blit_vertex && blit_flat ? Xe_CreateVertexBuffer(xe, sizeof(corners)) : NULL;
	if (ring_black)
	{
		memcpy(Xe_VB_Lock(xe, ring_black, 0, sizeof(corners), XE_LOCK_WRITE), corners, sizeof(corners));
		Xe_VB_Unlock(xe, ring_black);
	}
	ring_state = RING_HOLDING;
	ring_since = mftb();
	return 1;
}

/* after screen_setup: with one screen buffer the frames would be resolved into the ring's, shown: it stops now */
static void ring_start_done(void)
{
	if (ring_state != RING_HOLDING)
		return;
	if (!double_buffer)
	{
		bootring_stop();
		ring_state = RING_NONE;
		printf("xgpu: ring: stopped at the start: one screen buffer, the frames would be drawn into the ring's\n");
		return;
	}
	printf("xgpu: ring: the launcher's ring stays on the screen (%08x) until the game draws; frames go to %08x unseen; "
		"then it dims over %u ms and the game fades in over %u ms\n", (unsigned int)screen_address[0],
		(unsigned int)screen_address[1], RING_DIM_MS, RING_FADE_IN_MS);
}

/* black over the whole frame, alpha from 1 to 0 */
static void ring_black_draw(float alpha)
{
	const float black[4] = { 0.0f, 0.0f, 0.0f, alpha };
	unsigned int index;

	xe->controlpacket[3] = 0;
	Xe_InvalidateState(xe);
	Xe_SetCullMode(xe, XE_CULL_NONE);
	Xe_SetZEnable(xe, 0);
	Xe_SetZWrite(xe, 0);
	Xe_SetAlphaTestEnable(xe, 0);
	Xe_SetBlendControl(xe, XE_BLEND_SRCALPHA, XE_BLENDOP_ADD, XE_BLEND_INVSRCALPHA, XE_BLEND_ZERO, XE_BLENDOP_ADD, XE_BLEND_ONE);
	Xe_SetShader(xe, SHADER_TYPE_PIXEL, blit_flat, 0);
	Xe_SetShader(xe, SHADER_TYPE_VERTEX, blit_vertex, 0);
	for (index = 0; index < blit_vert_constant_count; index++)
		Xe_SetVertexShaderConstantF(xe, (int)blit_vert_constants[index].index, blit_vert_constants[index].value, 1);
	for (index = 0; index < 4; index++)
		Xe_SetTexture(xe, (int)index, NULL);
	Xe_SetStreamSource(xe, 0, ring_black, 0, 20);
	/* (register 0 of the vertex shader is the colour it hands on: blit_shaders.h, as overlay_draw) */
	Xe_SetVertexShaderConstantF(xe, 0, black, 1);
	Xe_DrawPrimitive(xe, XE_PRIMTYPE_TRIANGLELIST, 0, 2);
	small_forget_constants();
}

/* at the frame's end, before anything else is drawn over it and before it is resolved: drawn, whether the game drew
   in it. Moves the hand-over on, and draws the fade's black. */
static void ring_before_resolve(int drawn)
{
	switch (ring_state)
	{
	case RING_NONE:
		return;
	case RING_HOLDING:
		if (!ring_turning())
		{
			/* (its limit passed: its last picture is on the screen) */
			printf("xgpu: ring: stopped by itself after %u ms held, %u frames unseen; the game's frames are shown\n",
				ring_ms(), ring_hidden);
			ring_state = RING_FADING_IN;
			ring_since = mftb();
			break;
		}
		if (!drawn)
			return;
		printf("xgpu: ring: the game drew after %u ms held, %u frames unseen: the ring dims\n", ring_ms(), ring_hidden);
		bootring_fade_out(RING_DIM_MS);
		ring_state = RING_DIMMING;
		ring_since = mftb();
		return;
	case RING_DIMMING:
		if (!bootring_faded() && ring_ms() < RING_DIM_LIMIT_MS && ring_turning())
			return;
		printf("xgpu: ring: %s after %u ms; stopped; the game fades in\n", bootring_faded() ? "black" :
			ring_turning() ? "NOT black within the limit" : "stopped by itself", ring_ms());
		bootring_stop();
		ring_state = RING_FADING_IN;
		ring_since = mftb();
		break;
	case RING_FADING_IN:
		break;
	}
	/* RING_FADING_IN */
	if (ring_ms() >= RING_FADE_IN_MS)
	{
		ring_state = RING_NONE;
		printf("xgpu: ring: the game faded in; %u frames were not shown in all\n", ring_hidden);
		return;
	}
	if (ring_black)
		ring_black_draw(1.0f - (float)ring_ms() / (float)RING_FADE_IN_MS);
}

/* after the resolve: whether this frame may be shown (screen_ready); one held back counts as taken at once */
static int ring_lets_show(void)
{
	if (ring_state != RING_HOLDING && ring_state != RING_DIMMING)
		return 1;
	ring_hidden++;
	take_seen(mftb());
	return 0;
}
