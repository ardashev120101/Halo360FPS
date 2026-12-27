/*
DSOUND_MIX_BLOCKS.INL (in dsound_sdl.c)

Halo 360 FPS (2026-12-22): a voice, and its way through the head's filters, worked out in blocks of 64 frames, four at a time.

mix_voice does a frame after another: where the voice is in its source as a double, that made a whole number, a row of weights and a part of
the way to the next, eight taps, their sum out of the vector. On the Xbox 360 each of these ways from one unit to another goes through memory
and stalls the thread, so ten milliseconds of sound with the Xbox's own resampler, the 3D filter and the reverberation took longer than ten
milliseconds, and those three were off there from 2026-11-30 on. Here a block's places are worked out first, as whole numbers of 2^-32 of a
source frame; then the source's frames are taken all at once; then every step is done to the whole block in vectors.

It computes what mix_voice does but for the order of the additions: the same sound to float's rounding. Left to mix_voice,
from the frame on where it stops: a voice whose packets end within the block; and whole mixes with another resampler than the Xbox's, on 5.1,
of a number of frames that is not whole fours, or while a voice goes from the pan to the head's filters or back.
HALO_MIX_BLOCKS=0: mix_voice does everything.
*/

#include "mix_four.h"

#define MIX_BLOCK 64
#define MIX_FOURS (MIX_BLOCK / 4)

/* where a voice is within a mix: mix_voice's own numbers, which mix_voice_blocks moves on */
struct mix_run
{
	double step, ramp_step;
	float left, right, room, direct_lowpass, room_lowpass;
	float ramp_left, ramp_right, ramp_room, ramp_direct_lowpass, ramp_room_lowpass;
	float direct_state[2], room_state;
};

static BOOL mix_blocks_on(void)
{
	static int on = -1;

	if (on < 0)
	{
		const char *setting = getenv("HALO_MIX_BLOCKS");

		on = !(setting && setting[0] == '0');
	}
	return on;
}

/* frames of samples into the voice's history from slot on, each twice (sdl_stream.history). A mono voice's second channel is its first, and is
not kept: nothing reads it with the Xbox's resampler */
static void history_put(struct sdl_stream *stream, unsigned long slot, const short *samples, unsigned long frames)
{
	float *left = stream->history[0] + slot, *right = stream->history[1] + slot;
	unsigned long frame = 0;
	mix_four first, second;

	if (stream->channels == 1)
	{
		for (; frame + 8 <= frames; frame += 8)
		{
			mix_load_samples(samples + frame, &first, &second);
			mix_store(left + frame, first);
			mix_store(left + frame + 4, second);
			mix_store(left + frame + RESAMPLER_HISTORY, first);
			mix_store(left + frame + 4 + RESAMPLER_HISTORY, second);
		}
		for (; frame < frames; frame++)
			left[frame] = left[frame + RESAMPLER_HISTORY] = samples[frame] * (1.0f / 32768.0f);
		return;
	}
	for (; frame + 4 <= frames; frame += 4)
	{
		mix_four a, b;

		mix_load_samples(samples + frame * 2, &first, &second);
		a = MIX_EVENS(first, second);
		b = MIX_ODDS(first, second);
		mix_store(left + frame, a);
		mix_store(left + frame + RESAMPLER_HISTORY, a);
		mix_store(right + frame, b);
		mix_store(right + frame + RESAMPLER_HISTORY, b);
	}
	for (; frame < frames; frame++)
	{
		left[frame] = left[frame + RESAMPLER_HISTORY] = samples[frame * 2] * (1.0f / 32768.0f);
		right[frame] = right[frame + RESAMPLER_HISTORY] = samples[frame * 2 + 1] * (1.0f / 32768.0f);
	}
}

/* up to wanted of the voice's next frames into its history; how many there were */
static unsigned long take_frames(struct sdl_stream *stream, unsigned long wanted)
{
	unsigned long taken = 0;

	while (taken < wanted)
	{
		const struct voice_packet *packet = take_packet(stream);
		const unsigned long slot = stream->history_count % RESAMPLER_HISTORY;
		unsigned long some = wanted - taken;

		if (!packet)
			break;
		if (some > packet->frames - stream->cursor)
			some = packet->frames - stream->cursor;
		if (some > RESAMPLER_HISTORY - slot)
			some = RESAMPLER_HISTORY - slot;
		history_put(stream, slot, packet->samples + stream->cursor * stream->channels, some);
		stream->cursor += some;
		stream->history_count += some;
		stream->silence = 0;
		taken += some;
	}
	return taken;
}

/* count frames (whole fours) of one channel through a low pass of eight taps, the first of them back frames before the voice's place: whole
source frames past center, and into the next one, whose upper 8 bits are the row of weights and the rest (part) the way to the row after it */
static void mix_taps(const float *history, unsigned long center, unsigned long back, const unsigned int *whole, const unsigned int *into,
	const mix_four *part, const float (*rows)[8], const float (*deltas)[8], mix_four *heard, unsigned long count)
{
	unsigned long k;

	for (k = 0; k < count; k += 4, part++, heard++)
	{
		mix_four sums[4];

#define TAPS(lane) \
		{ \
			const float *frames = history + (center + whole[k + lane] - back) % RESAMPLER_HISTORY; \
			const mix_four *row = (const mix_four *)rows[into[k + lane] >> 24]; \
			const mix_four *delta = (const mix_four *)deltas[into[k + lane] >> 24]; \
			const mix_four share = MIX_LANE(*part, lane); \
			mix_four first, second; \
			\
			mix_load_two(frames, &first, &second); \
			sums[lane] = mix_madd(second, mix_madd(delta[1], share, row[1]), first * mix_madd(delta[0], share, row[0])); \
		}
		TAPS(0)
		TAPS(1)
		TAPS(2)
		TAPS(3)
#undef TAPS
		*heard = mix_sums(sums[0], sums[1], sums[2], sums[3]);
	}
}

/* count frames through the one-pole low pass y = x + a (y' - x), a moving by ramp a frame; its last output */
static float mix_lowpass(mix_four *heard, unsigned long count, float a, float ramp, float last)
{
	unsigned long k;

	if (ramp)
	{
		float *x = (float *)heard;

		for (k = 0; k < count; k++, a += ramp)
			x[k] = last = flush_denormal(x[k] + a * (last - x[k]));
	}
	else if (a)
	{
		struct mix_pole pole = mix_pole(a, 1.0f - a, last);

		for (k = 0; k < count / 4; k++)
			heard[k] = mix_pole_run(&pole, heard[k]);
		last = flush_denormal(mix_last(pole.last));
	}
	else
	{
		last = ((const float *)heard)[count - 1];
	}
	return last;
}

/* frames of a voice into output (stereo) and send, or into direct (its way through the head's filters is after it) instead of output, from run
on; how many were done: all of them, or those before the block its packets end in. width: the source frames ahead it wants to have taken */
static unsigned long mix_voice_blocks(struct sdl_stream *stream, struct mix_run *run, float *output, float *send, unsigned long frames,
	unsigned long ramp_frames, unsigned long width, BOOL positioned, float *direct)
{
	const double unit = 4294967296.0;
	const mix_four half = mix_all(0.5f);
	const unsigned long channels = stream->channels == 2 ? 2 : 1;
	/* (the history holds 256 frames: what a block's first frame reaches back to and its last one ahead) */
	const unsigned long most = run->step > 2.0 || stream->target_step > 2.0 ? MIX_BLOCK / 2 : MIX_BLOCK;
	unsigned long long at = (unsigned long long)(stream->phase * unit), pace = (unsigned long long)(run->step * unit);
	long long ramp = (long long)(run->ramp_step * unit);
	unsigned long frame = 0;

	while (frame < frames)
	{
		unsigned int whole[MIX_BLOCK] RESAMPLER_ALIGNED, into[MIX_BLOCK] RESAMPLER_ALIGNED;
		mix_four part[MIX_FOURS], heard[2][MIX_FOURS], sent[2][MIX_FOURS];
		const BOOL ramping = frame < ramp_frames;
		unsigned long count = frames - frame < most ? frames - frame : most, channel, k;
		unsigned long long ahead = at, step = pace;
		long wanted;

		if (ramping && count > ramp_frames - frame)
			count = ramp_frames - frame;
		for (k = 0; k < count; k++)
		{
			whole[k] = (unsigned int)(ahead >> 32);
			into[k] = (unsigned int)ahead;
			ahead += step;
			step += (unsigned long long)ramp;
		}
		wanted = (long)(stream->center + whole[count - 1] + width + 1 - stream->history_count);
		if (wanted > 0 && take_frames(stream, (unsigned long)wanted) < (unsigned long)wanted)
			break;

		if (run->left || run->right || run->room || run->ramp_left || run->ramp_right || run->ramp_room)
		{
			for (k = 0; k < count / 4; k++)
				part[k] = mix_part(((const mix_bits *)into)[k]);
			for (channel = 0; channel < channels; channel++)
				mix_taps(stream->history[channel], stream->center, DIRECT_ZERO_CROSSINGS - 1, whole, into, part, direct_phases, direct_deltas,
					heard[channel], count);
		}
		else
		{
			/* (out of earshot: it only moves on) */
			memset(heard, 0, sizeof(heard));
		}
		/* the room send, through the Xbox's other resampler and its own low pass */
		if (run->room || run->ramp_room)
		{
			struct mix_slope room = mix_slope(run->room, run->ramp_room);
			mix_four *to = (mix_four *)(send + frame);

			for (channel = 0; channel < channels; channel++)
				mix_taps(stream->history[channel], stream->center, SEND_ZERO_CROSSINGS - 1, whole, into, part, send_phases, send_deltas,
					sent[channel], count);
			for (k = 0; channels == 2 && k < count / 4; k++)
				sent[0][k] = (sent[0][k] + sent[1][k]) * half;
			run->room_state = mix_lowpass(sent[0], count, run->room_lowpass, run->ramp_room_lowpass, run->room_state);
			for (k = 0; k < count / 4; k++)
			{
				to[k] = mix_madd(sent[0][k], room.now, to[k]);
				room.now += room.step;
			}
		}
		for (channel = 0; channel < channels; channel++)
			run->direct_state[channel] = mix_lowpass(heard[channel], count, run->direct_lowpass, run->ramp_direct_lowpass,
				run->direct_state[channel]);
		if (channels == 1)
			run->direct_state[1] = run->direct_state[0];
		if (direct)
		{
			memcpy(direct + frame, heard[0], count * sizeof(float));
		}
		else if (run->left || run->right || run->ramp_left || run->ramp_right)
		{
			struct mix_slope left = mix_slope(run->left, run->ramp_left), right = mix_slope(run->right, run->ramp_right);
			const mix_four *first = heard[0], *second = heard[channels - 1];
			mix_four *to = (mix_four *)(output + frame * 2);

			for (k = 0; k < count / 4; k++, to += 2)
			{
				mix_four a, b;

				if (positioned)
				{
					const mix_four middle = (first[k] + second[k]) * half, side = (first[k] - second[k]) * half;
					const mix_four far_gain = mix_least(left.now, right.now);

					a = mix_madd(side, far_gain, middle * left.now);
					b = mix_nmsub(side, far_gain, middle * right.now);
				}
				else
				{
					a = first[k] * left.now;
					b = second[k] * right.now;
				}
				to[0] += MIX_HIGH(a, b);
				to[1] += MIX_LOW(a, b);
				left.now += left.step;
				right.now += right.step;
			}
		}

		frame += count;
		stream->center += (unsigned long)(ahead >> 32);
		at = (unsigned int)ahead;
		pace = step;
		if (ramping && frame == ramp_frames)
		{
			/* (at the ramp's end, exactly the new ones, held) */
			run->left = stream->target_left;
			run->right = stream->target_right;
			run->room = stream->target_room;
			run->direct_lowpass = stream->target_direct_lowpass;
			run->room_lowpass = stream->target_room_lowpass;
			run->ramp_left = run->ramp_right = run->ramp_room = run->ramp_direct_lowpass = run->ramp_room_lowpass = 0.0f;
			run->ramp_step = 0.0;
			pace = (unsigned long long)(stream->target_step * unit);
			ramp = 0;
		}
		else if (ramping)
		{
			run->left += run->ramp_left * count;
			run->right += run->ramp_right * count;
			run->room += run->ramp_room * count;
			run->direct_lowpass += run->ramp_direct_lowpass * count;
			run->room_lowpass += run->ramp_room_lowpass * count;
		}
	}
	stream->phase = (double)(unsigned int)at / unit;
	run->step = frame >= ramp_frames ? stream->target_step : (double)pace / unit;
	return frame;
}

/* samples (whole eights) of a finished mix as the console's sound player takes them: 16 bits, the lower byte first, held within full scale. Both
on whole vectors */
static void mix_out(const float *mixed, unsigned char *pcm, unsigned long samples)
{
#if defined(__ALTIVEC__)
	const mix_four full = mix_all(1.0f), least = mix_all(-1.0f), scale = mix_all(32767.0f);
	const vector unsigned short byte = vec_splat_u16(8);
	unsigned long k;

	for (k = 0; k < samples; k += 8)
	{
		const mix_four a = mix_least(mix_most(*(const mix_four *)(mixed + k), least), full) * scale;
		const mix_four b = mix_least(mix_most(*(const mix_four *)(mixed + k + 4), least), full) * scale;
		const vector signed short both = vec_pack(vec_cts((vector float)a, 0), vec_cts((vector float)b, 0));

		vec_st(vec_rl((vector unsigned short)both, byte), 0, (unsigned short *)(pcm + k * 2));
	}
#else
	unsigned long k;

	for (k = 0; k < samples; k++)
	{
		const float sample = mixed[k] < -1.0f ? -1.0f : mixed[k] > 1.0f ? 1.0f : mixed[k];
		const int value = (int)(sample * 32767.0f);

		pcm[k * 2] = (unsigned char)(value & 0xff);
		pcm[k * 2 + 1] = (unsigned char)((value >> 8) & 0xff);
	}
#endif
}

/* whether a mix of so many frames can be done in blocks at all */
static BOOL mix_blocks_fit(const float *output, const float *send, unsigned long frames, unsigned long ramp_frames)
{
	return mix_blocks_on() && resampler_mode == RESAMPLER_XBOX && output_channels == 2 && !((frames | ramp_frames) & 3) &&
		!(((size_t)output | (size_t)send) & 15);
}

/* the reading of an ear's line between two of its frames (hrtf_read's, Catmull-Rom): what each power of the way from one to the next gives the frame two
before, the one before, the one at the place and the one after */
static const float hrtf_between[4][4] RESAMPLER_ALIGNED =
{
	{ 0.0f, 0.0f, 1.0f, 0.0f }, { 0.0f, 0.5f, 0.0f, -0.5f }, { -0.5f, 2.0f, -2.5f, 1.0f }, { 0.5f, -1.5f, 1.5f, -0.5f }
};

/* frames (whole fours) of a mono voice's direct path through the head to each ear, as hrtf_process: from the voice's parameters
(stream->hrtf_current) towards target by a share of the way each frame (0: they are there, and each ear's delay is whole frames, hrtf_place) */
static void hrtf_run(struct sdl_stream *stream, const float *direct, float *output, unsigned long frames, const struct hrtf_parameters *target,
	float share)
{
	const struct hrtf_parameters *now = &stream->hrtf_current;
	float line[2][HRTF_FRAMES + MIX_CHUNK_FRAMES] RESAMPLER_ALIGNED;
	/* the low passes' numbers and states, and each ear's weights of them and the weights' steps, the eight of each side by side */
	float numbers[4][8] RESAMPLER_ALIGNED, states[2][8] RESAMPLER_ALIGNED, weights[2][8] RESAMPLER_ALIGNED, steps[2][8] RESAMPLER_ALIGNED;
	const mix_four *b0 = (const mix_four *)numbers[0], *b1 = (const mix_four *)numbers[1];
	const mix_four *a1 = (const mix_four *)numbers[2], *a2 = (const mix_four *)numbers[3];
	struct mix_slope top_left, top_right, gain;
	mix_four first[2], second[2], to_left[2], to_right[2], step_left[2], step_right[2];
	unsigned long frame;
	int ear, band, number;

	for (band = 0; band < 8; band++)
	{
		for (number = 0; number < 4; number++)
			numbers[number][band] = hrtf.lowpass[band][number];
		states[0][band] = stream->hrtf_bands[band][0];
		states[1][band] = stream->hrtf_bands[band][1];
		for (ear = 0; ear < 2; ear++)
		{
			weights[ear][band] = now->weights[ear][band];
			steps[ear][band] = (target->weights[ear][band] - now->weights[ear][band]) * share;
		}
	}
	for (ear = 0; ear < 2; ear++)
		memcpy(line[ear], stream->hrtf_frames[ear], sizeof(stream->hrtf_frames[ear]));
	top_left = mix_slope(now->weights[0][HRTF_BANDS - 1], (target->weights[0][HRTF_BANDS - 1] - now->weights[0][HRTF_BANDS - 1]) * share);
	top_right = mix_slope(now->weights[1][HRTF_BANDS - 1], (target->weights[1][HRTF_BANDS - 1] - now->weights[1][HRTF_BANDS - 1]) * share);
	gain = mix_slope(now->gain, (target->gain - now->gain) * share);
	for (number = 0; number < 2; number++)
	{
		first[number] = ((const mix_four *)states[0])[number];
		second[number] = ((const mix_four *)states[1])[number];
		to_left[number] = ((const mix_four *)weights[0])[number];
		to_right[number] = ((const mix_four *)weights[1])[number];
		step_left[number] = ((const mix_four *)steps[0])[number];
		step_right[number] = ((const mix_four *)steps[1])[number];
	}

	/* what each ear hears before its delay */
	for (frame = 0; frame < frames; frame += 4)
	{
		const mix_four x = *(const mix_four *)(direct + frame);
		mix_four left[4], right[4];

		/* a frame through the eight low passes (transposed direct form II), and each ear's weighted sum of them in four parts */
#define BANDS(lane) \
		{ \
			const mix_four in = MIX_LANE(x, lane); \
			const mix_four low = mix_madd(b0[0], in, first[0]), high = mix_madd(b0[1], in, first[1]); \
			\
			first[0] = mix_nmsub(a1[0], low, mix_madd(b1[0], in, second[0])); \
			first[1] = mix_nmsub(a1[1], high, mix_madd(b1[1], in, second[1])); \
			second[0] = mix_nmsub(a2[0], low, b0[0] * in); \
			second[1] = mix_nmsub(a2[1], high, b0[1] * in); \
			left[lane] = mix_madd(high, to_left[1], low * to_left[0]); \
			right[lane] = mix_madd(high, to_right[1], low * to_right[0]); \
			to_left[0] += step_left[0]; \
			to_left[1] += step_left[1]; \
			to_right[0] += step_right[0]; \
			to_right[1] += step_right[1]; \
		}
		BANDS(0)
		BANDS(1)
		BANDS(2)
		BANDS(3)
#undef BANDS
		*(mix_four *)(line[0] + HRTF_FRAMES + frame) = mix_madd(x, top_left.now, mix_sums(left[0], left[1], left[2], left[3]));
		*(mix_four *)(line[1] + HRTF_FRAMES + frame) = mix_madd(x, top_right.now, mix_sums(right[0], right[1], right[2], right[3]));
		top_left.now += top_left.step;
		top_right.now += top_right.step;
	}

	/* each ear hears its line its delay later: a delay that moves is read between two frames */
	if (share)
	{
		const mix_four *power = (const mix_four *)hrtf_between;
		mix_four heard[2][MIX_CHUNK_FRAMES / 4];
		unsigned int place[MIX_CHUNK_FRAMES] RESAMPLER_ALIGNED;

		for (ear = 0; ear < 2; ear++)
		{
			/* (in 2^-24 of a frame) */
			unsigned int at = (unsigned int)((1.0f + now->delay[ear]) * 16777216.0f);
			const int step = (int)((target->delay[ear] - now->delay[ear]) * share * 16777216.0f);

			for (frame = 0; frame < frames; frame++, at += (unsigned int)step)
				place[frame] = at;
			for (frame = 0; frame < frames; frame += 4)
			{
				const mix_four way = mix_part(*(const mix_bits *)(place + frame));
				mix_four sums[4];

#define BETWEEN(lane) \
				{ \
					const mix_four t = MIX_LANE(way, lane); \
					const mix_four four = mix_load(line[ear] + HRTF_FRAMES + frame + lane - (place[frame + lane] >> 24) - 2); \
					\
					sums[lane] = four * mix_madd(t, mix_madd(t, mix_madd(t, power[3], power[2]), power[1]), power[0]); \
				}
				BETWEEN(0)
				BETWEEN(1)
				BETWEEN(2)
				BETWEEN(3)
#undef BETWEEN
				heard[ear][frame / 4] = mix_sums(sums[0], sums[1], sums[2], sums[3]);
			}
		}
		for (frame = 0; frame < frames; frame += 4)
		{
			const mix_four a = heard[0][frame / 4] * gain.now, b = heard[1][frame / 4] * gain.now;
			mix_four *to = (mix_four *)(output + frame * 2);

			to[0] += MIX_HIGH(a, b);
			to[1] += MIX_LOW(a, b);
			gain.now += gain.step;
		}
	}
	else
	{
		const float *from_left = line[0] + HRTF_FRAMES - 1 - (long)now->delay[0], *from_right = line[1] + HRTF_FRAMES - 1 - (long)now->delay[1];

		for (frame = 0; frame < frames; frame += 4)
		{
			const mix_four a = mix_load(from_left + frame) * gain.now, b = mix_load(from_right + frame) * gain.now;
			mix_four *to = (mix_four *)(output + frame * 2);

			to[0] += MIX_HIGH(a, b);
			to[1] += MIX_LOW(a, b);
		}
	}

	for (number = 0; number < 2; number++)
	{
		((mix_four *)states[0])[number] = first[number];
		((mix_four *)states[1])[number] = second[number];
	}
	for (ear = 0; ear < 2; ear++)
		memcpy(stream->hrtf_frames[ear], line[ear] + frames, sizeof(stream->hrtf_frames[ear]));
	for (band = 0; band < 8; band++)
	{
		stream->hrtf_bands[band][0] = flush_denormal(states[0][band]);
		stream->hrtf_bands[band][1] = flush_denormal(states[1][band]);
	}
}

/* hrtf_process for a voice that is all in the head's filters: its ramp to the end, then the rest */
static void hrtf_blocks(struct sdl_stream *stream, const float *direct, float *output, unsigned long frames, unsigned long ramp_frames,
	const struct hrtf_parameters *target)
{
	const unsigned long moving = ramp_frames < frames ? ramp_frames : 0, still = (frames - moving) & ~3ul;

	/* (a voice that ends within its ramp, or on no whole four: as before) */
	if (ramp_frames >= frames && ramp_frames)
	{
		hrtf_process(stream, direct, output, frames, ramp_frames, target, 1.0f, 0.0f, 1.0f);
		return;
	}
	if (moving)
	{
		hrtf_run(stream, direct, output, moving, target, 1.0f / (float)ramp_frames);
		stream->hrtf_current = *target;
	}
	if (still)
		hrtf_run(stream, direct + moving, output + moving * 2, still, target, 0.0f);
	if (moving + still < frames)
		hrtf_process(stream, direct + moving + still, output + (moving + still) * 2, frames - moving - still, 0, target, 1.0f, 0.0f, 1.0f);
}
