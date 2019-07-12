#version 450
#extension GL_ARB_separate_shader_objects : enable

layout (location = 0) out vec4 outColor;
layout (location = 0) in vec2 uv;

struct Light {
	vec3 dir;
	vec3 color;
	float intensity;
};

layout (binding = 0) uniform sampler2D positionTx;
layout (binding = 1) uniform sampler2D normalTx;

layout (binding = 2) uniform UniformBufferObject {
	mat4 model;
	mat4 view;
	mat4 proj;
} ubo;

struct Material
{
	float specular;
	float diffuse;
	float roughness;
};

void main()
{
	// Material mat;
	// mat.specular = 0.4f;
	// mat.diffuse = 0.5f;
	// mat.roughness = 0.02f;

	// mat4 trans = ubo.view * ubo.model;

	// Light lights[3];
	// lights[0].intensity = 1.0f;
	// lights[0].color = vec3(1, 0.8, 0.5);
	// lights[0].dir = (trans * vec4(normalize(vec3(-0.1, -1, 0)), 0)).xyz;

	// lights[1].intensity = 0.3f;
	// lights[1].color = vec3(0.5, 0.8, 1.0);
	// lights[1].dir = (trans * vec4(normalize(vec3(0.5, -1, 0)), 0)).xyz;

	// vec3 eye = -ubo.view[2].xyz;

	// lights[2].intensity = 0.2f;
	// lights[2].color = vec3(1);
	// lights[2].dir = vec3(0, 0, -1);

	// vec3 normal = texture(normalTx, uv).xyz;

	// vec3 n = normalize(normal);

	// vec3 shading = vec3(0);
	// for (int i = 0; i < 3; ++i) {
	// 	Light l = lights[i];
	// 	shading += mat.diffuse * max(0, dot(-l.dir, n)) * l.color * l.intensity;
	// 	vec3 h = -normalize(vec3(0, 0, -1) + l.dir);
	// 	shading += pow(max(0, dot(h, n)), 1.f / mat.roughness) * mat.specular * l.color * l.intensity;
	// }
	outColor = vec4(0, 1, 0, 1);
}
