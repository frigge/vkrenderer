#version 450
#extension GL_ARB_separate_shader_objects : enable

layout (location = 0) out vec4 outNormal;
layout (location = 1) out vec4 outAlbedo;
layout (location = 2) out vec4 outSpecular;

layout (location = 0) in vec4 inPosition;
layout (location = 1) in vec4 inNormal;
layout (location = 2) in vec2 inUVs;

layout (location = 3) flat in int drawId;

layout (binding = 0) uniform sampler2D albedoTextures[256];
layout (binding = 1) uniform sampler2D specularTextures[256];

layout (binding = 2) uniform UniformBufferObject {
	mat4 model;
	mat4 view;
	mat4 proj;
} ubo;

layout (binding = 3) uniform TextureIndices {
	ivec4 albedo[64];
	ivec4 specular[64];
}
textureIndices;

void main()
{
	vec2 uvs = vec2(inUVs.x, 1.f - inUVs.y);
	uint albedoTxIdx = textureIndices.albedo[drawId/4][drawId%4];
	uint specularTxIdx = textureIndices.specular[drawId/4][drawId%4];
	if (albedoTxIdx != ~0) {
		vec4 albedo = texture(albedoTextures[albedoTxIdx], uvs);
		if (albedo.a < 0.3f) discard;
		outAlbedo = pow(albedo, vec4(2.2f));
	} else {
		outAlbedo = vec4(0);
	}

	if (specularTxIdx != ~0) {
		vec4 specular = texture(specularTextures[specularTxIdx], uvs);
		outSpecular = specular;
	}
	else {
		outSpecular = vec4(0);
	}
	outNormal   = vec4(inNormal.xyz, 1.0);
}
