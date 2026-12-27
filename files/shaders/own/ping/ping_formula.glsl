// How the performance overlay is uncovered beside the radar (2026-12-23, of six mockups: "I like ping"): a ping leaves
// the radar's rim, runs to the right and leaves the panel behind it; put away, it runs back and takes the panel with it. The numbers are the mockup's
// (build/direct_opence/build/counter_anim/proto/anim.py, ping), which he saw.
// One text for two users, and only plain numbers in it for that: the console's two pixel programs (ping_picture.frag, ping_light.frag) and, on the Mac,
// the painter and the tests.
// Lengths are points: the lines of a screen 720 high, beside one player's radar; beside a split screen's smaller one as much shorter (overlay_ping.h).
// x and y: from the radar's middle, to the right and down. away: how far that is with the radar's rim as 1 (the radar is wider than high: not a circle).

float ping_smooth(float v)
{
	float t = clamp(v, 0.0, 1.0);

	return t * t * (3.0 - 2.0 * t);
}

// how far behind the ping's front a place is (less than nothing: the front has yet to come there)
float ping_behind(float x, float y, float away, float reach)
{
	return (reach - away) * sqrt(x * x + y * y) / max(away, 0.001);
}

// how much of the panel is there
float ping_uncovered(float behind)
{
	return ping_smooth(behind * (1.0 / 9.0) + 0.5);
}

// the light the front throws on the panel's glass. left, top, right, bottom: the panel's sides, its corners round over 8 points
float ping_lit(float x, float y, float behind, float left, float top, float right, float bottom)
{
	float across = max(max(left + 8.0 - x, x - right + 8.0), 0.0);
	float down = max(max(top + 8.0 - y, y - bottom + 8.0), 0.0);

	return clamp(8.5 - sqrt(across * across + down * down), 0.0, 1.0) * ping_uncovered(behind) * exp(-abs(behind) * (1.0 / 34.0));
}

// the part of the ring that is seen: the one that runs towards the panel, and nothing inside the radar, which has a ping of its own there
float ping_window(float x, float y)
{
	return ping_smooth((70.0 - abs(y)) * (1.0 / 24.0)) * ping_smooth((x - 8.0) * (1.0 / 46.0));
}

// what the front leaves glowing: long on the side it comes from (onward 1: it runs away from the radar, -1: back to it), short before it
float ping_glow(float behind, float away, float onward)
{
	float after = behind * onward;

	return exp(-max(after, 0.0) * (1.0 / 26.0) - max(-after, 0.0) * (1.0 / 3.0)) * clamp((away - 0.93) * 14.0, 0.0, 1.0);
}

// the front itself, a thin bright line
float ping_line(float behind)
{
	return exp(-behind * behind * (1.0 / 3.61));
}
