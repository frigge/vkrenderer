#include <unordered_map>
#include <string>
#include <vector>

#include "vulkan_include.h"

#include "glm_include.h"
#include <glm/gtc/matrix_transform.hpp>

#include "debug_helper.h"

#include "pipeline.h"

void ShaderModule::create(vk::Device device, Array<uint32_t> byteCode)
{
	vk::ShaderModuleCreateInfo shaderInfo;
	shaderInfo.setCodeSize(byteCode.size() * sizeof(uint32_t))
	    .setPCode(reinterpret_cast<uint32_t *>(byteCode.begin()));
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
	bindPoint(other.bindPoint),
    shaders(std::move(other.shaders)),
    pushConstants(std::move(other.pushConstants)),
    shaderStages(std::move(other.shaderStages))
{
	other.pipeline = nullptr;
}

Pipeline::~Pipeline()
{
	printf("destroyed pipeline\n");
	vkDestroyPipeline((VkDevice)device, (VkPipeline)pipeline, nullptr);
	// device.destroyPipeline(pipeline);
}

Pipeline& Pipeline::operator=(Pipeline &&other)
{
    device = other.device;
    pipelineLayout = std::move(other.pipelineLayout);
    pipeline = other.pipeline;
	bindPoint = other.bindPoint;
    shaders = std::move(other.shaders);
    pushConstants = std::move(other.pushConstants);
    shaderStages = std::move(other.shaderStages);

	other.pipeline = nullptr;
	return *this;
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
		    .setPPushConstantRanges(pushConstants.begin());

	pipelineLayout = device.dev.createPipelineLayoutUnique(pipelineLayoutInfo);

	for (auto &shader : shaders) {
		vk::PipelineShaderStageCreateInfo info;
		info.setStage(shader.stages)
		    .setModule(shader.module)
		    .setPName(shader.entry.data());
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

void ComputePipeline::init(
    Device &device, std::vector<vk::DescriptorSetLayout> descriptorSetLayouts)
{
	Pipeline::init(device, descriptorSetLayouts);

	vk::ComputePipelineCreateInfo createInfo;
	createInfo.setStage(shaderStages[0]).setLayout(*pipelineLayout);
	vkCreateComputePipelines(device.dev,
	                         vk::PipelineCache(),
	                         1,
	                         (VkComputePipelineCreateInfo *)&createInfo,
	                         nullptr,
	                         (VkPipeline*)&pipeline);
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
	    .setPStages(shaderStages.begin())
		.setMaxRecursionDepth(maxRecursionDepth)
		.setGroupCount(shaderGroups.size())
		.setPGroups(shaderGroups.data())
		.setLayout(*pipelineLayout);

	device.dldi.vkCreateRayTracingPipelinesNV(
	    device.dev,
	    vk::PipelineCache(),
	    1,
	    (VkRayTracingPipelineCreateInfoNV *)&createInfo,
	    nullptr,
	    (VkPipeline *)&pipeline);
}

void GraphicsPipeline::init(
    Device &                             device,
    vk::RenderPass                       renderPass,
    std::vector<vk::DescriptorSetLayout> descriptorSetLayouts,
    uint32_t                             width,
    uint32_t                             height,
    bool                                 depth)
{
	Pipeline::init(device, descriptorSetLayouts);

	initRasterizer();
	initMultisampling();
	initDepthTest(depth);
	initColorBlendAttachment();
	initDynamicState();
	initViewport(width, height);

	createGraphicsPipeline(device.dev, renderPass);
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
	inputAssembly.setTopology(vk::PrimitiveTopology::eTriangleList);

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
	if(scissors.empty() || viewports.empty()) {
		scissors.resize(1);
		viewports.resize(1);
		scissors[0].setExtent({width, height});
		viewports[0].setWidth(width).setHeight(height).setMaxDepth(1.f);
	}
	viewportState.setViewportCount(1)
	    .setPViewports(viewports.begin())
	    .setScissorCount(1)
	    .setPScissors(scissors.begin());
}

void GraphicsPipeline::bind(vk::CommandBuffer cmd,
                            uint32_t          width,
                            uint32_t          height)
{
	cmd.bindPipeline(bindPoint, pipeline);

	uint32_t viewportCount = numViewports ? numViewports : viewports.size() - viewportOffset;
	uint32_t scissorCount = numScissors ? numScissors : scissors.size() - scissorOffset;

    viewportState.setPViewports(viewports.begin() + viewportOffset);
    viewportState.setViewportCount(viewportCount);
    viewportState.setPScissors(scissors.begin() + scissorOffset);
    viewportState.setScissorCount(scissorCount);

    cmd.setViewport(0,  viewportCount, viewports.begin() + viewportOffset);
    cmd.setScissor(0, viewportCount, scissors.begin() + scissorOffset);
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
			.setDepthWriteEnable(VK_FALSE);
			// .setDepthCompareOp(vk::CompareOp::eAlways);
}

void GraphicsPipeline::initColorBlendAttachment()
{
	colorBlending.setAttachmentCount(colorBlendAttachments.size())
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
	    .setPStages(shaderStages.begin())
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

	vkCreateGraphicsPipelines(device,
	                          vk::PipelineCache(),
	                          1,
	                          (VkGraphicsPipelineCreateInfo *)&createInfo,
	                          nullptr,
	                          (VkPipeline *)&pipeline);
}
