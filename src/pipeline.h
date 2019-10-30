#pragma once

#include <vulkan/vulkan.hpp>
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

struct DescriptorType
{
	DescriptorType(vk::DescriptorType type) : type(type) {}
	vk::DescriptorType  type;
	std::vector<size_t> bindingArraySizes;

	vk::ShaderStageFlagBits shaderStages;

	uint32_t binding;
	uint32_t first;
	uint32_t cnt;
};

struct Descriptor
{
	vk::DescriptorType  type;
	vk::ShaderStageFlagBits shaderStages;

	uint32_t binding;
	uint32_t first;
	uint32_t cnt;
};

struct DescriptorSet
{
	DescriptorSet(Device &device);

	void addToLayout(const DescriptorType &                       descriptor,
	                 uint32_t &                                   bindingOffset,
	                 std::vector<vk::DescriptorSetLayoutBinding> &bindings);

	void addUniformBufferBinding(Device &                      device,
	                             const std::vector<BufferRef> &buffers);
	void addTextureBinding(Device &device, std::vector<vk::ImageView> images);

	void addStorageBufferBinding(Device &                      device,
	                             const std::vector<BufferRef> &buffers);
	void addAccelerationStructureBinding(
	    Device &                                        device,
	    const std::vector<vk::AccelerationStructureNV> &accelStructs);

	void setupCombinedImageSamplerDescriptors(
	    Device &                              device,
	    std::vector<vk::WriteDescriptorSet> & descriptorWrites,
	    std::vector<vk::DescriptorImageInfo> &imageInfos,
	    uint32_t &                            descriptorWriteOffset,
	    uint32_t                              bindingOffset);

	void setupBufferDescriptors(
	    Device &                               device,
	    std::vector<vk::WriteDescriptorSet> &  descriptorWrites,
	    std::vector<vk::DescriptorBufferInfo> &bufferInfos,
	    std::vector<BufferRef> &               buffers,
	    std::vector<size_t> &                  bindings,
	    uint32_t &                             descriptorWriteOffset,
	    uint32_t                               bindingOffset,
	    vk::DescriptorType                     type);

	void setupAccelerationStructureDescriptors(
	    Device &                             device,
	    std::vector<vk::WriteDescriptorSet> &descriptorWrites,
	    std::vector<vk::WriteDescriptorSetAccelerationStructureNV> &accelInfos,
	    std::vector<vk::AccelerationStructureNV> &accelerationStructures,
	    std::vector<size_t> &                     bindings,
	    uint32_t &                                descriptorWriteOffset,
	    uint32_t                                  bindingOffset);

	void setupDescriptorSetLayout(Device &device);
	void setupDescriptorSets(Device &device);
	void init(Device &device);

	std::vector<vk::UniqueSampler>           inputSamplers;
	std::vector<vk::ImageView>               inputImages;
	std::vector<BufferRef>                   uboBuffers;
	std::vector<vk::AccelerationStructureNV> accelerationStructures;
	std::vector<BufferRef>                   storageBuffers;

	vk::UniqueDescriptorSetLayout  descriptorSetLayout;
	std::vector<vk::DescriptorSet> descriptorSets;

	//array sizes
	std::vector<size_t> uboBindings;
	/* std::vector<size_t> inputImageBindings; */
	std::vector<size_t> accelerationStructureBindings;
	std::vector<size_t> storageBufferBindings;

	DescriptorType combinedImageSamplerDescriptor{
	    vk::DescriptorType::eCombinedImageSampler};
	DescriptorType uboDescriptor{vk::DescriptorType::eUniformBuffer};
	DescriptorType storageBufferDescriptor{vk::DescriptorType::eStorageBuffer};
	DescriptorType accelerationStructureDescriptor{
	    vk::DescriptorType::eAccelerationStructureNV};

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
	Pipeline(vk::Device device);
	Pipeline(const Pipeline &other) = delete;
	Pipeline(Pipeline &&other);

	~Pipeline();

	struct ShaderInfo
	{
		vk::ShaderModule        module;
		vk::ShaderStageFlagBits stages;
		std::string             entry;
	};

	void init(Device &device, std::vector<vk::DescriptorSetLayout> descriptorSetLayouts);

	void createPipelineLayout(vk::Device                   device,
	                          vk::PipelineLayoutCreateInfo createInfo);

	void addShader(ShaderInfo info);

	void addConstant(uint32_t size);

	vk::Device                                     device;
	vk::UniquePipelineLayout                       pipelineLayout;
	vk::Pipeline                                   pipeline;
	std::vector<ShaderInfo>                        shaders;
	std::vector<vk::PushConstantRange>             pushConstants;
	std::vector<vk::PipelineShaderStageCreateInfo> shaderStages;
};

struct ComputePipeline : Pipeline
{
	using Pipeline::Pipeline;
	ComputePipeline(vk::Device device) : Pipeline(device) {}

	void init(Device &                              device,
	          std::vector<vk::DescriptorSetLayout> descriptorSetLayouts);
	void bind(vk::CommandBuffer cmd);
};

struct VkGeometryInstanceNV
{
	float    transform[12];
	uint32_t instanceCustomIndex : 24;
	uint32_t mask : 8;
	uint32_t instanceOffset : 24;
	uint32_t flags : 8;
	uint64_t accelerationStructureHandle;
};

struct RaytracingPipeline : Pipeline
{
	using Pipeline::Pipeline;
	RaytracingPipeline(vk::Device device) : Pipeline(device) {}

	void init(Device &                             device,
	          std::vector<vk::DescriptorSetLayout> descriptorSetLayouts);
	void bind(vk::CommandBuffer cmd);

	uint32_t maxRecursionDepth{0};

	std::vector<vk::RayTracingShaderGroupCreateInfoNV> shaderGroups;
};

struct GraphicsPipeline : Pipeline
{
	GraphicsPipeline(vk::Device device) : Pipeline(device) {}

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
