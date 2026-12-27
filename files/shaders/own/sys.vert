#version 450
// The system layer's vertices (src/sys_draw.h, struct sys_vertex; the launcher's own shader): location 0 is POSITION, 1 COLOR, 2 TEXCOORD (xost's order).
// motion (vertex constant 0, src/sys_slide.h struct sys_motion): x is added to every x in clip space (the blade
// sliding in from the left), y multiplies every opacity (the dimming fading in with it). (0, 1): drawn as made.
layout(set = 0, binding = 0, std140) uniform sys_constants
{
	vec4 motion;
};
layout(location = 0) in vec3 in_position;
layout(location = 1) in vec4 in_color;
layout(location = 2) in vec3 in_texture;   // u, v, sharpness
layout(location = 0) out vec4 out_color;
layout(location = 1) out vec4 out_texture;

void main()
{
	gl_Position = vec4(in_position.x + motion.x, in_position.y, in_position.z, 1.0);
	out_color = vec4(in_color.rgb, in_color.a * motion.y);
	out_texture = vec4(in_texture, 1.0);
}
