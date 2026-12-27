#version 450
// The loading screen's trail (OpenCE source/interface/progress_bar.c, draw_fade_layer): the picture shown last, four looks a
// little apart, times what stays of it. The game's own program (f_85f292db) gives the four looks and leaves the product to
// the blending; but the Xbox 360's chip cuts a blending's product down to the next lower of its 255 steps, where the Mac's
// rounds it to the nearest. This picture is made of the last one sixty times a second, so it lost half a step each time, ten
// in all: the faint picture away from the light was gone, and the light's soft edge. So the product is made here, and the
// blending multiplies by 1: a colour as it is written is rounded by this chip too. (Both filmed, 2026-12-22:
// with half a step added here everything was nine steps too bright)
// Made into loading_shaders.h. Inputs and constants as shaders/shader_build.py gives the game's own.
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
	vec3 looks = texture(tex0, xT0.xy * texture_scale[0].xy).rgb + texture(tex1, xT1.xy * texture_scale[1].xy).rgb +
		texture(tex2, xT2.xy * texture_scale[2].xy).rgb + texture(tex3, xT3.xy * texture_scale[3].xy).rgb;

	fragment_color = vec4(looks * (0.25 * xD0.a), 1.0);
}
