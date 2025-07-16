

#include "glm_include.h"
#include <glm/gtc/matrix_transform.hpp>

#include "debug_helper.h"

#include "pipeline.h"

ShaderModule::ShaderModule(vk::Device device) :
	device(device)    
{
}

ShaderModule::ShaderModule(ShaderModule &&other) :
	device(other.device),
	module(other.module)
{
	other.device = nullptr;
	other.module = nullptr;
}

ShaderModule::~ShaderModule()
{
	if (module) device.destroyShaderModule(module);
}

ShaderModule &ShaderModule::operator=(ShaderModule &&other)
{
	device = other.device;
	module = other.module;

	other.device = nullptr;
	other.module = nullptr;

	return *this;
}

void ShaderModule::create(Array<uint32_t> byteCode)
{
	vk::ShaderModuleCreateInfo shaderInfo;
	shaderInfo.setCodeSize(byteCode.size() * sizeof(uint32_t))
	    .setPCode(reinterpret_cast<uint32_t *>(byteCode.begin()));
	module = device.createShaderModule(shaderInfo).value;
}

Pipeline::Pipeline(VulkanDevice &device, vk::PipelineBindPoint bp) :
	device(&device), bindPoint(bp)
{
}

Pipeline::Pipeline(Pipeline &&other) :
    device(other.device),
    pipelineLayout(other.pipelineLayout),
    pipeline(other.pipeline),
	bindPoint(other.bindPoint),
    shaders(std::move(other.shaders)),
    pushConstants(std::move(other.pushConstants)),
    shaderStages(std::move(other.shaderStages))
{
	other.pipeline = nullptr;
}

Pipeline::~Pipeline()
{
	if (pipeline) {
		vkDestroyPipeline((VkDevice)device->dev, (VkPipeline)pipeline, nullptr);
		vkDestroyPipelineLayout(
		    (VkDevice)device->dev, (VkPipelineLayout)pipelineLayout, nullptr);
	}
}

Pipeline& Pipeline::operator=(Pipeline &&other)
{
	device         = other.device;
	pipelineLayout = other.pipelineLayout;
	pipeline       = other.pipeline;
	bindPoint      = other.bindPoint;
	shaders        = std::move(other.shaders);
	pushConstants  = std::move(other.pushConstants);
	shaderStages   = std::move(other.shaderStages);

	other.pipeline = nullptr;
	return *this;
}

void Pipeline::init(Array<vk::DescriptorSetLayout> descriptorSetLayouts)
{
	vk::PipelineLayoutCreateInfo pipelineLayoutInfo;
	if (!descriptorSetLayouts.empty())
		pipelineLayoutInfo.setSetLayoutCount(descriptorSetLayouts.size())
		    .setPSetLayouts(descriptorSetLayouts.begin());

	if (!pushConstants.empty())
		pipelineLayoutInfo.setPushConstantRangeCount(pushConstants.size())
		    .setPPushConstantRanges(pushConstants.begin());

	pipelineLayout = device->dev.createPipelineLayout(pipelineLayoutInfo).value;

	for (auto &shader : shaders) {
		vk::PipelineShaderStageCreateInfo info;
		info.setStage(shader.stages)
		    .setModule(shader.module)
		    .setPName(shader.entry.begin());
		if (!shader.specializationMap.empty()) {
			shader.specializationInfo
			    .setMapEntryCount(shader.specializationMap.size())
			    .setPMapEntries(shader.specializationMap.begin());

			info.setPSpecializationInfo(
			    &shader.specializationInfo);
		}
		shaderStages.add(info);
	}
}

void Pipeline::bind(vk::CommandBuffer cmd)
{
	cmd.bindPipeline(bindPoint, pipeline);
}

void Pipeline::addPushConstant(uint32_t size, vk::ShaderStageFlags shaderStages)
{
	uint32_t offset{0};
	if (!pushConstants.empty())
		offset = pushConstants.last().offset + pushConstants.last().size;

	pushConstants.add({shaderStages, offset, size});
}

void ComputePipeline::init(Array<vk::DescriptorSetLayout> descriptorSetLayouts)
{
	Pipeline::init(descriptorSetLayouts);

	vk::ComputePipelineCreateInfo createInfo;
	createInfo.setStage(shaderStages[0]).setLayout(pipelineLayout);
	vkCreateComputePipelines(device->dev,
	                         vk::PipelineCache(),
	                         1,
	                         (VkComputePipelineCreateInfo *)&createInfo,
	                         nullptr,
	                         (VkPipeline*)&pipeline);
}

void RaytracingPipeline::init(Array<vk::DescriptorSetLayout> descriptorSetLayouts)
{
	Pipeline::init(descriptorSetLayouts);

	auto relevantStages = vk::ShaderStageFlagBits::eRaygenKHR |
	                      vk::ShaderStageFlagBits::eAnyHitKHR |
	                      vk::ShaderStageFlagBits::eClosestHitKHR |
	                      vk::ShaderStageFlagBits::eMissKHR;

	for (uint32_t i = 0; i < shaders.size(); ++i) {
		const auto &shaderInfo = shaders[i];
		if (!(shaderInfo.stages & relevantStages)) continue;
		shaderGroups.add({});
		if (shaderInfo.stages &
		    vk::ShaderStageFlags(vk::ShaderStageFlagBits::eRaygenKHR)) {
			shaderGroups.last()
			    .setGeneralShader(i)
			    .setClosestHitShader(VK_SHADER_UNUSED_KHR)
			    .setAnyHitShader(VK_SHADER_UNUSED_KHR)
			    .setIntersectionShader(VK_SHADER_UNUSED_KHR);
		}
		if (shaderInfo.stages &
		    vk::ShaderStageFlags(vk::ShaderStageFlagBits::eMissKHR)) {
			shaderGroups.last()
			    .setGeneralShader(i)
			    .setClosestHitShader(VK_SHADER_UNUSED_KHR)
			    .setAnyHitShader(VK_SHADER_UNUSED_KHR)
			    .setIntersectionShader(VK_SHADER_UNUSED_KHR);
		}
		if (shaderInfo.stages &
		    vk::ShaderStageFlags(vk::ShaderStageFlagBits::eAnyHitKHR)) {
			// TODO the anyhit shader could also be used in the context
			// of custom geometry (non-triangle based). Support custom
			// intersection kernels as well
			shaderGroups.last().setType(vk::RayTracingShaderGroupTypeKHR::eTrianglesHitGroup)
				.setGeneralShader(VK_SHADER_UNUSED_KHR)
				.setClosestHitShader(VK_SHADER_UNUSED_KHR)
				.setAnyHitShader(i)
				.setIntersectionShader(VK_SHADER_UNUSED_KHR);
		}
		if (shaderInfo.stages &
		    vk::ShaderStageFlags(vk::ShaderStageFlagBits::eClosestHitKHR)) {
			// TODO the closesthit shader could also be used in the context
			// of custom geometry (non-triangle based). Support custom
			// intersection kernels as well
			shaderGroups.last().setType(vk::RayTracingShaderGroupTypeKHR::eTrianglesHitGroup)
			    .setType(vk::RayTracingShaderGroupTypeKHR::eTrianglesHitGroup)
				.setGeneralShader(VK_SHADER_UNUSED_KHR)
				.setClosestHitShader(i)
				.setAnyHitShader(VK_SHADER_UNUSED_KHR)
				.setIntersectionShader(VK_SHADER_UNUSED_KHR);
		}
	}
	vk::RayTracingPipelineCreateInfoKHR createInfo;
	createInfo.setStageCount(shaderStages.size())
	    .setPStages(shaderStages.begin())
		.setMaxPipelineRayRecursionDepth(maxRecursionDepth)
		.setGroupCount(shaderGroups.size())
		.setPGroups(shaderGroups.begin())
		.setLayout(pipelineLayout);

	device->dldi.vkCreateRayTracingPipelinesKHR(
	    device->dev,
	    VK_NULL_HANDLE,
	    vk::PipelineCache(),
	    1,
	    (VkRayTracingPipelineCreateInfoKHR *)&createInfo,
	    nullptr,
	    (VkPipeline *)&pipeline);
}

void RaytracingPipeline::traceRays(vk::CommandBuffer cmd,
                                   Buffer           &table,
                                   uint32_t          width,
                                   uint32_t          height,
                                   uint32_t          depth)
{
	size_t size      = table.ref.size;
	size_t stride    = size / shaders.size();
	auto   tableAddr = table.address(device->dev);

	VkStridedDeviceAddressRegionKHR raygenRegion   = {tableAddr, stride, stride};
	VkStridedDeviceAddressRegionKHR missRegion     = {tableAddr + missShaderOffset, stride, stride};
	VkStridedDeviceAddressRegionKHR hitRegion      = {tableAddr + hitShaderOffset, stride, stride};
	VkStridedDeviceAddressRegionKHR callableRegion = {};

	device->dldi.vkCmdTraceRaysKHR(cmd,
	                           &raygenRegion,
	                           &missRegion,
	                           &hitRegion,
	                           &callableRegion,
	                           width,
	                           height,
	                           1);
}

void GraphicsPipeline::init(vk::RenderPass                 renderPass,
                            Array<vk::DescriptorSetLayout> descriptorSetLayouts,
                            uint32_t                       width,
                            uint32_t                       height,
                            bool                           depth)
{
	Pipeline::init(descriptorSetLayouts);

	initRasterizer();
	initMultisampling();
	initDepthTest(depth);
	initColorBlendAttachment();
	initDynamicState();
	initViewport(width, height);

	createGraphicsPipeline(renderPass);
}

void GraphicsPipeline::addVertexBinding(uint32_t stride)
{
	uint32_t binding = vertexBindingDescriptions.size();
	vertexBindingDescriptions.add({binding, stride});
}

void GraphicsPipeline::addVertexAttribute(uint32_t binding, vk::Format format, size_t offset)
{
	uint32_t location = vertexAttributeDescriptions.size();
	vertexAttributeDescriptions.add({});
	auto &attributeDesc = vertexAttributeDescriptions.last();
	attributeDesc.setBinding(binding)
	    .setLocation(location)
	    .setFormat(format)
	    .setOffset(offset);
}

void GraphicsPipeline::initInputAssembly()
{
	vertexInputInfo
	    .setVertexBindingDescriptionCount(
	        vertexBindingDescriptions.size())
	    .setVertexAttributeDescriptionCount(
	        vertexAttributeDescriptions.size())
	    .setPVertexBindingDescriptions(
	        vertexBindingDescriptions.begin())
	    .setPVertexAttributeDescriptions(
	        vertexAttributeDescriptions.begin());
}

void GraphicsPipeline::initViewport(uint32_t width, uint32_t height)
{
	scissors[0].setExtent({width, height});
	viewports[0].setWidth(width).setHeight(height).setMaxDepth(1.f);
	viewportState.setViewportCount(1)
	    .setPViewports(viewports)
	    .setScissorCount(1)
	    .setPScissors(scissors);
}

void GraphicsPipeline::bind(vk::CommandBuffer cmd)
{
	cmd.bindPipeline(bindPoint, pipeline);
	cmd.setViewport(0, viewportCnt, viewports);
	cmd.setScissor(0, viewportCnt, scissors);
}

void GraphicsPipeline::initRasterizer()
{
	rasterizer.setFrontFace(vk::FrontFace::eCounterClockwise)
	    .setRasterizerDiscardEnable(false);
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
			.setDepthWriteEnable(VK_FALSE);
			// .setDepthCompareOp(vk::CompareOp::eAlways);
}

void GraphicsPipeline::initColorBlendAttachment()
{
	colorBlending.setAttachmentCount(colorBlendAttachments.size())
	    .setPAttachments(colorBlendAttachments.begin());
}

void GraphicsPipeline::initDynamicState()
{
	dynamicState.add(vk::DynamicState::eViewport);
	dynamicState.add(vk::DynamicState::eScissor);

	dynamicStateInfo.setDynamicStateCount(dynamicState.size())
	    .setPDynamicStates(dynamicState.begin());
}

void GraphicsPipeline::createGraphicsPipeline(vk::RenderPass renderPass)
{
	initInputAssembly();

	vk::GraphicsPipelineCreateInfo createInfo;

	createInfo.setStageCount(shaderStages.size())
	    .setPStages(shaderStages.begin())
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

	vkCreateGraphicsPipelines(device->dev,
	                          vk::PipelineCache(),
	                          1,
	                          (VkGraphicsPipelineCreateInfo *)&createInfo,
	                          nullptr,
	                          (VkPipeline *)&pipeline);
}
