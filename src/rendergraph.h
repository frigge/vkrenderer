#pragma once

#include "buffer.h"
#include "vkmesh.h"
#include "texture.h"
#include "assimploader.h"
#include "renderer.h"

namespace RenderGraph
{

#define MAX_TEXTURES 1024
struct TextureIndices
{
	uint32_t albedo[MAX_TEXTURES];
	uint32_t specular[MAX_TEXTURES];
};

struct Graph;

struct AssetNode
{
	static void uploadGeometry(Renderer *renderer, VkMesh &mesh, geometryloader::Scene objects);

	void initGeometry(Graph *graph);
	void loadTextures(Graph *graph);
	void init(Graph *graph);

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

	std::vector<vk::ImageView> albedoViews;
	std::vector<vk::ImageView> specularViews;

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
	RGBA8 = (int)vk::Format::eR8G8B8A8Snorm
};

struct RenderPassOutput
{
	void createOutputTextures(Graph *graph);

	std::string                name;
	uint32_t                   width;
	uint32_t                   height;
	OutputFormat               format;
	std::vector<vk::ImageView> views;
};

struct ShaderNode
{
	std::string vertexShader;
	std::string fragmentShader;
};

struct UniformBufferNode
{
	UniformBufferNode(size_t size);

	void createBuffer(Renderer *renderer);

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

	void addUniformInput(uint32_t uboNodeIdx);
	void connectTexture(RenderPassConnection connection);
	void setShaderNode(uint32_t idx);

	void initPostDescriptorSets(Graph *graph);
	void initPreDescriptorSets(Graph *graph);

	void fillCommandBuffer(Graph *graph, vk::CommandBuffer &cmd, uint32_t i);

	void createOutputTextures(Graph *graph);

	uint32_t                          renderPassIdx{~0u};
	std::string                       name;
	std::vector<RenderPassOutput>     outputs;
	std::vector<RenderPassConnection> connections;
	std::vector<uint32_t>             assets;
	std::vector<uint32_t>             uniformBuffers;
	uint32_t                          shaderNodeIdx;
	bool                              depth{true};

	ClearValues clearSettings;
};

struct Graph
{
	Graph(Renderer *renderer);

	void configureRenderer();

	Renderer * renderer;

	std::vector<Image> imageStore;

	std::vector<AssetNode>         assetNodes;
	std::vector<RenderPassNode>    renderPassNodes;
	std::vector<ShaderNode>        shaderNodes;
	std::vector<UniformBufferNode> uniformBufferNodes;
};
}
