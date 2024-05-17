#pragma once

#include "accelerationstructure.h"
#include "assimploader.h"
#include "buffer.h"
#include "hashmap.h"
#include "image.h"
#include "list.h"
#include "ordered_hashmap.h"
#include "renderer.h"
#include "texture.h"
#include "vulkan_include.h"

#include "parser_base.h"

// TODO: move resources entirely to the renderer to make the whole
// rendergraph a lightweight representation of a potential rendering
// system and have the constructed renderer including all of its
// resources be entirely separate. This would hopefully simplify
// creating and recreating rendergraphs on the fly

namespace RenderGraph
{
uint32_t get_node_idx(const hashmap<String, uint32_t> &map,
                      const char                      *map_name,
                      StringView                       key,
                      StringView                       error_message);

struct Graph;
bool enable_renderpass(Graph      &graph,
                       Renderer   &renderer,
                       const char *name,
                       bool        enable);

void uploadTexture(Renderer *renderer,
                   Texture  &tx,
                   Image    &img,
                   bool      compute_mipmaps = true);

void downloadTexture(Renderer *renderer, Texture &tx, Image &img);

void create_layout_transitions(Graph &graph, RenderQueueElement &e);

struct Node
{
	String    name;
	Renderer *renderer = nullptr;
	Graph    *graph = nullptr;
};

struct AccelerationStructureNode : Node
{
	void init();

	void createBottomLevel(Graph *graph, Renderer *renderer);
	void createTopLevel(Graph *graph, Renderer *renderer);
	void buildAccelerationStructure(vk::CommandBuffer cmd,
	                                Graph            *graph,
	                                Renderer         *renderer,
	                                bool              update,
	                                bool              tl_only = false);

	void updateTransformations(uint32_t objIdx = ~0u);

	AccelerationStructure        topLevel;
	Array<AccelerationStructure> bottomLevels;

	// TODO move all buffers to BufferNodes to make it more consistent
	Buffer   scratchBuffer;
	Buffer   stagingBuffer;

	uint32_t instanceDataIdx    = ~0u;
	uint32_t transformationsIdx = ~0u;

	Array<vk::GeometryNV> geometry;

	Array<vk::AccelerationStructureNV> topLevelRefs;

	uint32_t asset{~0u};
};

enum class PipelineType
{
	Graphics,
	Compute,
	Raytracing,
	None
};

struct ImageNode;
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
		uint32_t layerRangeStart;
		uint32_t layerRangeEnd;
	};

	void init();
	void create();
	void update();

	void bind(vk::CommandBuffer cmd,
	          Graph            *graph,
	          Renderer         *renderer,
	          Pipeline         *pipeline,
	          uint32_t          setIdx);

	void update(RenderGraph::Graph *graph, Renderer *renderer);
    ImageNode& getImageNode(uint32_t descIdx);

	vk::Filter                 samplerFilter{vk::Filter::eLinear};
	uint32_t                   idx{~0u};
	uint32_t                   usage_cnt{0};
	Array<Descriptor>          descriptors;
	Array<ImageViewMeta>       imageViewMeta;
};

struct VertexAttributeNode : Node
{
	Array<vk::Format> formats;
	uint32_t          bufferIdx;
};

struct SamplerNode : Node
{
};

struct ImageNode : Node
{
	void create(Graph *graph, Renderer *renderer, bool setLayout = true);

	void createArrayElement(Graph                  *graph,
	                        Renderer               *renderer,
	                        uint32_t                width,
	                        uint32_t                height,
	                        uint32_t                depth,
	                        uint32_t                i,
	                        vk::ImageAspectFlagBits imageAspect,
	                        bool                    setLayout,
	                        bool                    depthImage);
	void createImagePerSwapchain(Graph *graph, Renderer *renderer);

	Image       &getImage(uint32_t array_idx = 0);
	const Image &getImage(uint32_t array_idx = 0) const;

	uint32_t        width{0};
	uint32_t        height{0};
	uint32_t        depth{1};
	uint32_t        levels{1};
	uint32_t        array_size{1};
	uint32_t        layers{1};
	uint32_t        renderPassIdx{~0u};  // in case it is used as an output
	vk::Format      format;
	vk::ImageLayout initialLayout{vk::ImageLayout::eUndefined};
	VkFlags         usage;
	bool            cuda_visible{false};
	uint32_t        idx{~0u};

	enum InheritResolution
	{
		NONE = 0,
		SWAPCHAIN,
		RENDERPASS
	};

	InheritResolution inherit_swapchain_resolution{NONE};
	bool              per_swapchain_image{false};
	bool              cube{false};

	uint32_t swapchain_idx = ~0u;
};

struct RenderPassNode;

struct AssetNode : Node
{
	void        createGeometryBuffers(Graph *graph, Renderer *renderer);
	static void uploadTexture(Renderer *renderer, Texture &tx, Image &img);

	void bindAttributes(Graph            *graph,
	                    Renderer         *renderer,
	                    vk::CommandBuffer cmd);

	template<typename T, typename Buffer>
	static void uploadData(Renderer *   renderer,
	                       ArrayView<T> data,
	                       Buffer &     buffer,
		                   size_t       offset = 0)
	{
		if (!data.size()) return;
		size_t size = data.size() * sizeof(T);
		Buffer stagingBuffer(VmaBufferAllocation{renderer->ctx.vma_allocator},
		                     size,
		                     vk::BufferUsageFlagBits::eTransferSrc,
		                     HostVisible::flags);

		{
			BufferMapper mapper(stagingBuffer);
			std::memcpy(mapper.data, data.begin(), size);
		}

		{
			OneShotCommandBuffer cmd{renderer->ctx.dev,
			                         renderer->ctx.commandPool,
			                         renderer->ctx.graphicsQueue};
			cmd.cmd.copyBuffer(stagingBuffer.ref.vkbuffer,
			                   buffer.ref.vkbuffer,
			                   {{0, 0, size}});
		}
	}

	Array<uint32_t> vertexAttributes;

	// TODO this really should vanish from the rendergraph completely.
	// only acceleration structures reference this still. Need to find a way
	// to get rid of that.
	geometryloader::Scene objects;

	size_t vertexCount = 0;
	size_t indexCount = 0;

	vk::IndexType indexType{vk::IndexType::eUint32};
	uint32_t      maxObjectCount{1 << 16};
	uint32_t      vertexOffset{0};
	uint32_t      instanceCount{1};

	uint32_t transformationBufferIdx{~0u};
	uint32_t indexBufferIdx{~0u};
	uint32_t indirectBufferIdx{~0u};
};

struct ShaderNode : Node
{
	void init(Renderer *renderer);

	uint32_t idx{~0u};

	String byteCodeFileName;
};

struct BufferNode : Node
{
	void create(Graph *graph, Renderer *renderer);
	void createBufferPerSwapchainImage(Renderer *renderer);
	void recreate(Graph &graph, Renderer &renderer);

	Buffer &getBuffer(uint32_t i = ~0u);

	// TODO move buffers to the Graph's bufferStore
	Array<Buffer>      buffers;
	Array<BufferRef>   bufferRefs;
	VkBufferUsageFlags usage{0};
	size_t             size{0};
	bool               external{false};
	bool               per_swapchain_image{false};
	bool               host_visible{false};
	bool               cuda_visible{false};
	static size_t      total_size;
};

struct PipelineNode : Node
{
	void init(Graph *graph, Renderer *renderer);

	void initAsGraphicsPipeline(Graph *graph, Renderer *renderer);
	void initAsComputePipeline(Graph *graph, Renderer *renderer);
	bool initAsRaytracingPipeline(Graph *graph, Renderer *renderer);

	void create(Graph *graph, Renderer *renderer);

	void bindDescriptorSets(Graph            *graph,
	                        Renderer         *renderer,
	                        vk::CommandBuffer cmd);

	void executePreTransitions(Graph            *graph,
	                           Renderer         *renderer,
	                           vk::CommandBuffer cmd,
	                           uint32_t          i);

	Pipeline *getPipeline(Renderer *renderer);

	uint32_t idx{~0u};
	uint32_t renderPassIdx{~0u};
	uint32_t maxRecursionDepth;
	uint32_t compute_threads{0};

	struct PushConstantDesc
	{
		uint32_t             size;
		vk::ShaderStageFlags shaderStages;
	};

	Array<uint32_t>         assets;
	Array<PushConstantDesc> pushConstants;
	Array<uint32_t>         descriptorSets;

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

	vk::PrimitiveTopology topology{vk::PrimitiveTopology::eTriangleList};
	vk::PolygonMode       polygonMode{vk::PolygonMode::eFill};
	vk::CullModeFlagBits  cullMode{vk::CullModeFlagBits::eNone};

	float lineWidth{1};
	bool  enabled{true};
};

struct RenderPassNode : Node
{
	RenderPassNode();

	void init(Graph *graph, Renderer *renderer);

	RenderPass *getRenderPass();

	void preTransitions(Graph *graph, Renderer *renderer);
	void postTransitions(Graph *graph, Renderer *renderer);

	void enable(Graph &graph, Renderer &renderer, bool enable);

	void buildDependencyList(
	    Graph                                 *graph,
	    const hashmap<uint32_t, uint32_t, 16> &renderPassOutputImages);

	void addOutput(Graph &graph, uint32_t imageNodeIdx, uint32_t mipLevel);

	Array<uint32_t> outputs;
	Array<uint32_t> outputMipLevels;
	uint32_t        depthImageIdx{~0u};
	Array<uint32_t> pipelines;
	Array<uint32_t> dependencies;

	struct TransitionInfo
	{
		ImageTransition transition;
		uint32_t        imageIdx;
	};

	// TODO should it contain info about the state ? maybe move this to the
	// render queue ?!
	Array<TransitionInfo>      pre_transitions;
	Array<TransitionInfo>      post_transitions;

	uint32_t width{~0u};
	uint32_t height{~0u};
	uint32_t idx{~0u};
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
	Graph(cfg::Parser parser, uint32_t window_count);
	void     configureRenderer(Renderer *renderer);
	uint32_t createRenderQueue(const String &lastRenderPass);

	void buildDependencyList();

	VertexAttributeNode       &getVertexAttributeNode(const String &name);
	AssetNode                 &getAssetNode(const String &name);
	RenderPassNode            &getRenderPassNode(const String &name);
	BufferNode                &getBufferNode(const String &name);
	ShaderNode                &getShaderNode(const String &name);
	ImageNode                 &getImageNode(const String &name);
	PipelineNode              &getPipelineNode(const String &name);
	DescriptorSetNode         &getDescriptorSetNode(const String &name);
	AccelerationStructureNode &getAccelerationStructureNode(const String &name);

	cfg::Parser parser;

	// TODO replace hashmaps and Arrays with ordered_hashmap, which
	// combines both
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
