/*
XENON_SOUND.C (xsdk)

The mixer's pieces (game/source/platform/sound/dsound_sdl.c) to the Xbox's own sound: put into a ring that a thread of the system's empties (xbox360/sound/sound.c). What still waits is what lies in the ring and what the
kernel has and has not played.
*/
#include <malloc.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "xbox360/layer.h"
#include "xbox360/door.h"

void xenon_thread_yield(void);
void xenon_thread_nap(void);

static struct door_sound *sound;

void xenon_sound_init(void)
{
	static struct door_work work;

	sound = memalign(128, sizeof(*sound));
	if (!sound)
		return;
	memset(sound, 0, sizeof(*sound));
	work.kind = DOOR_SOUND;
	work.with = sound;
	door_give(&work);
	while (!work.done)
	{
		xenon_thread_yield();
		xenon_thread_nap();
	}
	printf("xenon: sound: %s\n", work.result < 0 ? "REFUSED by the system" : "through the Xbox's own, 48 kHz");
}

void xenon_sound_submit(void *samples, int bytes)
{
	const unsigned char *from = samples;   /* (low byte first, left then right: as libxenon wants them) */
	uint32_t pairs = (uint32_t)bytes / 4, i, at;

	if (!sound)
		return;
	at = sound->written;
	for (i = 0; i < pairs; i++, from += 4)
	{
		int16_t *const pair = sound->ring[(at + i) % DOOR_SOUND_PAIRS];

		pair[0] = (int16_t)(from[1] << 8 | from[0]);
		pair[1] = (int16_t)(from[3] << 8 | from[2]);
	}
	__atomic_store_n(&sound->written, at + pairs, __ATOMIC_RELEASE);
}

/* (pieces of 5.33 ms that the kernel asked for and the ring did not have: silence was heard. The game's own count, "ran dry", asks how much waits when it brings the next piece, and the silent ones wait as well) */
unsigned long xenon_sound_silent(void) { return sound ? sound->silent : 0; }

int xenon_sound_get_unplayed(void)
{
	return sound ? (int)((sound->written - sound->taken + sound->ahead) * 4) : 0;
}
