#version 450
// GPU bench: no texture, one colour.
layout(location = 0) in vec4 xD0;
layout(location = 0) out vec4 fragment_color;

void main()
{
	fragment_color = xD0;
}
