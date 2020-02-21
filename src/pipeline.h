#pragma once

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <Windows.h>
#endif

#include "vulkan_include.h"
#include <unordered_map>
#include "context.h"

struct VertexAttributes
{
	std::vector<vk::VertexInputBindingDescription>   bindingDescriptions;
	std::vector<vk::VertexInputAttributeDescription> attributeDescriptions;
};

struct BlendFactors
{
	vk::BlendFactor src{vk::BlendFactor::eSrcAlpha};
	vk::BlendFactor dst{vk::BlendFactor::eOneMinusSrcAlpha};
};

struct Descriptor
{
	vk::DescriptorType   type;
	vk::ShaderStageFlags shaderStages;

	uint32_t binding;
	uint32_t first;
	uint32_t count;
};

struct DescriptorSet
{
	DescriptorSet(Device &device);

	void setupDescriptorWrites(
	    Device &                               device,
	    std::vector<vk::WriteDescriptorSet> &  descriptorWrites,
	    std::vector<vk::DescriptorBufferInfo> &bufferInfos,
	    std::vector<vk::DescriptorImageInfo> & imageInfos,
	    std::vector<vk::WriteDescriptorSetAccelerationStructureNV> &accelInfos);

	void addUniformBufferBinding(Device &                      device,
	                             const std::vector<BufferRef> &buffers,
	                             vk::ShaderStageFlags          shaderStages);
	void addTextureBinding(Device &                   device,
	                       std::vector<vk::ImageView> images,
	                       vk::ShaderStageFlags       shaderStages);

	void addStorageBufferBinding(Device &                      device,
	                             const std::vector<BufferRef> &buffers,
	                             vk::ShaderStageFlags          shaderStages);
	void addStorageImageBinding(Device &                   device,
	                            std::vector<vk::ImageView> images,
	                            vk::ShaderStageFlags       shaderStages);
	void addAccelerationStructureBinding(
	    Device &                                        device,
	    const std::vector<vk::AccelerationStructureNV> &accelStructs,
	    vk::ShaderStageFlags                            shaderStages);

	void setupDescriptorSetLayout(Device &device);
	void setupDescriptorSets(Device &device);
	void init(Device &device);

	std::vector<vk::UniqueSampler>           inputSamplers;
	std::vector<vk::ImageView>               inputImages;
	std::vector<BufferRef>                   bufferRefs;
	std::vector<vk::AccelerationStructureNV> accelerationStructures;

	vk::UniqueDescriptorSetLayout  descriptorSetLayout;
	std::vector<vk::DescriptorSet> descriptorSets;

	std::vector<Descriptor> descriptors;
};

struct ShaderModule
{
	void create(vk::Device device);

	std::vector<uint32_t>  byteCode;
	vk::UniqueShaderModule module;
};

struct Pipeline
{
	Pipeline(vk::Device device, vk::PipelineBindPoint bp);
	Pipeline(const Pipeline &other) = delete;
	Pipeline(Pipeline &&other);

	~Pipeline();

	struct ShaderInfo
	{
		vk::ShaderModule        module;
		vk::ShaderStageFlagBits stages;
		std::string             entry;
	};

	Pipeline& operator=(Pipeline &&other);
	Pipeline& operator=(const Pipeline &other) = delete;
	void bind(vk::CommandBuffer cmd);

	void init(Device &                             device,
	          std::vector<vk::DescriptorSetLayout> descriptorSetLayouts);

	void createPipelineLayout(vk::Device                   device,
	                          vk::PipelineLayoutCreateInfo createInfo);

	void addShader(ShaderInfo info);

	void addConstant(uint32_t size);

	vk::Device                                     device;
	vk::UniquePipelineLayout                       pipelineLayout;
	vk::Pipeline                                   pipeline;
	vk::PipelineBindPoint                          bindPoint;
	std::vector<ShaderInfo>                        shaders;
	std::vector<vk::PushConstantRange>             pushConstants;
	std::vector<vk::PipelineShaderStageCreateInfo> shaderStages;
};

struct ComputePipeline : Pipeline
{
	using Pipeline::Pipeline;
	ComputePipeline(vk::Device device) :
	    Pipeline(device, vk::PipelineBindPoint::eCompute)
	{
	}

	void init(Device &                              device,
	          std::vector<vk::DescriptorSetLayout> descriptorSetLayouts);
};

struct VkGeometryInstanceNV
{
	glm::mat3x4 transform;
	uint32_t    instanceId : 24;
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

	void init(Device &                             device,
	          std::vector<vk::DescriptorSetLayout> descriptorSetLayouts);

	uint32_t maxRecursionDepth{0};

	std::vector<vk::RayTracingShaderGroupCreateInfoNV> shaderGroups;
};

struct GraphicsPipeline : Pipeline
{
	GraphicsPipeline(vk::Device device) :
	    Pipeline(device, vk::PipelineBindPoint::eGraphics)
	{
	}

	using Pipeline::Pipeline;

	void init(Device &                             device,
	          vk::RenderPass                       renderPass,
	          std::vector<vk::DescriptorSetLayout> descriptorSetLayouts,
	          int                                  colorAttachmentCnt,
	          uint32_t                             width,
	          uint32_t                             height,
	          bool                                 depth);

	void initInputAssembly();
	void initViewport(uint32_t width, uint32_t height);
	void initRasterizer();
	void initMultisampling();
	void initDepthTest(bool depth);
	void initColorBlendAttachment(int ColorAttachmentCnt);
	void initDynamicState();

	std::vector<char> readShader(std::string filepath) const;

	void createGraphicsPipeline(vk::Device         device,
	                            vk::RenderPass     renderPass);

	void addVertexBinding(size_t stride);
	void addVertexAttribute(uint32_t binding, vk::Format format, size_t offset);

	void bind(vk::CommandBuffer cmd, uint32_t width, uint32_t height);

	//data member
	vk::PipelineVertexInputStateCreateInfo             vertexInputInfo;
	VertexAttributes                                   vertexAttributes;
	vk::PipelineInputAssemblyStateCreateInfo           inputAssembly;
	vk::PipelineViewportStateCreateInfo                viewportState;
	vk::PipelineRasterizationStateCreateInfo           rasterizer;
	vk::PipelineMultisampleStateCreateInfo             multisampling;
	vk::PipelineDepthStencilStateCreateInfo            depthTest;
	vk::PipelineColorBlendStateCreateInfo              colorBlending;
	std::vector<vk::PipelineColorBlendAttachmentState> colorBlendAttachments;
	vk::PipelineDynamicStateCreateInfo                 dynamicStateInfo;
	vk::Viewport                                       viewport;
	vk::Rect2D                                         scissor;
	std::array<vk::DynamicState, 2>                    dynamicState;

	BlendFactors colorBlendFactors;
	BlendFactors alphaBlendFactors;
};
