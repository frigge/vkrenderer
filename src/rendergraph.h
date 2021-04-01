#pragma once

#include "buffer.h"
#include "image.h"
#include "accelerationstructure.h"
#include "texture.h"
#include "assimploader.h"
#include "renderer.h"
#include "hashmap.h"
#include "ordered_hashmap.h"
#include "list.h"
#include "stack.h"

//TODO: move resources entirely to the renderer to make the whole
//rendergraph a lightweight representation of a potential rendering
//system and have the constructed renderer including all of its
//resources be entirely separate. This would hopefully simplify
//creating and recreating rendergraphs on the fly

namespace RenderGraph
{
uint32_t get_node_idx(const hashmap<String, uint32_t> &map,
                      const char *                     map_name,
                      StringView                       key,
                      StringView                       error_message);

struct Graph;
bool enable_renderpass(Graph &     graph,
                       Renderer &  renderer,
                       const char *name,
                       bool        enable);

void uploadTexture(Renderer *renderer,
                   Texture & tx,
                   Image &   img,
                   bool      compute_mipmaps = true);
void create_layout_transitions(Graph &graph, RenderQueueElement &e);

struct Node
{
	String name;
};

struct AccelerationStructureNode : Node
{
	void init(Graph *graph, Renderer *renderer);

	void createBottomLevel(Graph *graph, Renderer *renderer);
	void createTopLevel(Graph *graph, Renderer *renderer);
	void buildAccelerationStructure(vk::CommandBuffer cmd,
	                                Graph *           graph,
	                                Renderer *        renderer,
	                                bool              update,
	                                bool              tl_only = false);

	AccelerationStructure        topLevel;
	Array<AccelerationStructure> bottomLevels;

	// TODO move all buffers to BufferNodes to make it more consistent
	Buffer   scratchBuffer;
	uint32_t instanceDataIdx = ~0u;
	uint32_t transformationsIdx = ~0u;

	Array<vk::GeometryNV> geometry;

	std::vector<vk::AccelerationStructureNV> topLevelRefs;

	uint32_t asset{~0u};
};

enum class PipelineType
{
	Graphics,
	Compute,
	Raytracing,
	None
};

struct DescriptorSetNode : Node
{
	struct Descriptor
	{
		uint32_t             idx;
		uint32_t             binding;
		vk::DescriptorType   type;
		vk::ShaderStageFlags shaderStages;
	};

	struct ImageViewMeta
	{
		uint32_t imageIdx;
		uint32_t baseMipLevel;
		uint32_t mipLevelCount;
	};

	void init(Graph *graph, Renderer *renderer);
	void create(Renderer *renderer);

	void bind(vk::CommandBuffer cmd,
	          Graph *           graph,
	          Renderer *        renderer,
	          Pipeline *        pipeline,
	          uint32_t          setIdx,
	          uint32_t          i);

	uint32_t                   idx{~0u};
	std::vector<Descriptor>    descriptors;
	Array<ImageViewMeta>       imageViewMeta;
	Array<vk::UniqueImageView> uniqueViews;
};

struct VertexAttributeNode : Node
{
	uint32_t                size{0};
	std::vector<vk::Format> formats;
	uint32_t                bufferIdx;
};

struct SamplerNode : Node
{
};

struct ImageNode : Node
{
	void create(Graph *graph, Renderer *renderer, bool setLayout = true);
	void createImagePerSwapchain(Graph *graph, Renderer *renderer);

	uint32_t        width{0};
	uint32_t        height{0};
	uint32_t        depth{1};
	uint32_t        levels{1};
	uint32_t        array_size{1};
	uint32_t        renderPassIdx{~0u}; //in case it is used as an output
	vk::Format      format;
	vk::ImageLayout initialLayout{vk::ImageLayout::eUndefined};
	VkFlags         usage;
	Array<uint32_t> idx;

	enum InheritResolution
	{
		NONE = 0,
		SWAPCHAIN,
		RENDERPASS
	};


	InheritResolution inherit_swapchain_resolution{NONE};
	bool              per_swapchain_image{false};
	bool              cuda_visible{false};
};

struct RenderPassNode;

struct AssetNode : Node
{
	void        createGeometryBuffers(Graph *graph, Renderer *renderer);
	static void uploadTexture(Renderer *renderer, Texture &tx, Image &img);

	void bindAttributes(Graph *           graph,
	                    Renderer *        renderer,
	                    uint32_t          i,
	                    vk::CommandBuffer cmd);

	template<typename T, typename Buffer>
	static void uploadData(Renderer *      renderer,
	                       const Array<T> &data,
	                       Buffer &        buffer)
	{
		if (!data.size()) return;
		StagingBuffer stagingBuffer(
		    VmaBufferAllocation{renderer->ctx.vma_allocator},
		    data.size() * sizeof(T));

		{
			BufferMapper mapper(stagingBuffer);
			std::memcpy(mapper.data, data.begin(), buffer.info.size);
		}

		{
			OneShotCommandBuffer cmd{renderer->ctx.dev,
			                         renderer->ctx.commandPool,
			                         renderer->ctx.graphicsQueue};
			copyBuffer(cmd.cmd, stagingBuffer.ref, buffer.ref);
		}
	}

	std::vector<uint32_t> vertexAttributes;

	geometryloader::Scene objects;
	uint32_t              indexBufferIdx;
	uint32_t              transformationBufferIdx;
	vk::IndexType         indexType{vk::IndexType::eUint32};

	// TODO move all Buffers to BufferNodes to make it more consistent
	uint32_t indirectBufferIdx;
	uint32_t objectCount{1};
};

struct ShaderNode : Node
{
	void init(Renderer *renderer);

	uint32_t idx{~0u};

	String byteCodeFileName;
};

enum class BufferType
{
	None,
	Uniform,
	Storage
};

struct BufferNode : Node
{
	void create(Graph *graph, Renderer *renderer);
	void createBufferPerSwapchainImage(Renderer *renderer);
	void recreate(Graph &graph, Renderer &renderer);

	// TODO move buffers to the Graph's bufferStore
	Array<Buffer>      buffers;
	Array<BufferRef>   bufferRefs;
	VkBufferUsageFlags usage;
	size_t             size;
	bool               external{false};
	bool               per_swapchain_image{false};
	bool               host_visible{false};
	bool               cuda_visible{false};
};

struct PipelineNode : Node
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
	bool initAsRaytracingPipeline(Graph *graph, Renderer *renderer);

	void create(Graph *graph, Renderer *renderer);

	void bindData(Graph *           graph,
	              Renderer *        renderer,
	              AssetNode &       assetNode,
	              uint32_t          i,
	              vk::CommandBuffer cmd);

	void bindDescriptorSets(Graph *           graph,
	                        Renderer *        renderer,
	                        uint32_t          i,
	                        vk::CommandBuffer cmd);

	void executePreTransitions(Graph *           graph,
	                           Renderer *        renderer,
	                           vk::CommandBuffer cmd,
	                           uint32_t          i);

	Pipeline *getPipeline(Renderer *renderer);

	uint32_t idx{~0u};
	uint32_t renderPassIdx{~0u};
	uint32_t maxRecursionDepth;
	uint32_t compute_threads{0};

	struct PushConstantDesc {
		uint32_t             size;
		vk::ShaderStageFlags shaderStages;
	};

	std::vector<uint32_t>         assets;
	std::vector<PushConstantDesc> pushConstants;
	std::vector<uint32_t>         descriptorSets;

	struct ShaderInfo
	{
		uint32_t                          idx;
		vk::ShaderStageFlagBits           stage;
		String                            entry;
		vk::SpecializationInfo            specializationInfo;
		Array<vk::SpecializationMapEntry> specializationMap;
	};
	Array<ShaderInfo> shaders;
	BlendFactors      colorBlendFactors;
	BlendFactors      alphaBlendFactors;
	PipelineType      type{PipelineType::Graphics};

	// TODO move buffer to BufferNode to make it more consistent
	Buffer shaderBindingTable;
	size_t raygenShaderOffset{0};
	size_t missShaderOffset{0};
	size_t hitShaderOffset{0};

	vk::PolygonMode polygonMode;

	float lineWidth{1};
	bool  enabled{true};
};

struct RenderPassNode : Node
{
	RenderPassNode();

	void init(Graph *graph, Renderer *renderer);

	void preTransitions(Graph *graph, Renderer *renderer, uint32_t i);
	void postTransitions(Graph *graph, Renderer *renderer, uint32_t i);

	void fillCommandBuffer(Graph *graph, Renderer *renderer, uint32_t i);

	void enable(Graph &graph, Renderer &renderer, bool enable);

	void defaultDraw(Graph *graph, Renderer *renderer, uint32_t i);

	void buildDependencyList(
	    Graph *                                graph,
	    const hashmap<uint32_t, uint32_t, 16> &renderPassOutputImages);

	std::vector<uint32_t> outputs;
	bool                  depth{false};
	uint32_t              depthImageIdx{~0u};
	std::vector<uint32_t> pipelines;
	Array<uint32_t>       dependencies;

	struct TransitionInfo
	{
		ImageTransition transition;
		uint32_t        imageIdx;
	};

	// TODO should it contain info about the state ? maybe move this to the
	// render queue ?!
	Array<TransitionInfo>      pre_transitions;
	Array<TransitionInfo>      post_transitions;
	Array<vk::UniqueImageView> uniqueViews;

	bool customDraw = false;

	uint32_t width{~0u};
	uint32_t height{~0u};
	bool     inherit_swapchain_resolution{true};
	bool     enabled{true};

	ClearValues clearSettings;
};

struct ImageUsage
{
	uint32_t        renderPassNodeIdx;
	uint32_t        pipelineNodeIdx;
	vk::ImageLayout neededLayout;
};

struct BufferUsage
{
	uint32_t           renderPassNodeIdx;
	uint32_t           pipelineNodeIdx;
	uint32_t           descriptorSetNodeIdx;
	vk::DescriptorType usage;
};

struct Graph
{
	Graph();
	void configureRenderer(Renderer *renderer);
	void fillCommandBuffers(Renderer *renderer);
	uint32_t createRenderQueue(const String &lastRenderPass);

	void buildDependencyList();

	VertexAttributeNode &      getVertexAttributeNode(const String &name);
	AssetNode &                getAssetNode(const String &name);
	RenderPassNode &           getRenderPassNode(const String &name);
	BufferNode &               getBufferNode(const String &name);
	ShaderNode &               getShaderNode(const String &name);
	ImageNode &                getImageNode(const String &name);
	PipelineNode &             getPipelineNode(const String &name);
	DescriptorSetNode &        getDescriptorSetNode(const String &name);
	AccelerationStructureNode &getAccelerationStructureNode(const String &name);

	//TODO replace hashmaps and Arrays with ordered_hashmap, which
	//combines both
	hashmap<String, uint32_t> assetNodeMap;
	hashmap<String, uint32_t> renderPassNodeMap;
	hashmap<String, uint32_t> bufferNodeMap;
	hashmap<String, uint32_t> shaderNodeMap;
	hashmap<String, uint32_t> imageNodeMap;
	hashmap<String, uint32_t> pipelineNodeMap;
	hashmap<String, uint32_t> descriptorSetNodeMap;
	hashmap<String, uint32_t> accelerationStructureNodeMap;

	ordered_hashmap<String, VertexAttributeNode> vertexAttributeNodes;

	Array<AssetNode>                 assetNodes;
	Array<RenderPassNode>            renderPassNodes;
	Array<BufferNode>                bufferNodes;
	Array<ShaderNode>                shaderNodes;
	Array<ImageNode>                 imageNodes;
	Array<PipelineNode>              pipelineNodes;
	Array<DescriptorSetNode>         descriptorSetNodes;
	Array<AccelerationStructureNode> accelerationStructureNodes;

	Array<RenderQueueElement> queues;

	Array<Array<ImageUsage>>  imageUsages;
	Array<Array<BufferUsage>> bufferUsages;

	// TODO move this alongside bufferStore to its own resource
	// structure and store it in the renderer. Eventually the plan
	// should be that the rendergraph doesn't own any resources at all.
	Array<Image> imageStore;

	// TODO use this for buffers instead of storing them locally
	// similar to imageStore
	Array<Buffer> bufferStore;
};
}  // namespace RenderGraph
