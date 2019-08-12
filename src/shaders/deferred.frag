#version 450
#extension GL_ARB_separate_shader_objects : enable

layout (location = 0) in vec2 uv;
layout (location = 0) out vec4 outColor;

struct Light {
	vec3 dir;
	vec3 color;
	float intensity;
};

layout (binding = 0) uniform sampler2D normalTx;
layout (binding = 1) uniform sampler2D albedoTx;
layout (binding = 2) uniform sampler2D specularTx;

layout (binding = 3) uniform UniformBufferObject {
	mat4 model;
	mat4 view;
	mat4 proj;
} ubo;

vec3 fresnel(vec3 c0, vec3 h, vec3 l)
{
	return c0 + (vec3(1) - c0) * pow(max(0, dot(h, l)), 5);
}

float lambert(vec3 n, vec3 l)
{
	return max(0, dot(l, n));
}

float phong(vec3 n, vec3 h, float roughness)
{
	return pow(max(0, dot(h, n)), 1.f / roughness);
}

void main()
{
	// float specular = 0.4f;
	// float roughness = 0.02f;
	mat4 trans = ubo.view * ubo.model;

	Light lights[3];
	lights[0].intensity = 1.0f;
	lights[0].color = vec3(1, 0.8, 0.5);
	lights[0].dir = (trans * vec4(normalize(vec3(-0.1, -1, 0)), 0)).xyz;

	lights[1].intensity = 0.6f;
	lights[1].color = vec3(0.5, 0.8, 1.0);
	lights[1].dir = (trans * vec4(normalize(vec3(0.5, -1, 0)), 0)).xyz;

	// vec3 eye = -ubo.view[2].xyz;
	vec3 eye = vec3(0, 0, -1);

	lights[2].intensity = 0.1f;
	lights[2].color = vec3(1);
	lights[2].dir = eye;

	vec3 normal = texture(normalTx, uv).xyz;
	vec3 albedo = texture(albedoTx, uv).xyz;
	vec4 pbr = texture(specularTx, uv);

	// float specular = pbr.r;
	float specular = 0.4f;
	float roughness = pbr.g;
	float metalness = pbr.b;

	vec3 n = normalize(normal);

	vec3 shading = vec3(0);
	for (int i = 0; i < 3; ++i) {
		Light l = lights[i];
		vec3 h = normalize(-eye + -l.dir);
		vec3 diffuse = albedo * lambert(n, -l.dir);
		float spec = phong(n, h, roughness);
		vec3 phong_shading = vec3(spec * specular);
		vec3 fres = fresnel(phong_shading, n, -l.dir) * 0.01;
		vec3 dielectric = diffuse * (vec3(1) - fres) + fres;

		phong_shading = spec * albedo;
		fres = fresnel(phong_shading, n, -l.dir);
		vec3 electric = fres; 

		vec3 pbrshading = dielectric * (1.f - metalness) + electric * metalness;
		shading += pbrshading * l.color * l.intensity;
	}
	vec3 ambient = vec3(.1);
	shading += ambient * albedo;

	shading = max(vec3(0.0f), shading - vec3(0.004f));
	shading = (shading * (6.2f * shading + vec3(0.5f))) /
	          (shading * (6.2f * shading + vec3(1.7f)) + vec3(0.06f));
	shading  = pow(shading, vec3(1.f / 2.2));
	outColor = vec4(shading, 1);
}
