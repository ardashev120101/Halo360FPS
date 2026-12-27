#version 450
// The loading screen's light (OpenCE source/interface/progress_bar.c, draw_initial_layer): the picture times the light's
// colour times the mask, added to the trail. As the game's own program (f_24edef1e) and the blending after it, but with
// nothing left for the blending to multiply: loading_trail.frag says why.
layout(set = 0, binding = 0, std140) uniform ps_constants
{
	vec4 other[29];
	vec4 texture_scale[4];
};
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
layout(binding = 1) uniform sampler2D tex1;
layout(binding = 2) uniform sampler2D tex2;
layout(binding = 3) uniform sampler2D tex3;

void main()
{
	fragment_color = vec4(texture(tex0, xT0.xy * texture_scale[0].xy).rgb * xD0.rgb *
		(xD0.a * texture(tex1, xT1.xy * texture_scale[1].xy).a), 1.0);
}
