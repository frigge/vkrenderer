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

#define MAX_TEXTURES 256
struct TextureIndices
{
	uint32_t albedo[MAX_TEXTURES];
	uint32_t specular[MAX_TEXTURES];
};

struct TextureNode
{
	TextureNode(std::string filepath);

	Texture  texture;
	uint32_t image;
};

struct Graph;

struct AssetNode
{
	static AssetNode fromFile(Renderer *renderer, std::string filepath);
	static void uploadGeometry(Renderer *renderer, VkMesh &mesh, geometryloader::Scene objects);

	void initGeometry(Graph *graph);
	void initTextures(Graph *graph);

	static void uploadTexture(Renderer *renderer, Texture &tx, Image &img);

	vk::ImageView loadTexture(Renderer *          renderer,
	                          const std::string & filepath,
	                          std::vector<Image> &texture_storage);

	template<typename T, typename Buffer>
	static void uploadData(Renderer *renderer, std::vector<T> &data, Buffer &buffer)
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

	geometryloader::Scene  objects;
	std::vector<uint32_t>  textures;
	VkMesh                 mesh;
	GPUBuffer<HostVisible> indirectBuffer;
	std::vector<uint32_t>  material_to_object_mapping;
	TextureIndices         textureIndices;
	UniformBuffer          txIndicesBuffer;
};

struct RenderPassOutput
{
	RenderPassOutput(Renderer *  renderer,
	                 uint32_t    idx,
	                 std::string name,
	                 uint32_t    width,
	                 uint32_t    height,
	                 vk::Format  format,
	                 bool        present);

	std::string name;
	uint32_t width;
	uint32_t height;
	vk::Format format;
	std::vector<vk::ImageView> views;
};

struct ShaderNode
{
	std::string vertexShader;
	std::string fragmentShader;
};

struct UniformBufferNode
{
	UniformBufferNode(Renderer *renderer, size_t size);

	void createBuffer(Renderer *renderer);

	size_t                     byteSize;
	std::vector<UniformBuffer> buffers;
	std::vector<BufferRef>     bufferRefs;
};

struct RenderPassNode
{
	RenderPassNode(Renderer *renderer, std::string name);

	void addOutput(Renderer *  renderer,
	               std::string name,
	               uint32_t    width,
	               uint32_t    height,
	               vk::Format  format,
	               bool        present = false);

	void addUniformInput(Graph *graph, uint32_t uboNodeIdx);

	void createOutputTextures(Graph *graph);
	void setShaderNode(Graph *graph, uint32_t shaderNodeIdx);

	uint32_t                      idx;
	std::vector<RenderPassOutput> outputs;
	std::vector<uint32_t>         assets;
	std::vector<uint32_t>         uniformBuffers;
	uint32_t                      shaderNode;
};

struct RenderData
{
	VkMesh imagePlane;
};

struct Graph
{
	Graph(Renderer *renderer, std::string scene);

	void setupRenderer(std::string scene);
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

	std::vector<Image> imageStore;

	std::vector<TextureNode>       textureNodes;
	std::vector<AssetNode>         assetNodes;
	std::vector<RenderPassNode>    renderPassNodes;
	std::vector<ShaderNode>        shaderNodes;
	std::vector<UniformBufferNode> uniformBufferNodes;
};
}
