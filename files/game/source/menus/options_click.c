/*
OPTIONS_CLICK.C

Halo 360 FPS: SOUND SETUP's click (options_click.h says why).
*/

#include "cseries.h"
#include "cache/sound_cache.h"
#include "sound/sound_classes.h"
#include "sound/sound_definitions.h"
#include "tag_files/tag_groups.h"
#include "options_click.h"

/* (as xbox_sound_cache.c names it: where a sound's samples are, once loaded) */
#define cache_base_address unknown1

extern unsigned long const sound_sample_rate_samples_per_second[];

unsigned long system_milliseconds(void);
/* game/source/platform/sound/dsound_sdl.c */
void dsound_sdl_click(void const *samples, unsigned long size, unsigned long channels, unsigned long rate, float gain);

enum
{
	/* (sound_manager.c's numbers) */
	_encoding_stereo = 1,
	_compression_xbox_adpcm = 1,
	/* a click that would come later than this says nothing any more */
	LATEST_MILLISECONDS = 500
};

static struct
{
	boolean waiting;
	real volume;
	unsigned long since;
} click;

/* the menus' sound for a move; a level has only the one for A */
static struct sound_definition *click_sound(void)
{
	static char const *const names[] = { "sound\\sfx\\ui\\cursor", "sound\\sfx\\ui\\forward" };
	short index;

	for (index = 0; index < (short)NUMBEROF(names); index++)
	{
		long tag_index = tag_loaded(SOUND_DEFINITION_TAG, names[index]);

		if (tag_index != NONE)
			return sound_definition_get(tag_index);
	}
	return NULL;
}

/* whether that is settled: played, or there is nothing to play. The gain is
the one the sound manager gives this sound (update_channel_for_impulse_sound),
with the volume that is being set in place of its class's */
static boolean click_play(real volume)
{
	struct sound_definition *definition = click_sound();
	struct sound_pitch_range *range = definition && definition->pitch_ranges.count > 0 ?
		TAG_BLOCK_GET_ELEMENT(&definition->pitch_ranges, 0, struct sound_pitch_range) : NULL;
	struct sound_permutation *sound = range && range->permutations.count > 0 ?
		TAG_BLOCK_GET_ELEMENT(&range->permutations, 0, struct sound_permutation) : NULL;

	if (!sound || definition->compression != _compression_xbox_adpcm)
		return TRUE;
	if (!_sound_cache_sound_request(sound, FALSE, TRUE, FALSE))
		return FALSE;
	dsound_sdl_click((void const *)sound->cache_base_address, sound->samples.size,
		definition->encoding == _encoding_stereo ? 2 : 1,
		(unsigned long)(sound_sample_rate_samples_per_second[definition->sample_rate ? 1 : 0] * range->playback_rate),
		sound->gain * definition->gain_modifier * definition->one_gain_modifier * sound_class_get_gain(definition->sound_class) * volume);
	return TRUE;
}

void options_click(real volume)
{
	click.waiting = !click_play(volume);
	click.volume = volume;
	click.since = system_milliseconds();
}

void options_click_frame(void)
{
	if (click.waiting)
		click.waiting = !click_play(click.volume) && system_milliseconds() - click.since < LATEST_MILLISECONDS;
}
