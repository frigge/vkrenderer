#pragma once

#include "buffer.h"
#include "vkmesh.h"
#include "texture.h"
#include "assimploader.h"
#include "renderer.h"

namespace RenderGraph
{

#define MAX_TEXTURES 256
struct TextureIndices
{
	uint32_t albedo[MAX_TEXTURES];
	uint32_t specular[MAX_TEXTURES];
};

struct Graph;

struct AssetNode
{
	static void uploadGeometry(Renderer *renderer, VkMesh &mesh, geometryloader::Scene objects);

	void initGeometry(Renderer *renderer);
	void loadTextures(Graph *graph, Renderer *renderer);
	void init(Graph *graph, Renderer *renderer);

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
			BufferMapper mapper(device, stagingBuffer);
			std::memcpy(mapper.data, data.data(), buffer.info.size);
		}

		renderer->ctx.copyBuffer(stagingBuffer.buffer, buffer.buffer);
	}

	std::vector<vk::ImageView> albedoViews;
	std::vector<vk::ImageView> specularViews;

	std::string                name;
	std::string                filepath;
	geometryloader::Scene      objects;
	VkMesh                     mesh;
	GPUBuffer<HostVisible>     indirectBuffer;
	std::vector<uint32_t>      material_to_object_mapping;
	TextureIndices             textureIndices;
	UniformBuffer              txIndicesBuffer;
	std::vector<BufferRef>     txIndicesBufferRefs;
};

enum class OutputFormat
{
	Present,
	RGBA16 = (int)vk::Format::eR16G16B16A16Sfloat,
	RGBA8 = (int)vk::Format::eR8G8B8A8Snorm,
	None
};

struct RenderPassOutput
{
	void createOutputTextures(Graph *graph, Renderer *renderer);

	std::string                name;
	uint32_t                   width;
	uint32_t                   height;
	OutputFormat               format;
	std::vector<vk::ImageView> views;
};

struct ShaderNode
{
	std::string name;
	std::string vertexShader;
	std::string fragmentShader;
};

struct UniformBufferNode
{
	UniformBufferNode(size_t size);

	void createBuffer(Renderer *renderer);

	std::string                name;
	size_t                     byteSize;
	std::vector<UniformBuffer> buffers;
	std::vector<BufferRef>     bufferRefs;
};

struct RenderPassConnection
{
	uint32_t node;
	uint32_t output;
};

struct RenderPassNode
{
	RenderPassNode(std::string name);

	void connectTexture(RenderPassConnection connection);

	void initPreDescriptorSets(Graph *graph, Renderer *renderer);
	void initPostDescriptorSets(Renderer *renderer);

	void fillCommandBuffer(Graph *            graph,
	                       Renderer *         renderer,
	                       vk::CommandBuffer &cmd,
	                       uint32_t           i);

	void createOutputTextures(Graph *graph, Renderer *renderer);

	uint32_t                          renderPassIdx{~0u};
	std::string                       name;
	std::vector<RenderPassOutput>     outputs;
	std::vector<RenderPassConnection> connections;
	std::vector<uint32_t>             assets;
	std::vector<uint32_t>             uniformBuffers;
	uint32_t                          shaderNodeIdx;
	bool                              depth{true};
	bool                              imagePlane{false};

	ClearValues clearSettings;
};

struct Graph
{
	void configureRenderer(Renderer *renderer);

	void addUniformBuffer(std::string name, size_t size);

	std::unordered_map<std::string_view, uint32_t> uboMap;
	std::unordered_map<std::string_view, uint32_t> outputMap;

	std::vector<Image>             imageStore;
	std::vector<AssetNode>         assetNodes;
	std::vector<RenderPassNode>    renderPassNodes;
	std::vector<ShaderNode>        shaderNodes;
	std::vector<UniformBufferNode> uniformBufferNodes;
};
}
