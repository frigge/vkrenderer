#version 450

layout(location = 0) in vec3 position;
layout(location = 1) in vec3 inColor;

layout(location = 0) out vec3 vertColor;

layout (binding = 0) uniform UniformBufferObject {
	mat4 model;
	mat4 view;
	mat4 proj;
} ubo;

void main()
{
	gl_Position = ubo.proj * ubo.view * ubo.model * vec4(position, 1);
	// mat4 view = ubo.view;
	// mat4 model = ubo.model;
	// gl_Position = view * model * vec4(position, 0, 1);
	vertColor   = inColor;
}
