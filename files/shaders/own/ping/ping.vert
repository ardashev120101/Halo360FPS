#version 450
// The performance overlay's vertices while its ping runs (ping_formula.glsl): as the system layer's own (shaders/own/sys.vert, struct sys_vertex),
// and the place on the screen handed on as well, for the two pixel programs to measure from.
layout(set = 0, binding = 0, std140) uniform sys_constants
{
	vec4 motion;        // x: added to every x, y: multiplies every opacity
};
layout(location = 0) in vec3 in_position;
layout(location = 1) in vec4 in_color;
layout(location = 2) in vec3 in_texture;   // u, v, sharpness
layout(location = 0) out vec4 out_color;
layout(location = 1) out vec4 out_texture;
layout(location = 2) out vec4 out_place;

void main()
{
	gl_Position = vec4(in_position.x + motion.x, in_position.y, in_position.z, 1.0);
	out_color = vec4(in_color.rgb, in_color.a * motion.y);
	out_texture = vec4(in_texture, 1.0);
	out_place = vec4(in_position.x + motion.x, in_position.y, 0.0, 1.0);
}
