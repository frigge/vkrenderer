#pragma once

#include "buffer.h"
#include "vkmesh.h"
#include "texture.h"
#include "assimploader.h"
#include "renderer.h"

struct UniformBufferObject
{
	glm::mat4 model;
	glm::mat4 view;
	glm::mat4 proj;
};

namespace RenderGraph
{

struct TextureNode
{
};

struct AssetNode
{
};

struct RenderPassNode
{
};

struct RenderData
{
	GPUBuffer<HostVisible>     indirectBuffer;
	UniformBuffer              txIndicesBuffer;
	std::vector<UniformBuffer> mvpBuffer;
	VkMesh                     mesh;
	VkMesh                     imagePlane;
};

#define MAX_TEXTURES 256
struct TextureIndices
{
	uint32_t albedo[MAX_TEXTURES];
	uint32_t specular[MAX_TEXTURES];
};


struct Graph
{
	Graph(Renderer *renderer, std::string scene);

	void setupRenderer(std::string scene);

	template<typename T, typename Buffer>
	void uploadData(std::vector<T> &data, Buffer &buffer)
	{
		auto device    = *renderer->ctx.dev;
		auto allocator = renderer->ctx.allocator;

		size_t        sizeInBytes = data.size() * sizeof(T);
		StagingBuffer stagingBuffer(allocator, sizeInBytes);

		{
			BufferMapper<T> mapper(device, stagingBuffer);
			std::memcpy(mapper.data, data.data(), buffer.info.size);
		}

		renderer->ctx.copyBuffer(stagingBuffer.buffer, buffer.buffer);
	}

	void uploadTexture(Texture &tx, Image &img);

	vk::ImageView loadTexture(const std::string & filepath,
	                          std::vector<Image> &texture_storage);

	void initTextures(geometryloader::Scene &objects);

	void uploadGeometry(VkMesh &              mesh,
						geometryloader::Scene objects);

	void initGeometry(std::string scene);

	void initImagePlane();

	void fillCommandBuffers();

	std::tuple<std::vector<vk::ImageView>,
	           std::vector<vk::ImageView>,
	           std::vector<vk::ImageView>>
	setupGBufferRenderPass(std::string scene);

	void setupOutputPass(std::vector<vk::ImageView> gbNormalViews,
	                     std::vector<vk::ImageView> gbAlbedoViews,
	                     std::vector<vk::ImageView> gbSpecularViews);

	Renderer * renderer;
	RenderData renderData;

	std::vector<Image>    imageStore;
	std::vector<uint32_t> material_to_object_mapping;

	TextureIndices textureIndices;
};
}
