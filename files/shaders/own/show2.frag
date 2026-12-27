#version 450
// Diagnostic pixel shader: what texture stage 2 gives at the draw's own
// coordinates, and nothing else (HALO_XENON_SHOW_STAGE, xenon_d3d.inl).
layout(location = 6) in vec4 xT2;
layout(location = 0) out vec4 fragment_color;
layout(binding = 0) uniform sampler2D tex0;
layout(binding = 1) uniform sampler2D tex1;
layout(binding = 2) uniform sampler2D tex2;
layout(binding = 3) uniform sampler2D tex3;

void main()
{
	fragment_color = vec4(texture(tex2, xT2.xy).rgb, 1.0);
}
