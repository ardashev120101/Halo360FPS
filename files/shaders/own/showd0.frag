#version 450
// Diagnostic pixel shader: the vertex shader's colour output 0 (diffuse 0,
// specular 1) and nothing else (HALO_XENON_SHOW_STAGE=4, xenon_d3d.inl).
layout(location = 0) in vec4 xD0;
layout(location = 0) out vec4 fragment_color;

void main()
{
	fragment_color = vec4(xD0.rgb, 1.0);
}
