#version 450
#extension GL_ARB_separate_shader_objects : enable

layout (location = 0) out vec4 outPosition;
// layout (location = 1) out vec4 outNormal;

layout (location = 0) in vec4 inPosition;
layout (location = 1) in vec4 inNormal;

void main()
{
	// outPosition = inPosition;
	// outNormal = vec4(inNormal.xyz, 1.0);
	outPosition = vec4(1);
	// outNormal = vec4(1);
}
