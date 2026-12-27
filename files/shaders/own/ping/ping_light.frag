#version 450
#extension GL_GOOGLE_include_directive : require
// The light of the overlay's ping, on a rectangle over the panel and what lies between it and the radar: what the front throws on the panel's glass,
// what it leaves glowing, and the front itself, one over the other. (Declares everything the vertex program hands on: with less the chip draws noise, 2026-12-01.)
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

void main()
{
	vec2 from = in_place.xy - radar.xy;
	vec2 points = from * front.xy, rims = from * radar.zw;
	float away = sqrt(rims.x * rims.x + rims.y * rims.y);
	float behind = ping_behind(points.x, points.y, away, front.z);
	float window = ping_window(points.x, points.y) * light.x;
	float lit = ping_lit(points.x, points.y, behind, panel.x, panel.y, panel.z, panel.w) * light.y;
	float glow = ping_glow(behind, away, front.w) * window * 0.34;
	float line = ping_line(behind) * window * 0.95;
	// so much of the pale blue (the light and the line), and of the HUD's own (the glow)
	float ice = lit * (1.0 - glow) * (1.0 - line) + line, well = glow * (1.0 - line);
	vec3 both = vec3(0.80392, 0.90196, 1.0) * ice + vec3(0.45882, 0.72941, 1.0) * well;

	out_color = vec4(both * (light.z / max(ice + well, 0.001)), (ice + well) * in_color.a);
}
