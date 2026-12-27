/* sound.c: our mixer's ring to the kernel's sound. The mixer (game/source/platform/sound/dsound_sdl.c in the game's tree) keeps some 64 ms waiting, on libxenon as here; a part of them lies with the kernel, so that this thread may be a
   few milliseconds late. It does nothing but copy. */
#include <errno.h>
#include <stdatomic.h>
#include <string.h>

#include "xbox360/behind.h"
#include "xsdk/audio.h"

enum { AHEAD = 4 };        /* pieces of 5.33 ms that the kernel has before it plays them */
static struct door_sound *ring;
static _Atomic bool over;

static uint32_t feeds(void *unused)
{
	uint32_t given = 0;

	(void)unused;
	while (!atomic_load(&over))
	{
		float *frame;
		uint32_t i, there;
		XsdkAudioStats stats;

		if (!NT_SUCCESS(xsdk_audio_next_frame(100, &frame)))
			continue;
		there = __atomic_load_n(&ring->written, __ATOMIC_ACQUIRE) - ring->taken;
		memset(frame, 0, XSDK_AUDIO_FRAME_FLOATS * sizeof *frame);
		if (there >= XSDK_AUDIO_FRAME_SAMPLES)
		{
			for (i = 0; i < XSDK_AUDIO_FRAME_SAMPLES; i++)
			{
				const int16_t *const pair = ring->ring[(ring->taken + i) % DOOR_SOUND_PAIRS];

				frame[XSDK_AUDIO_FRONT_LEFT * XSDK_AUDIO_FRAME_SAMPLES + i] = (float)pair[0] / 32768.0f;
				frame[XSDK_AUDIO_FRONT_RIGHT * XSDK_AUDIO_FRAME_SAMPLES + i] = (float)pair[1] / 32768.0f;
			}
			__atomic_store_n(&ring->taken, ring->taken + XSDK_AUDIO_FRAME_SAMPLES, __ATOMIC_RELEASE);
		}
		else if (ring->written)
			ring->silent++;
		xsdk_audio_queue_frame();
		given++;
		xsdk_audio_stats(&stats);
		ring->ahead = (given - stats.played) * XSDK_AUDIO_FRAME_SAMPLES;
	}
	return 0;
}

int32_t sound_begins(struct door_sound *from)
{
	ring = from;
	if (!NT_SUCCESS(xsdk_audio_open(AHEAD)))
	{
		errno = EIO;
		return -1;
	}
	return aide(feeds, NULL, 5, 3, 64 * 1024) ? 0 : -1;
}

void sound_ends(void)
{
	if (!ring)
		return;
	atomic_store(&over, true);
	xsdk_audio_close();
}
