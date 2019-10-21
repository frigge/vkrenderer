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
	if ((inputImageBindings.size() + uboBindings.size() +
	     storageBufferBindings.size() + accelerationStructureBindings.size()) ==
	    0)
		return;
	vk::DescriptorSetLayoutBinding uboLayoutBinding;

	std::vector<vk::DescriptorSetLayoutBinding> bindings;

	int      totalDescriptors = 0;
	uint32_t bindingOffset    = 0;
	for (int i = 0; i < inputImageBindings.size(); ++i) {
		bindings.emplace_back();
		bindings.back().setBinding(bindingOffset + i)
			.setDescriptorType(vk::DescriptorType::eCombinedImageSampler)
			.setDescriptorCount(inputImageBindings[i])
			.setStageFlags(vk::ShaderStageFlagBits::eAllGraphics);

		totalDescriptors += inputImageBindings[i];
	}

	bindingOffset += inputImageBindings.size();

	for (int i = 0; i < uboBindings.size(); ++i) {
		bindings.emplace_back();
		bindings.back().setBinding(bindingOffset + i)
			.setDescriptorType(vk::DescriptorType::eUniformBuffer)
			.setDescriptorCount(uboBindings[i])
			.setStageFlags(vk::ShaderStageFlagBits::eAllGraphics);
	}

	bindingOffset += uboBindings.size();

	for (int i = 0; i < storageBufferBindings.size(); ++i) {
		bindings.emplace_back();
		bindings.back().setBinding(bindingOffset + i)
			.setDescriptorType(vk::DescriptorType::eStorageBuffer)
			.setDescriptorCount(storageBufferBindings[i])
			.setStageFlags(vk::ShaderStageFlagBits::eAllGraphics);
	}

	bindingOffset += storageBufferBindings.size();

	if (!bindings.empty()) {
		vk::DescriptorSetLayoutCreateInfo descriptorSetLayoutInfo;
		descriptorSetLayoutInfo.setBindingCount(bindings.size())
		    .setPBindings(bindings.data());

		descriptorSetLayout = device.dev->createDescriptorSetLayoutUnique(
		    descriptorSetLayoutInfo);
	}
}

void DescriptorSet::setupCombinedImageSamplerDescriptors(
    Device &                              device,
    std::vector<vk::WriteDescriptorSet> & descriptorWrites,
    std::vector<vk::DescriptorImageInfo> &imageInfos,
    uint32_t &                            descriptorWriteOffset,
    uint32_t                              bindingOffset)
{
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

	unsigned imageOffset = 0;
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
}

void DescriptorSet::setupBufferDescriptors(
    Device &                               device,
    std::vector<vk::WriteDescriptorSet> &  descriptorWrites,
    std::vector<vk::DescriptorBufferInfo> &bufferInfos,
    uint32_t &                             descriptorWriteOffset,
    uint32_t                               bindingOffset,
    vk::DescriptorType                     type)
{
	unsigned uboOffset = 0;
	for (size_t i = 0; i < uboBindings.size(); ++i) {
		for (size_t k = 0; k < descriptorSets.size(); ++k) {
			auto *info = &bufferInfos[uboOffset];
			for (size_t j = 0; j < uboBindings[i]; ++j) {
				bufferInfos[uboOffset].setBuffer(uboBuffers[uboOffset].buffer)
					.setRange(uboBuffers[uboOffset].size);
				++uboOffset;
			}
			descriptorWrites[descriptorWriteOffset++]
				.setDstSet(descriptorSets[k])
				.setDstBinding(inputImageBindings.size() + i)
				.setDescriptorType(type)
				.setDescriptorCount(uboBindings[i])
				.setPBufferInfo(info);
		}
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

	unsigned descriptorWriteOffset = 0;
	std::vector<vk::WriteDescriptorSet> descriptorWrites(
		(uboBindings.size() + inputImageBindings.size()) * descriptorSets.size());

	uint32_t bindingOffset = 0;
	std::vector<vk::DescriptorImageInfo> imageInfos(inputImages.size());
	setupCombinedImageSamplerDescriptors(device,
	                                     descriptorWrites,
	                                     imageInfos,
	                                     descriptorWriteOffset,
	                                     bindingOffset);
	bindingOffset += inputImageBindings.size();

	std::vector<vk::DescriptorBufferInfo> uboBufferInfos(uboBuffers.size());
	setupBufferDescriptors(device,
	                       descriptorWrites,
	                       uboBufferInfos,
	                       descriptorWriteOffset,
	                       bindingOffset,
	                       vk::DescriptorType::eUniformBuffer);

	bindingOffset += uboBindings.size();

	std::vector<vk::DescriptorBufferInfo> storageBufferInfos(storageBuffers.size());
	setupBufferDescriptors(device,
	                       descriptorWrites,
	                       storageBufferInfos,
	                       descriptorWriteOffset,
	                       bindingOffset,
	                       vk::DescriptorType::eStorageBuffer);

	bindingOffset += storageBufferBindings.size();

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

void DescriptorSet::addStorageBufferBinding(Device &device, BufferRef buffer)
{
	++device.storageBufferDescriptorCnt;
	storageBuffers.push_back(buffer);
}

void DescriptorSet::addAccelerationStructureBinding(Device &device, vk::AccelerationStructureNV accelStruct)
{
	++device.accelerationStructureDescriptorCnt;
	accelerationStructures.push_back(accelStruct);
}

void DescriptorSet::init(Device &device)
{
	setupDescriptorSetLayout(device);
	setupDescriptorSets(device);
}

void ShaderModule::create(vk::Device device)
{
	vk::ShaderModuleCreateInfo shaderInfo;
	shaderInfo.setCodeSize(byteCode.size() * sizeof(uint32_t))
	    .setPCode(reinterpret_cast<uint32_t *>(byteCode.data()));
	module = device.createShaderModuleUnique(shaderInfo);
}

void Pipeline::createPipelineLayout(vk::Device                   device,
                                    vk::PipelineLayoutCreateInfo createInfo)
{
	pipelineLayout = device.createPipelineLayoutUnique(createInfo);
}

void Pipeline::addShader(ShaderInfo info)
{
	shaders.push_back(info);
}

void Pipeline::init(Device &                             device,
                    std::vector<vk::DescriptorSetLayout> descriptorSetLayouts)
{
	vk::PipelineLayoutCreateInfo pipelineLayoutInfo;
	if (!descriptorSetLayouts.empty())
		pipelineLayoutInfo.setSetLayoutCount(descriptorSetLayouts.size())
		    .setPSetLayouts(descriptorSetLayouts.data());

	if (!pushConstants.empty())
		pipelineLayoutInfo.setPushConstantRangeCount(pushConstants.size())
		    .setPPushConstantRanges(pushConstants.data());

	createPipelineLayout(*device.dev, pipelineLayoutInfo);
}

void Pipeline::addConstant(uint32_t size)
{
	uint32_t offset{0};
	if (!pushConstants.empty())
		offset = pushConstants.back().offset + pushConstants.back().size;
	pushConstants.push_back(
	    {vk::ShaderStageFlagBits::eAllGraphics, offset, size});
}

void ComputePipeline::init(
    Device &device, std::vector<vk::DescriptorSetLayout> descriptorSetLayouts)
{
	Pipeline::init(device, descriptorSetLayouts);
}

void ComputePipeline::bind(vk::CommandBuffer cmd)
{
	cmd.bindPipeline(vk::PipelineBindPoint::eCompute, *pipeline);
}

void RaytracingPipeline::init(
    Device &device, std::vector<vk::DescriptorSetLayout> descriptorSetLayouts)
{
	Pipeline::init(device, descriptorSetLayouts);

	{
		vk::AccelerationStructureInfoNV accelInfo;
		accelInfo.setFlags(vk::BuildAccelerationStructureFlagBitsNV::ePreferFastBuild)
			.setInstanceCount(instanceCount);
		vk::AccelerationStructureCreateInfoNV createInfo(0, accelInfo);
		//tl
		topLevelAccelerationStructure =
		    device.dev->createAccelerationStructureNVUnique(
		        createInfo, nullptr, device.dldi);
	}

	//bottom
	{
		vk::GeometryDataNV geometryData;
		vk::GeometryNV geometry;
		vk::AccelerationStructureInfoNV accelInfo;
		accelInfo.setType(vk::AccelerationStructureTypeNV::eBottomLevel);
		vk::AccelerationStructureCreateInfoNV createInfo(0, accelInfo);
		bottomLevelAccelerationStructure =
		    device.dev->createAccelerationStructureNVUnique(
		        createInfo, nullptr, device.dldi);
	}
}

void RaytracingPipeline::bind(vk::CommandBuffer cmd)
{
	cmd.bindPipeline(vk::PipelineBindPoint::eRayTracingNV, *pipeline);
}

void GraphicsPipeline::init(
    Device &                             device,
    vk::RenderPass                       renderPass,
    std::vector<vk::DescriptorSetLayout> descriptorSetLayouts,
    int                                  colorAttachmentCnt,
    uint32_t                             width,
    uint32_t                             height,
    bool                                 depth)
{
	Pipeline::init(device, descriptorSetLayouts);

	initRasterizer();
	initMultisampling();
	initDepthTest(depth);
	initColorBlendAttachment(colorAttachmentCnt);
	initDynamicState();
	initViewport(width, height);

	createGraphicsPipeline(*device.dev, renderPass);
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
	vk::Viewport viewport{0, 0, float(width), float(height), 0.0f, 1.f};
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

void GraphicsPipeline::createGraphicsPipeline(vk::Device         device,
                                              vk::RenderPass     renderPass)
{
	std::vector<vk::PipelineShaderStageCreateInfo> shaderStages;
	for (auto &shader : shaders) {
		shaderStages.emplace_back();
		shaderStages.back()
		    .setStage(shader.stages)
		    .setModule(shader.module)
		    .setPName(shader.entry.data());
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
