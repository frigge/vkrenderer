#version 450

layout(location = 0) in vec3 position;
layout(location = 1) in vec3 inNormal;

layout(location = 0) out vec3 normal;

layout (binding = 0) uniform UniformBufferObject {
	mat4 model;
	mat4 view;
	mat4 proj;
} ubo;

void main()
{
	gl_Position = ubo.proj * ubo.view * ubo.model * vec4(position, 1);
	mat4 ntrans = transpose(inverse(ubo.view * ubo.model));
	// mat4 ntrans = ubo.view;
	// mat4 ntrans = mat4(1);
	normal   = (ntrans * vec4(inNormal, 0)).xyz;
}
