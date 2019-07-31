#version 450
#extension GL_ARB_separate_shader_objects : enable

layout (location = 0) out vec4 outNormal;
layout (location = 1) out vec4 outAlbedo;

layout (location = 0) in vec4 inPosition;
layout (location = 1) in vec4 inNormal;
layout (location = 2) in vec2 inUVs;

layout (location = 3) flat in int drawId;

layout (binding = 0) uniform sampler2D albedoTextures[256];
layout (binding = 1) uniform UniformBufferObject {
	mat4 model;
	mat4 view;
	mat4 proj;
} ubo;

layout (binding = 2) uniform TextureIndices {
	int albedo[256];
	int specular[256];
	int roughness[256];
	int metalness[256];
}
textureIndices;

void main()
{
	uint albedoTxIdx = textureIndices.albedo[drawId];
	if (albedoTxIdx != ~0)
		outAlbedo = texture(albedoTextures[albedoTxIdx], inUVs);
	else 
		outAlbedo = vec4(0);
	outNormal   = vec4(inNormal.xyz, 1.0);
}
