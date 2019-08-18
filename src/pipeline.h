#pragma once

#include <vulkan/vulkan.hpp>
#include <unordered_map>

struct VertexAttributes
{
	std::vector<vk::VertexInputBindingDescription>   bindingDescriptions;
	std::vector<vk::VertexInputAttributeDescription> attributeDescriptions;
	std::vector<vk::DeviceSize>                      offsets;
};

struct GraphicsPipeline
{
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

	struct ShaderInfo
	{
		std::vector<uint32_t>  byteCode;
		vk::UniqueShaderModule module;
	};

	void addVertexAttribute(size_t size, vk::Format format);

	std::unordered_map<vk::ShaderStageFlagBits, ShaderInfo> shaders;

	GraphicsPipeline() = default;

	void init(vk::SurfaceCapabilitiesKHR capabilities,
	          int                        colorAttachmentCnt,
	          bool                       depth);
	void initInputAssembly();
	void initViewport(uint32_t width, uint32_t height);
	void initRasterizer();
	void initMultisampling();
	void initDepthTest(bool depth);
	void initColorBlendAttachment(int ColorAttachmentCnt);
	void initDynamicState();
	void addShader(vk::ShaderStageFlagBits stages,
	               std::vector<uint32_t>   byteCode);
	void createShaderModule(vk::Device device, ShaderInfo &shaderCode);

	void createPipelineLayout(vk::Device                   device,
	                          vk::PipelineLayoutCreateInfo createInfo);

	std::vector<char> readShader(std::string filepath) const;

	void createGraphicsPipeline(vk::Device         device,
	                            vk::RenderPass     renderPass,
	                            vk::PipelineLayout pipelineLayout);
};
