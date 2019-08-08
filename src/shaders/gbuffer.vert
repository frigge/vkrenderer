#version 450
#extension GL_ARB_shader_draw_parameters : enable

layout(location = 0) in vec3 inPosition;
layout(location = 1) in vec3 inNormal;
layout(location = 2) in vec2 inUVs;

layout(location = 0) out vec4 outPosition;
layout(location = 1) out vec4 outNormal;
layout(location = 2) out vec2 outUVs;

layout(location = 3) out int drawId;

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
};

void main()
{
	drawId = gl_DrawIDARB;
	mat4 vp     = ubo.proj * ubo.view;
	outPosition = ubo.model * vec4(inPosition, 1);
	outNormal   = inverse(transpose(ubo.model)) * vec4(inNormal, 0);
	outUVs      = inUVs;
	gl_Position = vp * outPosition;
}
