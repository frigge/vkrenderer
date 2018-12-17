#include <unordered_map>
#include <string>
#include <fstream>
#include <vector>

#include <vulkan/vulkan.hpp>

#define GLM_FORCE_RADIANS
#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>

#include <tinyformat/tinyformat.h>
#include "debug_helper.h"

#include "pipeline.h"

GraphicsPipelineConfigurator::GraphicsPipelineConfigurator()
{
	initInputAssembly();
	initRasterizer();
	initMultisampling();
	initDepthTest();
	initColorBlendAttachment();
	initDynamicState();
}

GraphicsPipelineConfigurator::GraphicsPipelineConfigurator(vk::SurfaceCapabilitiesKHR capabilities) :
    GraphicsPipelineConfigurator()
{
	initViewport(capabilities.currentExtent.width,
	             capabilities.currentExtent.height);
}

void GraphicsPipelineConfigurator::initInputAssembly()
{
	inputAssembly.setTopology(vk::PrimitiveTopology::eTriangleList);

	vertexAttributes.bindingDescriptions.resize(2);
	vertexAttributes.attributeDescriptions.resize(2);
	vertexAttributes.offsets.resize(2);
	vertexAttributes.bindingDescriptions[0]
	    .setStride(sizeof(glm::vec3))
	    .setBinding(0);
	vertexAttributes.bindingDescriptions[1]
	    .setStride(sizeof(glm::vec3))
	    .setBinding(1);

	vertexAttributes.attributeDescriptions[0]
	    .setBinding(0)
	    .setLocation(0)
	    .setFormat(vk::Format::eR32G32B32Sfloat);

	vertexAttributes.attributeDescriptions[1]
	    .setBinding(1)
	    .setLocation(1)
	    .setFormat(vk::Format::eR32G32B32Sfloat);

	vertexInputInfo
	    .setVertexBindingDescriptionCount(
	        vertexAttributes.bindingDescriptions.size())
	    .setVertexAttributeDescriptionCount(
	        vertexAttributes.attributeDescriptions.size())
	    .setPVertexBindingDescriptions(
	        vertexAttributes.bindingDescriptions.data())
	    .setPVertexAttributeDescriptions(
	        vertexAttributes.attributeDescriptions.data());
}

void GraphicsPipelineConfigurator::initViewport(uint32_t width, uint32_t height)
{
	scissor.setExtent({width, height});
	viewport.setWidth(width).setHeight(height).setMaxDepth(1.f);
	viewportState.setViewportCount(1)
	    .setPViewports(&viewport)
	    .setScissorCount(1)
	    .setPScissors(&scissor);
}

void GraphicsPipelineConfigurator::initRasterizer()
{
	rasterizer.setCullMode(vk::CullModeFlagBits::eBack)
	    .setLineWidth(1.f)
	    .setFrontFace(vk::FrontFace::eClockwise);
}

void GraphicsPipelineConfigurator::initMultisampling()
{
	multisampling.setMinSampleShading(1);
}

void GraphicsPipelineConfigurator::initDepthTest()
{
	depthTest.setDepthTestEnable(VK_TRUE)
		.setDepthWriteEnable(VK_TRUE)
		.setDepthCompareOp(vk::CompareOp::eLess);

}

void GraphicsPipelineConfigurator::initColorBlendAttachment()
{
	colorBlendAttachment.setBlendEnable(1)
	    .setColorWriteMask(
	        vk::ColorComponentFlagBits::eR | vk::ColorComponentFlagBits::eG |
	        vk::ColorComponentFlagBits::eB | vk::ColorComponentFlagBits::eA)
	    .setSrcColorBlendFactor(vk::BlendFactor::eOne)
	    .setDstColorBlendFactor(vk::BlendFactor::eZero)
	    .setSrcAlphaBlendFactor(vk::BlendFactor::eOne)
	    .setDstAlphaBlendFactor(vk::BlendFactor::eZero);

	colorBlending.setAttachmentCount(1).setPAttachments(&colorBlendAttachment);
}

void GraphicsPipelineConfigurator::initDynamicState()
{
	dynamicState = {vk::DynamicState::eViewport, vk::DynamicState::eScissor};

	dynamicStateInfo.setDynamicStateCount(dynamicState.size())
	    .setPDynamicStates(dynamicState.data());
}

vk::UniquePipelineLayout GraphicsPipelineConfigurator::createPipelineLayout(
    vk::Device device, vk::PipelineLayoutCreateInfo createInfo)
{
	return device.createPipelineLayoutUnique(createInfo);
}

std::vector<char> GraphicsPipelineConfigurator::readShader(
    std::string filepath) const
{
	std::ifstream file(filepath, std::ios::binary | std::ios::ate);
	if (!file.is_open()) {
		throw std::runtime_error(
		    tfm::format("could not open shader file %s", filepath));
	}

	uint32_t size = file.tellg();
	file.seekg(0);
	std::vector<char> code(size);
	file.read(code.data(), size);

	return code;
}

void GraphicsPipelineConfigurator::addShader(vk::ShaderStageFlagBits stages,
                                             std::string             filepath)
{
	ShaderInfo shaderCode;
	shaderCode.byteCode = readShader(filepath);
	shaders[stages]     = std::move(shaderCode);
}

void GraphicsPipelineConfigurator::createShaderModule(vk::Device  device,
                                                      ShaderInfo &shaderCode)
{
	vk::ShaderModuleCreateInfo shaderInfo;
	shaderInfo.setCodeSize(shaderCode.byteCode.size())
	    .setPCode(reinterpret_cast<uint32_t *>(shaderCode.byteCode.data()));
	shaderCode.module = device.createShaderModuleUnique(shaderInfo);
}

vk::UniquePipeline GraphicsPipelineConfigurator::createGraphicsPipeline(
    vk::Device         device,
    vk::RenderPass     renderPass,
    vk::PipelineLayout pipelineLayout)
{
	std::vector<vk::PipelineShaderStageCreateInfo> shaderStages;
	for (auto &shader : shaders) {
		if (!shader.second.module) createShaderModule(device, shader.second);

		shaderStages.emplace_back();
		shaderStages.back()
		    .setStage(shader.first)
		    .setModule(*shader.second.module)
		    .setPName("main");
	}

	vk::GraphicsPipelineCreateInfo createInfo;
	createInfo.setStageCount(shaderStages.size())
	    .setPStages(shaderStages.data())
	    .setPVertexInputState(&vertexInputInfo)
	    .setPInputAssemblyState(&inputAssembly)
	    .setPViewportState(&viewportState)
	    .setPRasterizationState(&rasterizer)
	    .setPMultisampleState(&multisampling)
	    .setPColorBlendState(&colorBlending)
	    .setPDepthStencilState(&depthTest)
	    .setPDynamicState(&dynamicStateInfo)
	    .setLayout(pipelineLayout)
	    .setBasePipelineIndex(-1)
	    .setRenderPass(renderPass)
	    .setSubpass(0);

	return device.createGraphicsPipelineUnique(vk::PipelineCache(), createInfo);
}
