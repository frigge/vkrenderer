#include <unordered_map>
#include <string>
#include <vector>


#include "vulkan_include.h"

#include "glm_include.h"
#include <glm/gtc/matrix_transform.hpp>

#include <fmt/format.h>
#include "debug_helper.h"

#include "pipeline.h"

size_t totalDescriptorSetBindings(const DescriptorSet *set,
                                  uint32_t             swapchainImageCnt)
{
	return (set->inputImages.size() + set->bufferRefs.size() +
	        set->accelerationStructures.size()) /
	       swapchainImageCnt;
}

DescriptorSet::DescriptorSet(Device &device)
{
	device.descriptorSetCnt++;
}

void DescriptorSet::setupDescriptorSetLayout(Device &device)
{
	if (totalDescriptorSetBindings(this, device.swapchain.images.size()) == 0)
		return;

	std::vector<vk::DescriptorSetLayoutBinding> bindings;

	for (const auto &descriptor : descriptors) {
		bindings.emplace_back();
		bindings.back()
		    .setBinding(descriptor.binding)
		    .setDescriptorType(descriptor.type)
		    .setDescriptorCount(descriptor.count)
		    .setStageFlags(descriptor.shaderStages);
	}

	if (!bindings.empty()) {
		vk::DescriptorSetLayoutCreateInfo descriptorSetLayoutInfo;
		descriptorSetLayoutInfo.setBindingCount(bindings.size())
		    .setPBindings(bindings.data());

		descriptorSetLayout = device.dev->createDescriptorSetLayoutUnique(
		    descriptorSetLayoutInfo);
	}
}

void DescriptorSet::setupDescriptorWrites(
	Device &device,
    std::vector<vk::WriteDescriptorSet> &  descriptorWrites,
    std::vector<vk::DescriptorBufferInfo> &bufferInfos,
    std::vector<vk::DescriptorImageInfo> & imageInfos,
    std::vector<vk::WriteDescriptorSetAccelerationStructureNV> &accelInfos)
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

	for (const auto &descriptor : descriptors) {
		for (uint32_t i = 0; i < descriptorSets.size(); ++i) {
			vk::WriteDescriptorSet desc;
			desc.setDstSet(descriptorSets[i])
			    .setDstBinding(descriptor.binding)
			    .setDescriptorType(descriptor.type)
			    .setDescriptorCount(descriptor.count);

			uint32_t offset = descriptor.first + (descriptor.count * i);
			switch (descriptor.type) {
			case vk::DescriptorType::eUniformBuffer:
			case vk::DescriptorType::eStorageBuffer:
			{
				for (uint32_t j = 0; j < descriptor.count; ++j) {
					bufferInfos[offset + j]
						.setBuffer(bufferRefs[offset + j].vkbuffer)
						.setRange(bufferRefs[offset + j].size)
						.setOffset(0);
				}
				desc.setPBufferInfo(&bufferInfos[offset]);
				break;
			}
			case vk::DescriptorType::eAccelerationStructureNV: {
				for (size_t j = 0; j < descriptor.count; ++j) {
					accelInfos[offset + j]
						.setPAccelerationStructures(
							&accelerationStructures[offset + j])
						.setAccelerationStructureCount(1);
					if (j == 0)
						desc.setPNext(&accelInfos[offset]);
					else
						accelInfos[offset + j - 1].setPNext(&accelInfos[offset + j]);
				}
				break;
			}
			case vk::DescriptorType::eStorageImage: {
				for (size_t j = 0; j < descriptor.count; ++j) {
					imageInfos[offset + j]
					    .setSampler(sampler)
					    .setImageView(inputImages[offset + j])
					    .setImageLayout(
					        vk::ImageLayout::eGeneral);
				}
				desc.setPImageInfo(&imageInfos[offset]);
				break;
			}
			case vk::DescriptorType::eCombinedImageSampler: {
				for (size_t j = 0; j < descriptor.count; ++j) {
					imageInfos[offset + j]
					    .setSampler(sampler)
					    .setImageView(inputImages[offset + j])
					    .setImageLayout(
					        vk::ImageLayout::eShaderReadOnlyOptimal);
				}
				desc.setPImageInfo(&imageInfos[offset]);
				break;
			}
			default: break;
			}
			descriptorWrites.push_back(desc);
		}
	}
}

void DescriptorSet::setupDescriptorSets(Device &device)
{
	if (totalDescriptorSetBindings(this, device.swapchain.images.size()) == 0)
		return;
	std::vector<vk::DescriptorSetLayout> layouts(device.swapchain.images.size(),
	                                             *descriptorSetLayout);

	vk::DescriptorSetAllocateInfo allocInfo;
	allocInfo.setDescriptorPool(*device.descriptorPool)
	    .setDescriptorSetCount(uint32_t(device.swapchain.images.size()))
	    .setPSetLayouts(layouts.data());

	descriptorSets = device.dev->allocateDescriptorSets(allocInfo);

	unsigned descriptorWriteOffset = 0;
	std::vector<vk::WriteDescriptorSet> descriptorWrites;
	descriptorWrites.reserve(totalDescriptorSetBindings(this, 1));

	std::vector<vk::DescriptorImageInfo>  imageInfos(inputImages.size());
	std::vector<vk::DescriptorBufferInfo> bufferInfos(bufferRefs.size());
	std::vector<vk::WriteDescriptorSetAccelerationStructureNV> accelInfos(
	    accelerationStructures.size());

	setupDescriptorWrites(
	    device, descriptorWrites, bufferInfos, imageInfos, accelInfos);

	device.dev->updateDescriptorSets(
	    descriptorWrites.size(), descriptorWrites.data(), 0, nullptr);
}

void DescriptorSet::addTextureBinding(Device &                   device,
                                      std::vector<vk::ImageView> images,
                                      vk::ShaderStageFlags       shaderStages)
{
	auto cnt = images.size() / device.swapchain.images.size();
	device.combinedImageSamplerDescriptorCnt += cnt;

	descriptors.push_back({vk::DescriptorType::eCombinedImageSampler,
						   shaderStages,
	                       uint32_t(descriptors.size()),
	                       uint32_t(inputImages.size()),
	                       uint32_t(cnt)});

	for (const auto &img : images) inputImages.push_back(img);
}

void DescriptorSet::addStorageImageBinding(Device &                   device,
                                           std::vector<vk::ImageView> images,
                                           vk::ShaderStageFlags shaderStages)
{
	auto cnt = images.size() / device.swapchain.images.size();
	device.storageImageDescriptorCnt += cnt;

	descriptors.push_back({vk::DescriptorType::eStorageImage,
	                       shaderStages,
	                       uint32_t(descriptors.size()),
	                       uint32_t(inputImages.size()),
	                       uint32_t(cnt)});

	for (const auto &img : images) inputImages.push_back(img);
}

void DescriptorSet::addUniformBufferBinding(
    Device &                      device,
    const std::vector<BufferRef> &buffers,
    vk::ShaderStageFlags          shaderStages)
{
	size_t cnt = buffers.size() / device.swapchain.images.size();
	device.uboDescriptorCnt += cnt;
	descriptors.push_back({vk::DescriptorType::eUniformBuffer,
	                       shaderStages,
	                       uint32_t(descriptors.size()),
	                       uint32_t(bufferRefs.size()),
	                       uint32_t(cnt)});
	for (const auto &b : buffers) { bufferRefs.push_back(b); }
}

void DescriptorSet::addStorageBufferBinding(
    Device &                      device,
    const std::vector<BufferRef> &buffers,
    vk::ShaderStageFlags          shaderStages)
{
	size_t cnt = buffers.size() / device.swapchain.images.size();
	device.storageBufferDescriptorCnt += cnt;
	descriptors.push_back({vk::DescriptorType::eStorageBuffer,
						   shaderStages,
	                       uint32_t(descriptors.size()),
	                       uint32_t(bufferRefs.size()),
	                       uint32_t(cnt)});
	for (const auto &b : buffers) { bufferRefs.push_back(b); }
}

void DescriptorSet::addAccelerationStructureBinding(
    Device &                                        device,
    const std::vector<vk::AccelerationStructureNV> &accelStructs,
    vk::ShaderStageFlags                            shaderStages)
{
	size_t cnt = accelStructs.size() / device.swapchain.images.size();
	device.accelerationStructureDescriptorCnt += cnt;

	descriptors.push_back({vk::DescriptorType::eAccelerationStructureNV,
	                       shaderStages,
	                       uint32_t(descriptors.size()),
	                       uint32_t(accelerationStructures.size()),
	                       uint32_t(cnt)});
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

Pipeline::Pipeline(vk::Device device, vk::PipelineBindPoint bp) :
	device(device), bindPoint(bp)
{
}

Pipeline::Pipeline(Pipeline &&other) :
    device(other.device),
    pipelineLayout(std::move(other.pipelineLayout)),
    pipeline(other.pipeline),
    shaders(std::move(other.shaders)),
    pushConstants(std::move(other.pushConstants)),
    shaderStages(std::move(other.shaderStages)),
	bindPoint(other.bindPoint)
{
	other.pipeline = nullptr;
}

Pipeline::~Pipeline()
{
	device.destroyPipeline(pipeline);
}

Pipeline& Pipeline::operator=(Pipeline &&other)
{
    device = other.device;
    pipelineLayout = std::move(other.pipelineLayout);
    pipeline = other.pipeline;
    shaders = std::move(other.shaders);
    pushConstants = std::move(other.pushConstants);
    shaderStages = std::move(other.shaderStages);
	bindPoint = other.bindPoint;
	other.pipeline = nullptr;
	return *this;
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

void Pipeline::bind(vk::CommandBuffer cmd)
{
	cmd.bindPipeline(bindPoint, pipeline);
}

void Pipeline::addConstant(uint32_t size)
{
	uint32_t offset{0};
	if (!pushConstants.empty())
		offset = pushConstants.back().offset + pushConstants.back().size;

	vk::ShaderStageFlags shaderStage;
	using FlagBits = vk::ShaderStageFlagBits;
	switch (bindPoint) {
	case vk::PipelineBindPoint::eGraphics:
		shaderStage = vk::ShaderStageFlagBits::eAllGraphics;
		break;
	case vk::PipelineBindPoint::eCompute:
		shaderStage = vk::ShaderStageFlagBits::eCompute;
		break;
	case vk::PipelineBindPoint::eRayTracingNV:
		shaderStage = FlagBits::eRaygenNV | FlagBits::eClosestHitNV |
		              FlagBits::eMissNV | FlagBits::eAnyHitNV |
		              FlagBits::eIntersectionNV | FlagBits::eCallableNV;
		break;
	}
	pushConstants.push_back({shaderStage, offset, size});
}

void ComputePipeline::init(
    Device &device, std::vector<vk::DescriptorSetLayout> descriptorSetLayouts)
{
	Pipeline::init(device, descriptorSetLayouts);

	vk::ComputePipelineCreateInfo createInfo;
	createInfo.setStage(shaderStages[0]).setLayout(*pipelineLayout);
	pipeline = device.dev->createComputePipeline(vk::PipelineCache(), createInfo);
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
			shaderGroups.back()
			    .setGeneralShader(i)
			    .setClosestHitShader(VK_SHADER_UNUSED_NV)
			    .setAnyHitShader(VK_SHADER_UNUSED_NV)
			    .setIntersectionShader(VK_SHADER_UNUSED_NV);
		}
		if (shaderInfo.stages &
		    vk::ShaderStageFlags(vk::ShaderStageFlagBits::eMissNV)) {
			shaderGroups.back()
			    .setGeneralShader(i)
			    .setClosestHitShader(VK_SHADER_UNUSED_NV)
			    .setAnyHitShader(VK_SHADER_UNUSED_NV)
			    .setIntersectionShader(VK_SHADER_UNUSED_NV);
		}
		if (shaderInfo.stages &
		    vk::ShaderStageFlags(vk::ShaderStageFlagBits::eAnyHitNV)) {
			// TODO the anyhit shader could also be used in the context
			// of custom geometry (non-triangle based). Support custom
			// intersection kernels as well
			shaderGroups.back().setType(vk::RayTracingShaderGroupTypeNV::eTrianglesHitGroup)
				.setGeneralShader(VK_SHADER_UNUSED_NV)
				.setClosestHitShader(VK_SHADER_UNUSED_NV)
				.setAnyHitShader(i)
				.setIntersectionShader(VK_SHADER_UNUSED_NV);
		}
		if (shaderInfo.stages &
		    vk::ShaderStageFlags(vk::ShaderStageFlagBits::eClosestHitNV)) {
			// TODO the closesthit shader could also be used in the context
			// of custom geometry (non-triangle based). Support custom
			// intersection kernels as well
			shaderGroups.back().setType(vk::RayTracingShaderGroupTypeNV::eTrianglesHitGroup)
			    .setType(vk::RayTracingShaderGroupTypeNV::eTrianglesHitGroup)
				.setGeneralShader(VK_SHADER_UNUSED_NV)
				.setClosestHitShader(i)
				.setAnyHitShader(VK_SHADER_UNUSED_NV)
				.setIntersectionShader(VK_SHADER_UNUSED_NV);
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
	cmd.bindPipeline(bindPoint, pipeline);

	vk::Rect2D scissor;
	scissor.setExtent({width, height});
	vk::Viewport viewport{0, 0, float(width), float(height), 0.0f, 1.f};
	cmd.setViewport(0, {viewport});
	cmd.setScissor(0, {scissor});
}

void GraphicsPipeline::initRasterizer()
{
	rasterizer.setCullMode(vk::CullModeFlagBits::eNone)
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
	dynamicState.add(vk::DynamicState::eViewport);
	dynamicState.add(vk::DynamicState::eScissor);
	dynamicState.add(vk::DynamicState::eLineWidth);

	dynamicStateInfo.setDynamicStateCount(dynamicState.size())
	    .setPDynamicStates(dynamicState.begin());
}

void GraphicsPipeline::createGraphicsPipeline(vk::Device     device,
                                              vk::RenderPass renderPass)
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
