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

struct DescriptorSet
{
	DescriptorSet(Device &device);

	void addUniformBufferBinding(Device &                      device,
	                             const std::vector<BufferRef> &buffers);
	void addTextureBinding(Device &device, std::vector<vk::ImageView> images);

	void setupDescriptorSetLayout(Device &device);
	void setupDescriptorSets(Device &device);
	void init(Device &device);

	std::vector<vk::UniqueSampler> inputSamplers;
	std::vector<vk::ImageView>     inputImages;
	std::vector<BufferRef>         uboBuffers;

	vk::UniqueDescriptorSetLayout  descriptorSetLayout;
	std::vector<vk::DescriptorSet> descriptorSets;
	std::vector<size_t>            uboBindings;
	std::vector<size_t>            inputImageBindings;
};

struct GraphicsPipeline
{
	struct ShaderInfo
	{
		std::vector<uint32_t>  byteCode;
		vk::UniqueShaderModule module;
	};

	GraphicsPipeline() = default;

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

	void createShaderModule(vk::Device device, ShaderInfo &shaderCode);

	void createPipelineLayout(vk::Device                   device,
	                          vk::PipelineLayoutCreateInfo createInfo);

	std::vector<char> readShader(std::string filepath) const;

	void createGraphicsPipeline(vk::Device         device,
	                            vk::RenderPass     renderPass);

	void bind(vk::CommandBuffer cmd, uint32_t width, uint32_t height);

	void addVertexBinding(size_t stride);
	void addVertexAttribute(uint32_t binding, vk::Format format, size_t offset);

	void addConstant(uint32_t size);

	void addShader(vk::ShaderStageFlagBits stages,
	               std::vector<uint32_t>   byteCode);

	//data member
	vk::UniquePipeline                                 pipeline;
	vk::UniquePipelineLayout                           pipelineLayout;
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
	std::vector<vk::PushConstantRange>                 pushConstants;

	std::unordered_map<vk::ShaderStageFlagBits, ShaderInfo> shaders;

	BlendFactors colorBlendFactors;
	BlendFactors alphaBlendFactors;
};
