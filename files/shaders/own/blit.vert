#version 450
// GPU bench: position and one texture coordinate, handed on in every place
// the game's pixel shaders read (shaders/shader_build.py's locations).
layout(location = 0) in vec3 in_position;
layout(location = 2) in vec2 in_texcoord;
layout(location = 0) out vec4 xD0;
layout(location = 1) out vec4 xD1;
layout(location = 2) out vec4 xB0;
layout(location = 3) out vec4 xB1;
layout(location = 4) out vec4 xT0;
layout(location = 5) out vec4 xT1;
layout(location = 6) out vec4 xT2;
layout(location = 7) out vec4 xT3;
layout(location = 8) out float xFog;

void main()
{
	gl_Position = vec4(in_position, 1.0);
	xD0 = vec4(0.8, 0.8, 0.8, 1.0);
	xD1 = vec4(0.1, 0.1, 0.1, 1.0);
	xB0 = vec4(0.0, 0.0, 0.0, 1.0);
	xB1 = vec4(0.0, 0.0, 0.0, 1.0);
	xT0 = vec4(in_texcoord, 0.0, 1.0);
	xT1 = vec4(in_texcoord * 3.0, 0.0, 1.0);
	xT2 = vec4(in_texcoord * 5.0, 0.0, 1.0);
	xT3 = vec4(in_texcoord * 7.0, 0.0, 1.0);
	xFog = 1.0;
}
