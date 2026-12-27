#version 450
#extension GL_GOOGLE_include_directive : require
// The overlay's panel while its ping runs: as the system layer draws it (shaders/own/sys.frag), and only as much of it as the ping has uncovered.
// (Declares everything the vertex program hands on: with less the chip draws noise, 2026-12-01.)
#include "ping_formula.glsl"
layout(set = 0, binding = 0, std140) uniform ping_constants      // xbox360/overlay/overlay_ping.h, struct og_ping
{
	vec4 radar;
	vec4 front;
	vec4 light;
	vec4 panel;
};
layout(location = 0) in vec4 in_color;
layout(location = 1) in vec4 in_texture;
layout(location = 2) in vec4 in_place;
layout(location = 0) out vec4 out_color;
layout(binding = 0) uniform sampler2D sheet;

void main()
{
	float inside = clamp((texture(sheet, in_texture.xy).g - 0.5) * in_texture.z + 0.5, 0.0, 1.0);
	vec2 from = in_place.xy - radar.xy;
	vec2 points = from * front.xy, rims = from * radar.zw;
	float behind = ping_behind(points.x, points.y, sqrt(rims.x * rims.x + rims.y * rims.y), front.z);

	out_color = vec4(in_color.rgb, in_color.a * inside * ping_uncovered(behind));
}
