/*
DSOUND_REVERB_BLOCKS.INL (in dsound_xbox_reverb.inl)

Halo 360 FPS (2026-12-22): the reverberation, four of its frames (eight of the output's) at a time. reverb_frame reads some thirty places in
its delay lines a frame, and each place is found by four divisions, which take the Xbox 360 seventy clocks each. But nothing in it hears what
went in less than sixteen frames ago (the DSP worked in blocks of sixteen), every line is whole fours long and every delay whole fours but two
taps, which are two frames off; so four frames in a row are four floats side by side in the line, and every place just moves on.

The same sound as reverb_frame's to float's rounding. While the room changes (2 ms), or while the reverberation is faded in
or out, reverb_frame does it. Needs mix_four.h (dsound_mix_blocks.inl).
*/

/* a place in a delay line, a whole four */
struct reverb_place
{
	const float *line;
	unsigned long at, size;
};

/* where the frames that went into line, size long, delay frames before the next ones are (reverb_tap's) */
static struct reverb_place reverb_place(const float *line, long size, long delay)
{
	const long position = (long)(reverb.position % (unsigned long)size);
	struct reverb_place place;

	delay = delay < 16 ? 16 : (delay - 16) % size + 16;
	place.line = line;
	place.size = (unsigned long)size;
	place.at = (unsigned long)((position - delay % size + size) % size);
	return place;
}

MIX_INLINE void reverb_place_on(struct reverb_place *place)
{
	place->at += 4;
	if (place->at == place->size)
		place->at = 0;
}

MIX_INLINE mix_four reverb_next(struct reverb_place *place)
{
	const mix_four v = *(const mix_four *)(place->line + place->at);

	reverb_place_on(place);
	return v;
}

/* a place two frames past a whole four: the four before it, whose last two come first */
struct reverb_place_between
{
	struct reverb_place place;
	mix_four last;
};

static struct reverb_place_between reverb_place_between(const float *line, long size, long delay)
{
	struct reverb_place_between between = { reverb_place(line, size, delay), { 0.0f, 0.0f, 0.0f, 0.0f } };

	between.place.at &= ~3ul;
	between.last = reverb_next(&between.place);
	return between;
}

MIX_INLINE mix_four reverb_next_between(struct reverb_place_between *between)
{
	const mix_four next = reverb_next(&between->place), v = __builtin_shufflevector(between->last, next, 2, 3, 4, 5);

	between->last = next;
	return v;
}

/* four frames into a line where a place is, which moves on */
MIX_INLINE void reverb_put(struct reverb_place *place, mix_four v)
{
	*(mix_four *)(float *)(place->line + place->at) = v;
	reverb_place_on(place);
}

/* how many of the next frames can be done here: whole eights, while nothing fades (0: reverb_frame's turn) */
static unsigned long reverb_steady(const float *send, const float *output, unsigned long frames, float target_level)
{
	if (!mix_blocks_on() || output_channels != 2 || reverb.odd || reverb.fade || reverb.level != target_level ||
		(reverb.delay_fade && !reverb.delay_hold) || (reverb.position & 3) || (((size_t)send | (size_t)output) & 15))
	{
		return 0;
	}
	if (reverb.delay_hold && frames > reverb.delay_hold)
		frames = reverb.delay_hold;
	return frames & ~7ul;
}

/* adds the reverberation of frames of send (reverb_steady's) to output; the loudest of both, at least peak */
static float reverb_blocks(const float *send, float *output, unsigned long frames, float peak)
{
	const struct reverb_parameters *to = &reverb.to, *delays = reverb.delay_hold ? &reverb.delays_from : &reverb.to;
	const float *input = reverb.input;
	const mix_four half = mix_all(0.5f), level = mix_all(reverb.level), behind = mix_all(0.70710678f * reverb.level);
	const mix_four input_gain = mix_all(to->input_gain), loop_input = mix_all(to->loop_input);
	const mix_four network_input = mix_all(to->network_input), late_gain = mix_all(to->late_gain);
	mix_four comb_gains[REVERB_CHANNELS], reflection_gains[REVERB_CHANNELS], onset_gains[2 * REVERB_LINES];
	struct reverb_place reflections = reverb_place(input, REVERB_INPUT_SIZE, delays->reflections_delay);
	struct reverb_place reflection_taps[REVERB_CHANNELS], comb_reads[REVERB_CHANNELS], comb_writes[REVERB_CHANNELS];
	struct reverb_place onset_first = reverb_place(input, REVERB_INPUT_SIZE, delays->late_delay + reverb_onset_taps[0]);
	struct reverb_place_between onset_second = reverb_place_between(input, REVERB_INPUT_SIZE, delays->late_delay + reverb_onset_taps[1]);
	struct reverb_place_between onset_third = reverb_place_between(input, REVERB_INPUT_SIZE, delays->late_delay + reverb_onset_taps[2]);
	struct reverb_place onset_last = reverb_place(input, REVERB_INPUT_SIZE, delays->late_delay + reverb_onset_taps[3]);
	struct reverb_place lines[REVERB_LINES], chain_reads[REVERB_CHAIN][2], chain_writes[REVERB_CHAIN - 1], loop_reads[2], loop_writes[2];
	/* (what goes in now is written where the longest ago is: a delay of the whole line) */
	struct reverb_place input_write = reverb_place(input, REVERB_INPUT_SIZE, REVERB_INPUT_SIZE);
	struct mix_pole line_filters[REVERB_LINES], chain_filters[REVERB_CHAIN - 1], loop_filters[2];
	mix_four loudest = mix_all(peak);
	unsigned long frame;
	int index;

	for (index = 0; index < REVERB_CHANNELS; index++)
	{
		comb_gains[index] = mix_all(reverb_comb_gains[index]);
		reflection_gains[index] = mix_all(to->reflections_gains[index]);
		reflection_taps[index] = reverb_place(input, REVERB_INPUT_SIZE, delays->reflection_taps[index]);
		comb_reads[index] = reverb_place(reverb.combs[index], reverb_comb_sizes[index], delays->comb_delays[index]);
		comb_writes[index] = reverb_place(reverb.combs[index], reverb_comb_sizes[index], reverb_comb_sizes[index]);
	}
	for (index = 0; index < 2 * REVERB_LINES; index++)
		onset_gains[index] = mix_all(to->onset_gains[index]);
	for (index = 0; index < REVERB_LINES; index++)
	{
		lines[index] = reverb_place(reverb.lines[index], reverb_line_lengths[index], reverb_line_lengths[index]);
		line_filters[index] = mix_pole(to->lines[index].a, to->lines[index].b, reverb.line_state[index]);
	}
	for (index = 0; index < REVERB_CHAIN; index++)
	{
		const float *line = index ? reverb.chain[index - 1] : input;

		chain_reads[index][0] = reverb_place(line, REVERB_INPUT_SIZE, delays->chain[index][0]);
		chain_reads[index][1] = reverb_place(line, REVERB_INPUT_SIZE, delays->chain[index][1]);
	}
	for (index = 0; index < REVERB_CHAIN - 1; index++)
	{
		chain_writes[index] = reverb_place(reverb.chain[index], REVERB_INPUT_SIZE, REVERB_INPUT_SIZE);
		chain_filters[index] = mix_pole(to->chain_filter.a, to->chain_filter.b, reverb.chain_state[index]);
	}
	for (index = 0; index < 2; index++)
	{
		loop_reads[index] = reverb_place(reverb.loops[index], REVERB_LOOP_SIZE, delays->loop_length);
		loop_writes[index] = reverb_place(reverb.loops[index], REVERB_LOOP_SIZE, REVERB_LOOP_SIZE);
		loop_filters[index] = mix_pole(to->loop_filter.a, to->loop_filter.b, reverb.loop_state[index]);
	}

	for (frame = 0; frame < frames; frame += 8)
	{
		const mix_four *in = (const mix_four *)(send + frame);
		mix_four *out = (mix_four *)(output + frame * 2);
		const mix_four early = reverb_next(&reflections);
		mix_four channels[REVERB_CHANNELS], taps[REVERB_LINES], onsets[REVERB_LINES], chain[REVERB_CHAIN][2], sums[2], loops[2];
		mix_four mean, network, left, right;

		/* the reflections: each channel's comb */
		for (index = 0; index < REVERB_CHANNELS; index++)
		{
			const mix_four value = mix_madd(comb_gains[index], reverb_next(&comb_reads[index]), early + reverb_next(&reflection_taps[index]));

			reverb_put(&comb_writes[index], value);
			channels[index] = value * reflection_gains[index];
		}
		/* the lines' ends, with the input's onset taps in pairs */
		onsets[0] = reverb_next(&onset_first);
		onsets[1] = reverb_next_between(&onset_second);
		onsets[2] = reverb_next_between(&onset_third);
		onsets[3] = reverb_next(&onset_last);
		for (index = 0; index < REVERB_LINES; index++)
		{
			taps[index] = *(const mix_four *)(lines[index].line + lines[index].at);
			taps[index] = mix_madd(onset_gains[2 * index], onsets[2 * index % REVERB_LINES], taps[index]);
			taps[index] = mix_madd(onset_gains[2 * index + 1], onsets[(2 * index + 1) % REVERB_LINES], taps[index]);
		}
		mean = (taps[0] + taps[1] + taps[2] + taps[3]) * half;
		/* the chain's taps, summed in two, round the loops and into the lines */
		for (index = 0; index < REVERB_CHAIN; index++)
		{
			chain[index][0] = reverb_next(&chain_reads[index][0]);
			chain[index][1] = reverb_next(&chain_reads[index][1]);
		}
		sums[0] = chain[0][1] + chain[1][0] + chain[2][0] + chain[3][1];
		sums[1] = chain[0][0] + chain[1][1] + chain[2][1] + chain[3][0];
		network = network_input * (sums[0] + sums[1]);
		for (index = 0; index < 2; index++)
		{
			loops[index] = mix_madd(loop_input, sums[index], reverb_next(&loop_reads[index]));
			reverb_put(&loop_writes[index], mix_pole_run(&loop_filters[index], loops[index]));
		}
		for (index = 0; index < REVERB_CHAIN - 1; index++)
			reverb_put(&chain_writes[index], mix_pole_run(&chain_filters[index], chain[index][1]));
		/* the network: a Householder reflection of the lines' ends, decayed */
		for (index = 0; index < REVERB_LINES; index++)
			reverb_put(&lines[index], mix_pole_run(&line_filters[index], taps[index] - mean + network));
		/* (the reverb takes every other frame, and plays each of its own twice) */
		reverb_put(&input_write, MIX_EVENS(in[0], in[1]) * input_gain);
		loudest = mix_most(loudest, mix_most(mix_size(in[0]), mix_size(in[1])));
		for (index = 0; index < REVERB_CHANNELS; index++)
		{
			channels[index] = mix_madd(late_gain, mix_madd(half, loops[index / 2], taps[index]), channels[index]);
			loudest = mix_most(loudest, mix_size(channels[index]));
		}
		left = mix_madd(channels[2], behind, channels[0] * level);
		right = mix_madd(channels[3], behind, channels[1] * level);
		out[0] += __builtin_shufflevector(left, right, 0, 4, 0, 4);
		out[1] += __builtin_shufflevector(left, right, 1, 5, 1, 5);
		out[2] += __builtin_shufflevector(left, right, 2, 6, 2, 6);
		out[3] += __builtin_shufflevector(left, right, 3, 7, 3, 7);
	}

	for (index = 0; index < REVERB_LINES; index++)
		reverb.line_state[index] = flush_denormal(mix_last(line_filters[index].last));
	for (index = 0; index < REVERB_CHAIN - 1; index++)
		reverb.chain_state[index] = flush_denormal(mix_last(chain_filters[index].last));
	for (index = 0; index < 2; index++)
		reverb.loop_state[index] = flush_denormal(mix_last(loop_filters[index].last));
	reverb.position += frames / 2;
	reverb_delays_step(frames);
	{
		const mix_four most = mix_most(loudest, __builtin_shufflevector(loudest, loudest, 2, 3, 0, 1));

		return most[0] > most[1] ? most[0] : most[1];
	}
}
