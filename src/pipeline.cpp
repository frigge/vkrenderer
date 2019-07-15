#include <unordered_map>
#include <string>
#include <fstream>
#include <vector>

#include <vulkan/vulkan.hpp>

#include "glm_include.h"
#include <glm/gtc/matrix_transform.hpp>

#include <tinyformat/tinyformat.h>
#include "debug_helper.h"

#include "pipeline.h"

void GraphicsPipeline::init(vk::SurfaceCapabilitiesKHR capabilities, int colorAttachmentCnt, bool depth)
{
	initRasterizer();
	initMultisampling();
	initDepthTest(depth);
	initColorBlendAttachment(colorAttachmentCnt);
	initDynamicState();
	initViewport(capabilities.currentExtent.width,
	             capabilities.currentExtent.height);
}

void GraphicsPipeline::addVertexAttribute(size_t size, vk::Format format)
{
	uint32_t binding = vertexAttributes.offsets.size();

	vertexAttributes.bindingDescriptions.emplace_back(0);
	vertexAttributes.offsets.emplace_back();
	vertexAttributes.attributeDescriptions.emplace_back();

	auto &bindingDesc   = vertexAttributes.bindingDescriptions.back();
	auto &attributeDesc = vertexAttributes.attributeDescriptions.back();

	bindingDesc.setStride(size).setBinding(binding);
	attributeDesc.setBinding(binding).setLocation(binding).setFormat(format);
}

void GraphicsPipeline::initInputAssembly()
{
	inputAssembly.setTopology(vk::PrimitiveTopology::eTriangleList);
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

void GraphicsPipeline::initViewport(uint32_t width, uint32_t height)
{
	scissor.setExtent({width, height});
	viewport.setWidth(width).setHeight(height).setMaxDepth(1.f);
	viewportState.setViewportCount(1)
	    .setPViewports(&viewport)
	    .setScissorCount(1)
	    .setPScissors(&scissor);
}

void GraphicsPipeline::initRasterizer()
{
	rasterizer.setCullMode(vk::CullModeFlagBits::eBack)
	    .setLineWidth(1.f)
	    .setFrontFace(vk::FrontFace::eCounterClockwise);
}

void GraphicsPipeline::initMultisampling()
{
	multisampling.setMinSampleShading(1);
}

void GraphicsPipeline::initDepthTest(bool depth)
{
	if (depth)
		depthTest.setDepthTestEnable(VK_TRUE)
			.setDepthWriteEnable(VK_TRUE)
			.setDepthCompareOp(vk::CompareOp::eLess);
	else
		depthTest.setDepthTestEnable(VK_FALSE)
			.setDepthWriteEnable(VK_FALSE)
			.setDepthCompareOp(vk::CompareOp::eAlways);

}

void GraphicsPipeline::initColorBlendAttachment(int colorAttachmentCnt)
{
	for (int i = 0; i < colorAttachmentCnt; ++i) {
		colorBlendAttachments.emplace_back();
		colorBlendAttachments.back()
		    .setBlendEnable(1)
		    .setColorWriteMask(vk::ColorComponentFlagBits::eR |
		                       vk::ColorComponentFlagBits::eG |
		                       vk::ColorComponentFlagBits::eB |
		                       vk::ColorComponentFlagBits::eA)
		    .setSrcColorBlendFactor(vk::BlendFactor::eOne)
		    .setDstColorBlendFactor(vk::BlendFactor::eZero)
		    .setSrcAlphaBlendFactor(vk::BlendFactor::eOne)
		    .setDstAlphaBlendFactor(vk::BlendFactor::eZero);
	}

	colorBlending.setAttachmentCount(colorAttachmentCnt)
	    .setPAttachments(colorBlendAttachments.data());
}

void GraphicsPipeline::initDynamicState()
{
	dynamicState = {vk::DynamicState::eViewport, vk::DynamicState::eScissor};

	dynamicStateInfo.setDynamicStateCount(dynamicState.size())
	    .setPDynamicStates(dynamicState.data());
}

void GraphicsPipeline::createPipelineLayout(
    vk::Device device, vk::PipelineLayoutCreateInfo createInfo)
{
	pipelineLayout = device.createPipelineLayoutUnique(createInfo);
}

std::vector<char> GraphicsPipeline::readShader(std::string filepath) const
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

void GraphicsPipeline::addShader(vk::ShaderStageFlagBits stages,
                                 std::string             filepath)
{
	ShaderInfo shaderCode;
	shaderCode.byteCode = readShader(filepath);
	shaders[stages]     = std::move(shaderCode);
}

void GraphicsPipeline::createShaderModule(vk::Device  device,
                                          ShaderInfo &shaderCode)
{
	vk::ShaderModuleCreateInfo shaderInfo;
	shaderInfo.setCodeSize(shaderCode.byteCode.size())
	    .setPCode(reinterpret_cast<uint32_t *>(shaderCode.byteCode.data()));
	shaderCode.module = device.createShaderModuleUnique(shaderInfo);
}

void GraphicsPipeline::createGraphicsPipeline(vk::Device         device,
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

	initInputAssembly();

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

	pipeline =
	    device.createGraphicsPipelineUnique(vk::PipelineCache(), createInfo);
}
