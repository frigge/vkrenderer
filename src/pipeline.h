#pragma once

#include "vulkan_include.h"
#include <unordered_map>
#include "context.h"

#define MAX_DEV_VIEWPORTS 16u

struct BlendFactors
{
	vk::BlendFactor src{vk::BlendFactor::eSrcAlpha};
	vk::BlendFactor dst{vk::BlendFactor::eOneMinusSrcAlpha};
};

struct ShaderModule
{
	ShaderModule(vk::Device device);
	ShaderModule(const ShaderModule &other) = delete;
	ShaderModule(ShaderModule &&other);

	~ShaderModule();

	ShaderModule &operator=(const ShaderModule &other) = delete;
	ShaderModule &operator=(ShaderModule &&other);

	void create(Array<uint32_t> byteCode);

	vk::Device       device;
	vk::ShaderModule module;
};

struct Pipeline
{
	Pipeline(vk::Device device, vk::PipelineBindPoint bp);
	Pipeline(const Pipeline &other) = delete;
	Pipeline(Pipeline &&other);

	~Pipeline();

	struct ShaderInfo
	{
		vk::ShaderModule                  module;
		vk::ShaderStageFlagBits           stages;
		String                            entry;
		vk::SpecializationInfo            specializationInfo;
		Array<vk::SpecializationMapEntry> specializationMap;
	};

	Pipeline& operator=(Pipeline &&other);
	Pipeline& operator=(const Pipeline &other) = delete;
	void bind(vk::CommandBuffer cmd);

	void init(Device &                       device,
	          Array<vk::DescriptorSetLayout> descriptorSetLayouts);

	void addPushConstant(uint32_t size, vk::ShaderStageFlags shaderStages);

	vk::Device                               device;
	vk::PipelineLayout                       pipelineLayout;
	vk::Pipeline                             pipeline;
	vk::PipelineBindPoint                    bindPoint;
	Array<ShaderInfo>                        shaders;
	Array<vk::PushConstantRange>             pushConstants;
	Array<vk::PipelineShaderStageCreateInfo> shaderStages;
};

struct ComputePipeline : Pipeline
{
	using Pipeline::Pipeline;
	ComputePipeline(vk::Device device) :
	    Pipeline(device, vk::PipelineBindPoint::eCompute)
	{
	}

	void init(Device &                       device,
	          Array<vk::DescriptorSetLayout> descriptorSetLayouts);
};

struct VkGeometryInstanceNV
{
	glm::mat3x4 transform;
	uint32_t    instanceCustomIndex : 24;
	uint32_t    mask : 8;
	uint32_t    hitGroupId : 24;
	uint32_t    flags : 8;
	uint64_t    accelerationStructureHandle;
};

struct RaytracingPipeline : Pipeline
{
	using Pipeline::Pipeline;
	RaytracingPipeline(vk::Device device) :
	    Pipeline(device, vk::PipelineBindPoint::eRayTracingNV)
	{
	}

	void init(Device &                       device,
	          Array<vk::DescriptorSetLayout> descriptorSetLayouts);

	uint32_t maxRecursionDepth{0};

	Array<vk::RayTracingShaderGroupCreateInfoNV> shaderGroups;
};

struct GraphicsPipeline : Pipeline
{
	GraphicsPipeline(vk::Device device) :
	    Pipeline(device, vk::PipelineBindPoint::eGraphics)
	{
	}

	using Pipeline::Pipeline;

	void init(Device &                       device,
	          vk::RenderPass                 renderPass,
	          Array<vk::DescriptorSetLayout> descriptorSetLayouts,
	          uint32_t                       width,
	          uint32_t                       height,
	          bool                           depth);

	void initInputAssembly();
	void initViewport(uint32_t width, uint32_t height);
	void initRasterizer();
	void initMultisampling();
	void initDepthTest(bool depth);
	void initColorBlendAttachment();
	void initDynamicState();

	Array<char> readShader(String filepath) const;

	void createGraphicsPipeline(vk::Device         device,
	                            vk::RenderPass     renderPass);

	void addVertexBinding(uint32_t stride);
	void addVertexAttribute(uint32_t binding, vk::Format format, size_t offset);

	void bind(vk::CommandBuffer cmd, uint32_t width, uint32_t height);

	// data member
	vk::PipelineVertexInputStateCreateInfo     vertexInputInfo;
	Array<vk::VertexInputBindingDescription>   vertexBindingDescriptions;
	Array<vk::VertexInputAttributeDescription> vertexAttributeDescriptions;

	vk::PipelineInputAssemblyStateCreateInfo     inputAssembly;
	vk::PipelineViewportStateCreateInfo          viewportState;
	vk::PipelineRasterizationStateCreateInfo     rasterizer;
	vk::PipelineMultisampleStateCreateInfo       multisampling;
	vk::PipelineDepthStencilStateCreateInfo      depthTest;
	vk::PipelineColorBlendStateCreateInfo        colorBlending;
	Array<vk::PipelineColorBlendAttachmentState> colorBlendAttachments;
	vk::PipelineDynamicStateCreateInfo           dynamicStateInfo;
	vk::Viewport                                 viewports[MAX_DEV_VIEWPORTS];
	vk::Rect2D                                   scissors[MAX_DEV_VIEWPORTS];
	uint32_t                                     viewportCnt = 1;
	uint32_t                                     scissorCnt  = 1;
	Array<vk::DynamicState>                      dynamicState;
};
