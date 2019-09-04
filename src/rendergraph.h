#pragma once

#include "buffer.h"
#include "vkmesh.h"
#include "texture.h"
#include "assimploader.h"
#include "renderer.h"
#include "hashmap.h"

namespace RenderGraph
{

#define MAX_TEXTURES 256
struct TextureIndices
{
	uint32_t albedo[MAX_TEXTURES];
	uint32_t specular[MAX_TEXTURES];
};

struct Graph;

struct VertexAttributeNode
{
	std::string        name;
	uint32_t           size{0};
	vk::Format         format{0};
	VertexBuffer       buffer;
	std::vector<float> data;
};

struct ImageNode
{
	void createImage(Graph *   graph,
	                 Renderer *renderer,
	                 uint32_t  width,
	                 uint32_t  height);

	std::string                name;
	uint32_t                   idx{~0u};
	std::vector<vk::ImageView> views;
	vk::Format                 format;
};

struct AssetNode
{
	void initGeometry(Graph *graph, Renderer *renderer);
	void loadTextures(Graph *graph, Renderer *renderer);
	void init(Graph *graph, Renderer *renderer);

	void createGeometryBuffers(Graph *graph, Renderer *renderer);
	void uploadGeometry(Graph *graph, Renderer *renderer);
	static void uploadTexture(Renderer *renderer, Texture &tx, Image &img);

	vk::ImageView loadTexture(Renderer *          renderer,
	                          const std::string & filepath,
	                          std::vector<Image> &texture_storage);

	template<typename T, typename Buffer>
	static void uploadData(Renderer *renderer, const std::vector<T> &data, Buffer &buffer)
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
	std::vector<uint32_t>      images;

	std::vector<uint32_t>  vertexAttributes;
	std::string            name;
	std::string            filepath;
	geometryloader::Scene  objects;
	VkMesh                 mesh;
	GPUBuffer<HostVisible> indirectBuffer;
	std::vector<uint32_t>  material_to_object_mapping;
	TextureIndices         textureIndices;
	UniformBuffer          txIndicesBuffer;
	IndexBuffer            meshIndexBuffer;
	std::vector<BufferRef> txIndicesBufferRefs;
};

struct ShaderNode
{
	std::vector<uint32_t> readShader(std::string filepath) const;
	std::vector<uint32_t> getVertexShaderByteCode();
	std::vector<uint32_t> getFragmentShaderByteCode();

	std::string           name;
	std::string           vertexShader;
	std::string           fragmentShader;
	std::vector<uint32_t> vertexShaderByteCode;
	std::vector<uint32_t> fragmentShaderByteCode;
};

struct UniformBufferNode
{
	void createBuffer(Renderer *renderer);

	std::string                name;
	size_t                     byteSize;
	std::vector<UniformBuffer> buffers;
	std::vector<BufferRef>     bufferRefs;
};

struct RenderPassNode
{
	RenderPassNode(std::string name, uint32_t width, uint32_t height);

	void connectTexture(uint32_t image);

	void initPreDescriptorSets(Graph *graph, Renderer *renderer);
	void initPostDescriptorSets(Graph *graph, Renderer *renderer);

	void fillCommandBuffer(Graph *            graph,
	                       Renderer *         renderer,
	                       vk::CommandBuffer &cmd,
	                       uint32_t           i);

	void initImages(Graph *graph, Renderer *renderer);

	uint32_t              renderPassIdx{~0u};
	std::string           name;
	std::vector<uint32_t> outputs;
	std::vector<uint32_t> inputs;
	std::vector<uint32_t> assets;
	std::vector<uint32_t> uniformBuffers;
	std::vector<uint32_t> pushConstants;
	uint32_t              shaderNodeIdx{~0u};
	bool                  depth{true};
	bool                  imagePlane{false};

	uint32_t width;
	uint32_t height;

	ClearValues clearSettings;
};

struct Graph
{
	Graph();
	void configureRenderer(Renderer *renderer);

	VertexAttributeNode &getVertexAttributeNode(std::string name);
	AssetNode &          getAssetNode(std::string name);
	RenderPassNode &     getRenderPassNode(std::string name);
	UniformBufferNode &  getUniformBufferNode(std::string name);
	ShaderNode &         getShaderNode(std::string name);
	ImageNode &          getImageNode(std::string name);

	hashmap<std::string, uint32_t> vertexAttributeNodeMap;
	hashmap<std::string, uint32_t> assetNodeMap;
	hashmap<std::string, uint32_t> renderPassNodeMap;
	hashmap<std::string, uint32_t> uboNodeMap;
	hashmap<std::string, uint32_t> shaderNodeMap;
	hashmap<std::string, uint32_t> imageNodeMap;

	std::vector<Image>               imageStore;
	std::vector<VertexAttributeNode> vertexAttributeNodes;
	std::vector<AssetNode>           assetNodes;
	std::vector<RenderPassNode>      renderPassNodes;
	std::vector<UniformBufferNode>   uniformBufferNodes;
	std::vector<ShaderNode>          shaderNodes;
	std::vector<ImageNode>           imageNodes;
};
}
