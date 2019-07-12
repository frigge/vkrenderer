#version 450

layout(location = 0) in vec3 inPosition;
layout(location = 1) in vec2 inUVs;

layout(location = 1) out vec2 outUVs;

void main()
{
	outUVs = inUVs;
	gl_Position = vec4(inPosition, 1);
}
