#include <unordered_map>
#include <string>
#include <vector>

#include <vulkan/vulkan.hpp>

#include "glm_include.h"
#include <glm/gtc/matrix_transform.hpp>

#include <fmt/format.h>
#include "debug_helper.h"

#include "pipeline.h"

size_t totalDescriptorSetBindings(const DescriptorSet *set)
{
	return set->combinedImageSamplerDescriptor.bindingArraySizes.size() +
	       set->uboDescriptor.bindingArraySizes.size() +
	       set->storageBufferDescriptor.bindingArraySizes.size() +
	       set->accelerationStructureBindings.size();
}

DescriptorSet::DescriptorSet(Device &device)
{
	device.descriptorSetCnt++;
}

void DescriptorSet::addToLayout(
    const DescriptorType &                       descriptor,
    uint32_t &                                   bindingOffset,
    std::vector<vk::DescriptorSetLayoutBinding> &bindings)
{
	for (int i = 0; i < descriptor.bindingArraySizes.size(); ++i) {
		bindings.emplace_back();
		bindings.back().setBinding(bindingOffset + i)
			.setDescriptorType(descriptor.type)
			.setDescriptorCount(descriptor.bindingArraySizes[i])
			.setStageFlags(vk::ShaderStageFlagBits::eAllGraphics);
	}
	bindingOffset += descriptor.bindingArraySizes.size();
}

void DescriptorSet::setupDescriptorSetLayout(Device &device)
{
	if (totalDescriptorSetBindings(this) == 0) return;
	vk::DescriptorSetLayoutBinding uboLayoutBinding;

	std::vector<vk::DescriptorSetLayoutBinding> bindings;

	uint32_t bindingOffset    = 0;
	addToLayout(combinedImageSamplerDescriptor,
	            bindingOffset,
	            bindings);

	addToLayout(uboDescriptor, bindingOffset, bindings);

	addToLayout(storageBufferDescriptor, bindingOffset, bindings);
	// for (int i = 0; i < storageBufferBindings.size(); ++i) {
	// 	bindings.emplace_back();
	// 	bindings.back().setBinding(bindingOffset + i)
	// 		.setDescriptorType(vk::DescriptorType::eStorageBuffer)
	// 		.setDescriptorCount(storageBufferBindings[i])
	// 		.setStageFlags(vk::ShaderStageFlagBits::eAllGraphics);
	// }

	bindingOffset += storageBufferBindings.size();

	auto allrt = vk::ShaderStageFlagBits::eRaygenNV |
	             vk::ShaderStageFlagBits::eAnyHitNV |
	             vk::ShaderStageFlagBits::eClosestHitNV |
	             vk::ShaderStageFlagBits::eMissNV;
	for (int i = 0; i < accelerationStructureBindings.size(); ++i) {
		bindings.emplace_back();
		bindings.back().setBinding(bindingOffset + i)
			.setDescriptorType(vk::DescriptorType::eAccelerationStructureNV)
			.setDescriptorCount(accelerationStructureBindings[i])
			.setStageFlags(allrt);
	}

	bindingOffset += accelerationStructureBindings.size();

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
	for (size_t i = 0;
	     i < combinedImageSamplerDescriptor.bindingArraySizes.size();
	     ++i) {
		for (size_t k = 0; k < descriptorSets.size(); ++k) {
			auto *info = &imageInfos[imageOffset];
			for (size_t j = 0;
			     j < combinedImageSamplerDescriptor.bindingArraySizes[i];
			     ++j) {
				imageInfos[imageOffset]
				    .setSampler(sampler)
				    .setImageView(inputImages[imageOffset++])
				    .setImageLayout(vk::ImageLayout::eShaderReadOnlyOptimal);
			}
			descriptorWrites[descriptorWriteOffset++]
			    .setDstBinding(i)
			    .setDstSet(descriptorSets[k])
			    .setDescriptorType(vk::DescriptorType::eCombinedImageSampler)
			    .setDescriptorCount(
			        combinedImageSamplerDescriptor.bindingArraySizes[i])
			    .setPImageInfo(info);
		}
	}
}

void DescriptorSet::setupBufferDescriptors(
    Device &                               device,
    std::vector<vk::WriteDescriptorSet> &  descriptorWrites,
    std::vector<vk::DescriptorBufferInfo> &bufferInfos,
    std::vector<BufferRef> &               buffers,
    std::vector<size_t> &                  bindings,
    uint32_t &                             descriptorWriteOffset,
    uint32_t                               bindingOffset,
    vk::DescriptorType                     type)
{
	unsigned bufferOffset = 0;
	for (size_t i = 0; i < bindings.size(); ++i) {
		for (size_t k = 0; k < descriptorSets.size(); ++k) {
			auto *info = &bufferInfos[bufferOffset];
			for (size_t j = 0; j < bindings[i]; ++j) {
				bufferInfos[bufferOffset]
				    .setBuffer(buffers[bufferOffset].vkbuffer)
				    .setRange(buffers[bufferOffset].size);
				++bufferOffset;
			}
			descriptorWrites[descriptorWriteOffset++]
				.setDstSet(descriptorSets[k])
				.setDstBinding(bindingOffset + i)
				.setDescriptorType(type)
				.setDescriptorCount(bindings[i])
				.setPBufferInfo(info);
		}
	}
}

void DescriptorSet::setupAccelerationStructureDescriptors(
    Device &                             device,
    std::vector<vk::WriteDescriptorSet> &descriptorWrites,
    std::vector<vk::WriteDescriptorSetAccelerationStructureNV> &accelInfos,
    std::vector<vk::AccelerationStructureNV> &accelerationStructures,
    std::vector<size_t> &                     bindings,
    uint32_t &                                descriptorWriteOffset,
    uint32_t                                  bindingOffset)
{
	unsigned asoffset = 0;
	for (size_t i = 0; i < bindings.size(); ++i) {
		auto *info = &accelInfos[asoffset];
		for (size_t k = 0; k < descriptorSets.size(); ++k) {
			for (size_t j = 0; j < bindings[i]; ++j) {
				auto *accelInfo = &accelInfos[asoffset];
				accelInfos[asoffset]
				    .setPAccelerationStructures(
				        &accelerationStructures[asoffset])
				    .setAccelerationStructureCount(1);
				++asoffset;
			}
			descriptorWrites[descriptorWriteOffset++]
			    .setDstSet(descriptorSets[k])
			    .setDstBinding(bindingOffset + i)
			    .setDescriptorType(vk::DescriptorType::eAccelerationStructureNV)
			    .setDescriptorCount(bindings[i])
			    .setPNext(info);
		}
	}
}

void DescriptorSet::setupDescriptorSets(Device &device)
{
	if (totalDescriptorSetBindings(this) == 0)
		return;
	std::vector<vk::DescriptorSetLayout> layouts(device.swapchain.images.size(),
	                                             *descriptorSetLayout);

	vk::DescriptorSetAllocateInfo allocInfo;
	allocInfo.setDescriptorPool(*device.descriptorPool)
	    .setDescriptorSetCount(uint32_t(device.swapchain.images.size()))
	    .setPSetLayouts(layouts.data());

	descriptorSets = device.dev->allocateDescriptorSets(allocInfo);

	unsigned descriptorWriteOffset = 0;
	std::vector<vk::WriteDescriptorSet> descriptorWrites(
	    (totalDescriptorSetBindings(this)) * descriptorSets.size());

	uint32_t bindingOffset = 0;
	std::vector<vk::DescriptorImageInfo> imageInfos(inputImages.size());
	setupCombinedImageSamplerDescriptors(device,
	                                     descriptorWrites,
	                                     imageInfos,
	                                     descriptorWriteOffset,
	                                     bindingOffset);
	bindingOffset += combinedImageSamplerDescriptor.bindingArraySizes.size();

	std::vector<vk::DescriptorBufferInfo> uboBufferInfos(uboBuffers.size());
	setupBufferDescriptors(device,
	                       descriptorWrites,
	                       uboBufferInfos,
						   uboBuffers,
						   uboDescriptor.bindingArraySizes,
	                       descriptorWriteOffset,
	                       bindingOffset,
	                       vk::DescriptorType::eUniformBuffer);

	bindingOffset += uboDescriptor.bindingArraySizes.size();

	std::vector<vk::DescriptorBufferInfo> storageBufferInfos(storageBuffers.size());
	setupBufferDescriptors(device,
	                       descriptorWrites,
	                       storageBufferInfos,
						   storageBuffers,
						   storageBufferDescriptor.bindingArraySizes,
	                       descriptorWriteOffset,
	                       bindingOffset,
	                       vk::DescriptorType::eStorageBuffer);

	bindingOffset += storageBufferDescriptor.bindingArraySizes.size();

	std::vector<vk::WriteDescriptorSetAccelerationStructureNV> accelInfos(
	    accelerationStructures.size());
	setupAccelerationStructureDescriptors(device,
	                                      descriptorWrites,
	                                      accelInfos,
	                                      accelerationStructures,
	                                      accelerationStructureBindings,
	                                      descriptorWriteOffset,
	                                      bindingOffset);

	bindingOffset += accelerationStructureBindings.size();
	device.dev->updateDescriptorSets(
	    descriptorWrites.size(), descriptorWrites.data(), 0, nullptr);
}

void DescriptorSet::addTextureBinding(Device &                   device,
                                      std::vector<vk::ImageView> images)
{
	auto imagecnt = images.size() / device.swapchain.images.size();
	device.combinedImageSamplerDescriptorCnt += imagecnt;
	combinedImageSamplerDescriptor.bindingArraySizes.push_back(imagecnt);

	for (const auto &img : images)
		inputImages.push_back(img);
}

void DescriptorSet::addUniformBufferBinding(
    Device &device, const std::vector<BufferRef> &buffers)
{
	size_t ubocnt = buffers.size() / device.swapchain.images.size();
	device.uboDescriptorCnt += ubocnt;
	uboDescriptor.bindingArraySizes.push_back(ubocnt);
	for (const auto &b : buffers) {
		uboBuffers.push_back(b);
	}
}

void DescriptorSet::addStorageBufferBinding(
    Device &device, const std::vector<BufferRef> &buffers)
{
	size_t cnt = buffers.size() / device.swapchain.images.size();
	device.storageBufferDescriptorCnt += cnt;
	storageBufferDescriptor.bindingArraySizes.push_back(cnt);
	for (const auto &b : buffers) {
		storageBuffers.push_back(b);
	}
}

void DescriptorSet::addAccelerationStructureBinding(
    Device &                                        device,
    const std::vector<vk::AccelerationStructureNV> &accelStructs)
{
	size_t cnt = accelStructs.size() / device.swapchain.images.size();
	device.accelerationStructureDescriptorCnt += cnt;
	accelerationStructureBindings.push_back(cnt);
	for (const auto &accel : accelStructs) {
		accelerationStructures.push_back(accel);
	}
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

Pipeline::Pipeline(vk::Device device) :
	device(device)
{
}

Pipeline::Pipeline(Pipeline &&other) :
    device(other.device),
    pipelineLayout(std::move(other.pipelineLayout)),
    pipeline(other.pipeline),
    shaders(std::move(other.shaders)),
    pushConstants(std::move(other.pushConstants)),
    shaderStages(std::move(other.shaderStages))
{
	other.pipeline = nullptr;
}

Pipeline::~Pipeline()
{
	device.destroyPipeline(pipeline);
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

	for (auto &shader : shaders) {
		shaderStages.emplace_back();
		shaderStages.back()
		    .setStage(shader.stages)
		    .setModule(shader.module)
		    .setPName(shader.entry.data());
	}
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
	cmd.bindPipeline(vk::PipelineBindPoint::eCompute, pipeline);
}

void RaytracingPipeline::init(
    Device &device, std::vector<vk::DescriptorSetLayout> descriptorSetLayouts)
{
	Pipeline::init(device, descriptorSetLayouts);

	auto relevantStages = vk::ShaderStageFlagBits::eRaygenNV |
	                      vk::ShaderStageFlagBits::eAnyHitNV |
	                      vk::ShaderStageFlagBits::eClosestHitNV |
	                      vk::ShaderStageFlagBits::eMissNV;

	for (uint32_t i = 0; i < shaders.size(); ++i) {
		const auto &shaderInfo = shaders[i];
		if (!(shaderInfo.stages & relevantStages)) continue;
		shaderGroups.emplace_back();
		if (shaderInfo.stages &
		    vk::ShaderStageFlags(vk::ShaderStageFlagBits::eRaygenNV)) {
			shaderGroups.back().setGeneralShader(i);
		}
		if (shaderInfo.stages &
		    vk::ShaderStageFlags(vk::ShaderStageFlagBits::eMissNV)) {
			shaderGroups.back().setGeneralShader(i);
		}
		if (shaderInfo.stages &
		    vk::ShaderStageFlags(vk::ShaderStageFlagBits::eAnyHitNV)) {
			// TODO the anyhit shader could also be used in the context
			// of custom geometry (non-triangle based). Support custom
			// intersection kernels as well
			shaderGroups.back().setType(vk::RayTracingShaderGroupTypeNV::eTrianglesHitGroup)
				.setAnyHitShader(i);
		}
		if (shaderInfo.stages &
		    vk::ShaderStageFlags(vk::ShaderStageFlagBits::eClosestHitNV)) {
			// TODO the closesthit shader could also be used in the context
			// of custom geometry (non-triangle based). Support custom
			// intersection kernels as well
			shaderGroups.back()
			    .setType(vk::RayTracingShaderGroupTypeNV::eTrianglesHitGroup)
			    .setClosestHitShader(i);
		}
	}
	vk::RayTracingPipelineCreateInfoNV createInfo;
	createInfo.setStageCount(shaderStages.size())
	    .setPStages(shaderStages.data())
		.setMaxRecursionDepth(maxRecursionDepth)
		.setGroupCount(shaderGroups.size())
		.setPGroups(shaderGroups.data())
		.setLayout(*pipelineLayout);

	pipeline = device.dev->createRayTracingPipelineNV(
	    vk::PipelineCache(), createInfo, nullptr, device.dldi);
}

void RaytracingPipeline::bind(vk::CommandBuffer cmd)
{
	cmd.bindPipeline(vk::PipelineBindPoint::eRayTracingNV, pipeline);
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
	cmd.bindPipeline(vk::PipelineBindPoint::eGraphics, pipeline);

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

	pipeline = device.createGraphicsPipeline(vk::PipelineCache(), createInfo);
}
