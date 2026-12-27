#version 450
// GPU bench: one texture sample, with every interpolator the vertex shader writes declared
// (as the game's generated pixel shaders have them), handed on whole.
layout(location = 0) in vec4 xD0;
layout(location = 1) in vec4 xD1;
layout(location = 2) in vec4 xB0;
layout(location = 3) in vec4 xB1;
layout(location = 4) in vec4 xT0;
layout(location = 5) in vec4 xT1;
layout(location = 6) in vec4 xT2;
layout(location = 7) in vec4 xT3;
layout(location = 8) in float xFog;
layout(location = 0) out vec4 fragment_color;
layout(binding = 0) uniform sampler2D tex0;

void main()
{
	vec4 unused = xD0 + xD1 + xB0 + xB1 + xT1 + xT2 + xT3 + vec4(xFog);
	fragment_color = texture(tex0, xT0.xy) + unused * 0.0;
}
