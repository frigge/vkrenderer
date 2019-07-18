#version 450
#extension GL_ARB_separate_shader_objects : enable

layout (location = 0) out vec4 outNormal;
layout (location = 1) out vec4 outAlbedo;

layout (location = 0) in vec4 inPosition;
layout (location = 1) in vec4 inNormal;
layout (location = 2) in vec2 inUVs;

void main()
{
	outAlbedo = vec4(vec3(0.5), 1);
	outNormal   = vec4(inNormal.xyz, 1.0);
}
