#version 450
// The one pixel shader of renderer step R2: no textures. Shows the shape of
// what is drawn: the vertex colour, the texture coordinates as a faint
// pattern, and the fog value. Inputs are at the locations
// shaders/shader_build.py gives the game's own shaders.
layout(location = 0) in vec4 xD0;
layout(location = 4) in vec4 xT0;
layout(location = 8) in float xFog;
layout(location = 0) out vec4 fragment_color;

void main()
{
	vec3 pattern = vec3(fract(xT0.x), fract(xT0.y), fract(xT0.x + xT0.y));
	fragment_color = vec4(0.15 + 0.45 * xD0.rgb + 0.4 * pattern, 1.0) * (0.5 + 0.5 * clamp(xFog, 0.0, 1.0));
}
