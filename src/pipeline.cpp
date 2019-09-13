#include <unordered_map>
#include <string>
#include <vector>

#include <vulkan/vulkan.hpp>

#include "glm_include.h"
#include <glm/gtc/matrix_transform.hpp>

#include <fmt/format.h>
#include "debug_helper.h"

#include "pipeline.h"

DescriptorSet::DescriptorSet(Device &device)
{
	device.descriptorSetCnt++;
}

void DescriptorSet::setupDescriptorSetLayout(Device &device)
{
	if ((inputImageBindings.size() + uboBindings.size()) == 0) return;
	vk::DescriptorSetLayoutBinding uboLayoutBinding;

	std::vector<vk::DescriptorSetLayoutBinding> bindings;
	int totalDescriptors = 0;
	for (int i = 0; i < inputImageBindings.size(); ++i) {
		bindings.emplace_back();
		bindings.back().setBinding(i)
			.setDescriptorType(vk::DescriptorType::eCombinedImageSampler)
			.setDescriptorCount(inputImageBindings[i])
			.setStageFlags(vk::ShaderStageFlagBits::eAllGraphics);

		totalDescriptors += inputImageBindings[i];
	}

	for (int i = 0; i < uboBindings.size(); ++i) {
		bindings.emplace_back();
		bindings.back().setBinding(i + inputImageBindings.size())
			.setDescriptorType(vk::DescriptorType::eUniformBuffer)
			.setDescriptorCount(uboBindings[i])
			.setStageFlags(vk::ShaderStageFlagBits::eAllGraphics);
	}
	if (!bindings.empty()) {
		vk::DescriptorSetLayoutCreateInfo descriptorSetLayoutInfo;
		descriptorSetLayoutInfo.setBindingCount(bindings.size())
		    .setPBindings(bindings.data());

		descriptorSetLayout = device.dev->createDescriptorSetLayoutUnique(
		    descriptorSetLayoutInfo);
	}
}

void DescriptorSet::setupDescriptorSets(Device &device)
{
	if ((inputImageBindings.size() + uboBindings.size()) == 0) return;
	std::vector<vk::DescriptorSetLayout> layouts(device.swapchain.images.size(),
	                                             *descriptorSetLayout);

	vk::DescriptorSetAllocateInfo allocInfo;
	allocInfo.setDescriptorPool(*device.descriptorPool)
	    .setDescriptorSetCount(uint32_t(device.swapchain.images.size()))
	    .setPSetLayouts(layouts.data());

	descriptorSets = device.dev->allocateDescriptorSets(allocInfo);

	vk::SamplerCreateInfo samplerInfo;
	samplerInfo.setCompareOp(vk::CompareOp::eAlways)
		.setMagFilter(vk::Filter::eLinear)
		.setMinFilter(vk::Filter::eLinear)
		.setMipmapMode(vk::SamplerMipmapMode::eLinear)
		.setAddressModeU(vk::SamplerAddressMode::eRepeat)
		.setAddressModeV(vk::SamplerAddressMode::eRepeat)
		.setAddressModeW(vk::SamplerAddressMode::eClampToEdge)
		.setMaxAnisotropy(1.0f)
		.setMaxLod(12.0f)
		.setBorderColor(vk::BorderColor::eFloatOpaqueWhite);

	inputSamplers.push_back(device.dev->createSamplerUnique(samplerInfo));
	auto sampler = *inputSamplers.back();

	unsigned imageOffset           = 0;
	unsigned descriptorWriteOffset = 0;

	std::vector<vk::WriteDescriptorSet> descriptorWrites(
		(uboBindings.size() + inputImageBindings.size()) * descriptorSets.size());
	std::vector<vk::DescriptorImageInfo> imageInfos(inputImages.size());

	for (size_t i = 0; i < inputImageBindings.size(); ++i) {
		for (size_t k = 0; k < descriptorSets.size(); ++k) {
			auto *info = &imageInfos[imageOffset];
			for (size_t j = 0; j < inputImageBindings[i]; ++j) {
				imageInfos[imageOffset]
				    .setSampler(sampler)
				    .setImageView(inputImages[imageOffset++])
				    .setImageLayout(vk::ImageLayout::eShaderReadOnlyOptimal);
			}
			descriptorWrites[descriptorWriteOffset++]
			    .setDstBinding(i)
			    .setDstSet(descriptorSets[k])
			    .setDescriptorType(vk::DescriptorType::eCombinedImageSampler)
			    .setDescriptorCount(inputImageBindings[i])
			    .setPImageInfo(info);
		}
	}

	std::vector<vk::DescriptorBufferInfo> bufferInfo(uboBuffers.size());
	unsigned uboOffset = 0;
	for (size_t i = 0; i < uboBindings.size(); ++i) {
		for (size_t k = 0; k < descriptorSets.size(); ++k) {
			auto *info = &bufferInfo[uboOffset];
			for (size_t j = 0; j < uboBindings[i]; ++j) {
				bufferInfo[uboOffset].setBuffer(uboBuffers[uboOffset].buffer)
					.setRange(uboBuffers[uboOffset].size);
				++uboOffset;
			}
			descriptorWrites[descriptorWriteOffset++]
				.setDstSet(descriptorSets[k])
				.setDstBinding(inputImageBindings.size() + i)
				.setDescriptorType(vk::DescriptorType::eUniformBuffer)
				.setDescriptorCount(uboBindings[i])
				.setPBufferInfo(info);
		}
	}
	device.dev->updateDescriptorSets(
	    descriptorWrites.size(), descriptorWrites.data(), 0, nullptr);
}

void DescriptorSet::addTextureBinding(Device &                   device,
                                      std::vector<vk::ImageView> images)
{
	auto imagecnt = images.size() / device.swapchain.images.size();
	device.combinedImageSamplerDescriptorCnt += imagecnt;
	inputImageBindings.push_back(imagecnt);

	for (const auto &img : images)
		inputImages.push_back(img);
}

void DescriptorSet::addUniformBufferBinding(
    Device &device, const std::vector<BufferRef> &buffers)
{
	auto ubocnt = buffers.size() / device.swapchain.images.size();
	device.uboDescriptorCnt += ubocnt;
	uboBindings.push_back(ubocnt);
	for (const auto &b : buffers) {
		uboBuffers.push_back(b);
	}
}

void DescriptorSet::init(Device &device)
{
	setupDescriptorSetLayout(device);
	setupDescriptorSets(device);
}

void GraphicsPipeline::init(Device &                device,
                            vk::RenderPass          renderPass,
                            vk::DescriptorSetLayout descriptorSetLayout,
                            int                     colorAttachmentCnt,
                            uint32_t                width,
                            uint32_t                height,
                            bool                    depth)
{
	initRasterizer();
	initMultisampling();
	initDepthTest(depth);
	initColorBlendAttachment(colorAttachmentCnt);
	initDynamicState();
	initViewport(width, height);

	vk::PipelineLayoutCreateInfo pipelineLayoutInfo;
	if (descriptorSetLayout)
		pipelineLayoutInfo.setSetLayoutCount(1).setPSetLayouts(
		    &descriptorSetLayout);

	if (!pushConstants.empty())
		pipelineLayoutInfo.setPushConstantRangeCount(pushConstants.size())
		    .setPPushConstantRanges(pushConstants.data());
	createPipelineLayout(*device.dev, pipelineLayoutInfo);
	createGraphicsPipeline(*device.dev, renderPass);
}

void GraphicsPipeline::addConstant(uint32_t size)
{
	uint32_t offset{0};
	if (!pushConstants.empty())
		offset = pushConstants.back().offset + pushConstants.back().size;
	pushConstants.push_back(
	    {vk::ShaderStageFlagBits::eAllGraphics, offset, size});
}

void GraphicsPipeline::addVertexBinding(size_t stride)
{
	uint32_t binding = vertexAttributes.bindingDescriptions.size();
	vertexAttributes.bindingDescriptions.emplace_back(binding);
	auto &bindingDesc   = vertexAttributes.bindingDescriptions.back();
	bindingDesc.setStride(stride);
}

void GraphicsPipeline::addVertexAttribute(uint32_t binding, vk::Format format, size_t offset)
{
	uint32_t location = vertexAttributes.attributeDescriptions.size();
	vertexAttributes.attributeDescriptions.emplace_back();
	auto &attributeDesc = vertexAttributes.attributeDescriptions.back();
	attributeDesc.setBinding(binding)
	    .setLocation(location)
	    .setFormat(format)
	    .setOffset(offset);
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

void GraphicsPipeline::bind(vk::CommandBuffer cmd,
                            uint32_t          width,
                            uint32_t          height)
{
	cmd.bindPipeline(vk::PipelineBindPoint::eGraphics, *pipeline);

	vk::Rect2D scissor;
	scissor.setExtent({width, height});
	vk::Viewport viewport{0,
	                      0,
	                      float(width),
	                      float(height),
	                      0.0f,
	                      1.f};
	cmd.setViewport(0, {viewport});
	cmd.setScissor(0, {scissor});
}

void GraphicsPipeline::initRasterizer()
{
	rasterizer.setCullMode(vk::CullModeFlagBits::eNone)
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
		    .setSrcColorBlendFactor(colorBlendFactors.src)
		    .setDstColorBlendFactor(colorBlendFactors.dst)
		    .setSrcAlphaBlendFactor(alphaBlendFactors.src)
		    .setDstAlphaBlendFactor(alphaBlendFactors.dst);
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

void GraphicsPipeline::addShader(vk::ShaderStageFlagBits stages,
                                 std::vector<uint32_t>   byteCode)
{
	ShaderInfo shaderCode;
	shaderCode.byteCode = byteCode;
	shaders[stages]     = std::move(shaderCode);
}

void GraphicsPipeline::createShaderModule(vk::Device  device,
                                          ShaderInfo &shaderCode)
{
	vk::ShaderModuleCreateInfo shaderInfo;
	shaderInfo.setCodeSize(shaderCode.byteCode.size() * sizeof(uint32_t))
	    .setPCode(reinterpret_cast<uint32_t *>(shaderCode.byteCode.data()));
	shaderCode.module = device.createShaderModuleUnique(shaderInfo);
}

void GraphicsPipeline::createGraphicsPipeline(vk::Device         device,
                                              vk::RenderPass     renderPass)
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
	    .setLayout(*pipelineLayout)
	    .setBasePipelineIndex(-1)
	    .setRenderPass(renderPass)
	    .setSubpass(0);

	pipeline =
	    device.createGraphicsPipelineUnique(vk::PipelineCache(), createInfo);
}
