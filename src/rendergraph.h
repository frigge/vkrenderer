#pragma once

#include "buffer.h"
#include "accelerationstructure.h"
#include "texture.h"
#include "assimploader.h"
#include "renderer.h"
#include "hashmap.h"
#include "list.h"
#include "stack.h"

//TODO: move resources entirely to the renderer to make the whole
//rendergraph a lightweight representation of a potential rendering
//system and have the constructed renderer including all of its
//resources be entirely separate. This would hopefully simplify
//creating and recreating rendergraphs on the fly

namespace RenderGraph
{
uint32_t get_node_idx(const hashmap<std::string, uint32_t> &map,
                      const char *                          map_name,
                      std::string_view                      key,
                      std::string                           error_message = "");

void uploadTexture(Renderer *renderer, Texture &tx, Image &img);

#define MAX_TEXTURES 256
    struct TextureIndices
{
	uint32_t albedo[MAX_TEXTURES];
	uint32_t specular[MAX_TEXTURES];
};

struct Graph;

struct AccelerationStructureNode
{
	void init(Graph *graph, Renderer *renderer);

	void createBottomLevel(Graph *graph, Renderer *renderer);
	void createTopLevel(Graph *graph, Renderer *renderer);
	void buildAccelerationStructure(vk::CommandBuffer cmd,
	                                Graph *           graph,
	                                Renderer *        renderer,
	                                bool              update,
	                                bool              tl_only = false);

	std::string name;

	AccelerationStructure        topLevel;
	Array<AccelerationStructure> bottomLevels;

	//TODO move all buffers to BufferNodes to make it more consistent
	Buffer scratchBuffer;
	uint32_t instanceDataIdx;

	Array<vk::GeometryNV> geometry;

	std::vector<vk::AccelerationStructureNV> topLevelRefs;

	uint32_t asset{~0u};
};

enum class PipelineType {
	Graphics,
	Compute,
	Raytracing
};

struct PotentialTransition : ImageTransition
{
	uint32_t lastRenderPassIdx;
};

struct DescriptorSetNode
{
	struct Descriptor
	{
		uint32_t             idx;
		uint32_t             binding;
		vk::DescriptorType   type;
		vk::ShaderStageFlags shaderStages;
	};

	void init(Graph *graph,  Renderer *renderer);
	void create(Renderer *renderer);

	void bind(vk::CommandBuffer cmd,
	          Graph *           graph,
	          Renderer *        renderer,
	          Pipeline *        pipeline,
	          uint32_t          setIdx,
	          uint32_t          i);

	void configureTransitions(Graph &                     graph,
	                          Array<PotentialTransition> &potentialTransitions,
	                          uint32_t                    renderPassIdx,
	                          PipelineType                pipelineType);

	void executePreTransitions(vk::CommandBuffer cmd,
	                           Graph *           graph,
	                           Renderer *        renderer,
	                           uint32_t          i);

	struct TransitionInfo
	{
		uint32_t imageIdx;
		uint32_t transitionChainLinkIdx;
	};

	uint32_t                idx{~0u};
	std::string             name;
	std::vector<Descriptor> descriptors;
	Array<TransitionInfo> preTransitions;
};

struct VertexAttributeNode
{
	std::string             name;
	uint32_t                size{0};
	std::vector<vk::Format> formats;
	uint32_t                bufferIdx;
};

struct TransitionChainLink
{
	ImageTransition transition;
	uint32_t        renderpass;
	PipelineStage   stage;
	bool            preTransition{true};
	bool            renderPassOutput{false};
};

struct ImageNode
{
	void create(Graph *graph, Renderer *renderer, bool setLayout = true);
	void createImagePerSwapchain(Graph *graph, Renderer *renderer);

	std::string                name;
	std::vector<uint32_t>      idx;
	uint32_t                   width{0};
	uint32_t                   height{0};
	uint32_t                   depth{1};
	std::vector<vk::ImageView> views;
	vk::Format                 format;
	VkFlags                    usage;
	uint32_t                   array_size{1};

	Array<TransitionChainLink> transitionChain;

	bool inherit_swapchain_resolution{false};
	bool per_swapchain_image{false};
};

struct RenderPassNode;

struct AssetNode
{
	void initGeometry(Graph *graph, Renderer *renderer);
	void init(Graph *graph, Renderer *renderer);

	void createGeometryBuffers(Graph *graph, Renderer *renderer);
	void uploadGeometry(Graph *graph, Renderer *renderer);
	static void uploadTexture(Renderer *renderer, Texture &tx, Image &img);

	vk::ImageView loadTexture(Renderer *          renderer,
	                          const std::string & filepath,
	                          std::vector<Image> &texture_storage);

	void bindAttributes(Graph *           graph,
	                    Renderer *        renderer,
	                    vk::CommandBuffer cmd);

	template<typename T, typename Buffer>
	static void uploadData(Renderer *renderer, const std::vector<T> &data, Buffer &buffer)
	{
		if (!data.size()) return;
		StagingBuffer stagingBuffer(
		    VmaVulkanAllocator{renderer->ctx.vma_allocator},
		    data.size() * sizeof(T));

		{
			BufferMapper mapper(*renderer->ctx.dev, stagingBuffer);
			std::memcpy(mapper.data, data.data(), buffer.info.size);
		}

		{
			OneShotCommandBuffer cmd{*renderer->ctx.dev,
									 *renderer->ctx.commandPool,
									 renderer->ctx.graphicsQueue};
			renderer->ctx.copyBuffer(cmd.cmd, stagingBuffer.ref, buffer.ref);
		}
	}

	std::vector<vk::ImageView> albedoViews;
	std::vector<vk::ImageView> specularViews;
	std::vector<uint32_t>      images;

	std::vector<uint32_t>  vertexAttributes;

	std::string            name;
	std::string            filepath;
	geometryloader::Scene  objects;
	uint32_t               indexBufferIdx;
	uint32_t               transformationBufferIdx;
	vk::IndexType          indexType{vk::IndexType::eUint32};

	//TODO move all Buffers to BufferNodes to make it more consistent
	Buffer                 indirectBuffer;
	uint32_t               objectCount{1};
	std::vector<uint32_t>  material_to_object_mapping;
	TextureIndices         textureIndices;

	//TODO move all Buffers to BufferNodes to make it more consistent
	Buffer                 txIndicesBuffer;
	std::vector<BufferRef> txIndicesBufferRefs;
};

struct ShaderNode
{
	void readShader(std::string filepath);
	void init(Renderer *renderer);

	uint32_t idx{~0u};

	std::string name;
	std::string byteCodeFileName;

	std::vector<uint32_t> byteCode;
};

enum class BufferType
{
	None,
	Uniform,
	Storage
};

struct BufferNode
{
	void create(Renderer *renderer);
	void createBufferPerSwapchainImage(Renderer *renderer);

	std::string            name;

	//TODO move buffers to the Graph's bufferStore
	std::vector<Buffer>    buffers;
	std::vector<BufferRef> bufferRefs;
	VkBufferUsageFlags     usage;
	size_t                 size;
	bool                   external{false};
	bool                   per_swapchain_image{false};
	bool                   host_visible{false};
};

struct PipelineNode
{
	void init(Graph *graph, Renderer *renderer);
	void execute(Graph *           graph,
	             Renderer *        renderer,
	             uint32_t          i,
	             vk::CommandBuffer cmd,
	             uint32_t          width,
	             uint32_t          height);

	void executeGraphics(Graph *           graph,
	                     Renderer *        renderer,
	                     uint32_t          i,
	                     vk::CommandBuffer cmd);

	void executeCompute(Graph *           graph,
	                    Renderer *        renderer,
	                    uint32_t          i,
	                    vk::CommandBuffer cmd);

	void executeRaytracing(Graph *           graph,
	                       Renderer *        renderer,
	                       uint32_t          i,
	                       vk::CommandBuffer cmd);

	void initAsGraphicsPipeline(Graph *graph, Renderer *renderer);
	void initAsComputePipeline(Graph *graph, Renderer *renderer);
	void initAsRaytracingPipeline(Graph *graph, Renderer *renderer);

	void create(Graph *graph, Renderer *renderer);

	void bindData(Graph *           graph,
	              Renderer *        renderer,
	              AssetNode &       assetNode,
	              uint32_t          i,
	              vk::CommandBuffer cmd);

	void bindDescriptorSets(Graph *            graph,
	                        Renderer *         renderer,
	                        uint32_t           i,
	                        vk::CommandBuffer  cmd);

	void executePreTransitions(Graph *           graph,
	                           Renderer *        renderer,
	                           vk::CommandBuffer cmd,
	                           uint32_t          i);

	Pipeline* getPipeline(Renderer *renderer);

	std::string name;

	uint32_t idx;
	uint32_t renderPassIdx;
	uint32_t maxRecursionDepth;
	uint32_t compute_threads{0};

	std::vector<uint32_t> assets;
	std::vector<uint32_t> pushConstants;
	std::vector<uint32_t> descriptorSets;

	struct ShaderInfo
	{
		uint32_t                idx;
		vk::ShaderStageFlagBits stage;
		std::string             entry;
	};
	std::vector<ShaderInfo> shaders;
	BlendFactors            colorBlendFactors;
	BlendFactors            alphaBlendFactors;
	PipelineType            type{PipelineType::Graphics};

	//TODO move buffer to BufferNode to make it more consistent
	Buffer shaderBindingTable;
	size_t raygenShaderOffset{0};
	size_t missShaderOffset{0};
	size_t hitShaderOffset{0};

	vk::PolygonMode polygonMode;

	float lineWidth{1};
};

struct RenderPassNode
{
	RenderPassNode(std::string name, uint32_t width, uint32_t height);

	void init(Graph *graph, Renderer *renderer);

	void preTransitions(Graph *graph, Renderer *renderer, uint32_t i);
	void postTransitions(Graph *graph, Renderer *renderer, uint32_t i);

	void fillCommandBuffer(Graph *graph, Renderer *renderer, uint32_t i);
	vk::CommandBuffer beginSubCommandBuffer(Graph *   graph,
	                                        Renderer *renderer,
	                                        uint32_t  i);

	void defaultDraw(Graph *graph, Renderer *renderer, uint32_t i);

	void buildDependencyList(
	    Graph *                                graph,
	    const hashmap<uint32_t, uint32_t, 16> &renderPassOutputImages);

	std::string           name;
	std::vector<uint32_t> outputs;
	bool                  depth{false};
	uint32_t              depthImageIdx{~0u};
	std::vector<uint32_t> pipelines;
	Array<uint32_t>       dependencies;

	struct TransitionInfo
	{
		uint32_t imageIdx;
		uint32_t transitionChainLinkIdx;
	};

	// Array<TransitionInfo> pre_transitions;
	Array<TransitionInfo> post_transitions;

	std::function<void(Graph *graph, Renderer *renderer, uint32_t i)>
	    customDraw;

	uint32_t width;
	uint32_t height;
	bool enabled{true};

	ClearValues clearSettings;
};

struct Graph
{
	Graph();
	void configureRenderer(Renderer *renderer);
	void fillCommandBuffers(Renderer *renderer);
	void createRenderQueue(RenderQueueElement &queue, std::string entry);

	void buildDependencyList();

	VertexAttributeNode &      getVertexAttributeNode(std::string name);
	AssetNode &                getAssetNode(std::string name);
	RenderPassNode &           getRenderPassNode(std::string name);
	BufferNode &               getBufferNode(std::string name);
	ShaderNode &               getShaderNode(std::string name);
	ImageNode &                getImageNode(std::string name);
	PipelineNode &             getPipelineNode(std::string name);
	DescriptorSetNode &        getDescriptorSetNode(std::string name);
	AccelerationStructureNode &getAccelerationStructureNode(std::string name);

	hashmap<std::string, uint32_t> vertexAttributeNodeMap;
	hashmap<std::string, uint32_t> assetNodeMap;
	hashmap<std::string, uint32_t> renderPassNodeMap;
	hashmap<std::string, uint32_t> bufferNodeMap;
	hashmap<std::string, uint32_t> shaderNodeMap;
	hashmap<std::string, uint32_t> imageNodeMap;
	hashmap<std::string, uint32_t> pipelineNodeMap;
	hashmap<std::string, uint32_t> descriptorSetNodeMap;
	hashmap<std::string, uint32_t> accelerationStructureNodeMap;

	Array<VertexAttributeNode>       vertexAttributeNodes;
	Array<AssetNode>                 assetNodes;
	Array<RenderPassNode>            renderPassNodes;
	Array<BufferNode>                bufferNodes;
	Array<ShaderNode>                shaderNodes;
	Array<ImageNode>                 imageNodes;
	Array<PipelineNode>              pipelineNodes;
	Array<DescriptorSetNode>         descriptorSetNodes;
	Array<AccelerationStructureNode> accelerationStructureNodes;

	Array<RenderQueueElement> queues;

	//TODO move this alongside bufferStore to its own resource
	//structure and store it in the renderer. Eventually the plan
	//should be that the rendergraph doesn't own any resources at all.
	std::vector<Image>  imageStore;

	//TODO use this for buffers instead of storing them locally
	//similar to imageStore
	std::vector<Buffer> bufferStore;

};
}
