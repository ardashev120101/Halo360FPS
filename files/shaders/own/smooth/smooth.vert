#version 450
// EDGE SMOOTHING (VIDEO SETUP, 2026-12-27; xbox360/graphics/xgpu_smooth.inl): a square over the screen, and where each of its points finds itself in the
// screen's copy. Hands on one value, the one that smooth.xasm takes.
layout(location = 0) in vec3 in_position;
layout(location = 2) in vec2 in_texcoord;
layout(location = 0) out vec4 here;

void main()
{
	gl_Position = vec4(in_position, 1.0);
	here = vec4(in_texcoord, 0.0, 1.0);
}
