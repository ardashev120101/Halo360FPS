#version 450
// The system layer. Letters, rounded shapes and solid fills: the sheet holds each pixel's distance to the shape's edge (0.5 on the
// edge, higher inside); in_texture.z is how many of the screen's pixels its whole range covers, so
// the edge is one pixel soft at any size.
// (Declares everything the vertex shader hands on: with less the chip draws noise, 2026-12-01.)
layout(location = 0) in vec4 in_color;
layout(location = 1) in vec4 in_texture;
layout(location = 0) out vec4 out_color;
layout(set = 0, binding = 0) uniform sampler2D sheet;

void main()
{
	float inside = clamp((texture(sheet, in_texture.xy).g - 0.5) * in_texture.z + 0.5, 0.0, 1.0);
	out_color = vec4(in_color.rgb, in_color.a * inside);
}
