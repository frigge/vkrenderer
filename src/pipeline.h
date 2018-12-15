#pragma once

struct VertexAttributes
{
	std::vector<vk::VertexInputBindingDescription>   bindingDescriptions;
	std::vector<vk::VertexInputAttributeDescription> attributeDescriptions;
	std::vector<vk::DeviceSize>                      offsets;
};

struct GraphicsPipelineConfigurator
{
	vk::PipelineVertexInputStateCreateInfo   vertexInputInfo;
	VertexAttributes                         vertexAttributes;
	vk::PipelineInputAssemblyStateCreateInfo inputAssembly;
	vk::PipelineViewportStateCreateInfo      viewportState;
	vk::PipelineRasterizationStateCreateInfo rasterizer;
	vk::PipelineMultisampleStateCreateInfo   multisampling;
	vk::PipelineDepthStencilStateCreateInfo  depthTest;
	vk::PipelineColorBlendAttachmentState    colorBlendAttachment;
	vk::PipelineColorBlendStateCreateInfo    colorBlending;
	vk::PipelineDynamicStateCreateInfo       dynamicStateInfo;
	vk::Viewport                             viewport;
	vk::Rect2D                               scissor;
	std::array<vk::DynamicState, 2>          dynamicState;

	struct ShaderInfo
	{
		std::vector<char>      byteCode;
		vk::UniqueShaderModule module;
	};

	std::unordered_map<vk::ShaderStageFlagBits, ShaderInfo> shaders;

	GraphicsPipelineConfigurator();
	GraphicsPipelineConfigurator(vk::SurfaceCapabilitiesKHR capabilities);

	void initInputAssembly();
	void initViewport(uint32_t width, uint32_t height);
	void initRasterizer();
	void initMultisampling();
	void initDepthTest();
	void initColorBlendAttachment();
	void initDynamicState();
	void addShader(vk::ShaderStageFlagBits stages, std::string filepath);
	void createShaderModule(vk::Device device, ShaderInfo &shaderCode);

	vk::UniquePipelineLayout createPipelineLayout(
	    vk::Device device, vk::PipelineLayoutCreateInfo createInfo);
	std::vector<char> readShader(std::string filepath) const;

	vk::UniquePipeline createGraphicsPipeline(
	    vk::Device         device,
	    vk::RenderPass     renderPass,
	    vk::PipelineLayout pipelineLayout);
};
