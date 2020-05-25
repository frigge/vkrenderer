#include <unordered_map>
#include <string>
#include <vector>

#include "vulkan_include.h"

#include "glm_include.h"
#include <glm/gtc/matrix_transform.hpp>

#include "debug_helper.h"

#include "pipeline.h"

//@EXERCISE_METHOD XX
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

//@EXERCISE_METHOD 05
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

	pipelineLayout = device.dev.createPipelineLayoutUnique(pipelineLayoutInfo);

	for (auto &shader : shaders) {
		shaderStages.emplace_back();
		shaderStages.back()
		    .setStage(shader.stages)
		    .setModule(shader.module)
		    .setPName(shader.entry.data());
	}
}

//@EXERCISE_METHOD XX
void Pipeline::bind(vk::CommandBuffer cmd)
{
	cmd.bindPipeline(bindPoint, pipeline);
}

//@EXERCISE_METHOD XX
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

//@EXERCISE_METHOD XX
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
	    .setPStages(shaderStages.data())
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

//@EXERCISE_METHOD 05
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

//@EXERCISE_METHOD 05
void GraphicsPipeline::addVertexBinding(size_t stride)
{
	uint32_t binding = vertexBindingDescriptions.size();
	vertexBindingDescriptions.add(binding);
	auto &bindingDesc   = vertexBindingDescriptions.last();
	bindingDesc.setStride(stride);
}

//@EXERCISE_METHOD 05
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

//@EXERCISE_METHOD 05
void GraphicsPipeline::initInputAssembly()
{
	//TODO set the topology on the inputAssembly variable
	//(see GraphicsPipeline in lib/vkrenderer/pipeline.h)
	//@EXERCISE
	inputAssembly.setTopology(vk::PrimitiveTopology::eTriangleList);
	// <==

	//TODO set the vertex binding and attribute descriptions on the
	//vertexInputInfo stored in the GraphicsPipeline
	//@EXERCISE
	vertexInputInfo
	    .setVertexBindingDescriptionCount(
	        vertexBindingDescriptions.size())
	    .setVertexAttributeDescriptionCount(
	        vertexAttributeDescriptions.size())
	    .setPVertexBindingDescriptions(
	        vertexBindingDescriptions.begin())
	    .setPVertexAttributeDescriptions(
	        vertexAttributeDescriptions.begin());
	// <==
}

//@EXERCISE_METHOD 05
void GraphicsPipeline::initViewport(uint32_t width, uint32_t height)
{
	scissor.setExtent({width, height});
	viewport.setWidth(width).setHeight(height).setMaxDepth(1.f);
	viewportState.setViewportCount(1)
	    .setPViewports(&viewport)
	    .setScissorCount(1)
	    .setPScissors(&scissor);
}

//@EXERCISE_METHOD XX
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

//@EXERCISE_METHOD 05
void GraphicsPipeline::initRasterizer()
{
	rasterizer.setCullMode(vk::CullModeFlagBits::eNone)
	    .setFrontFace(vk::FrontFace::eCounterClockwise);
}

//@EXERCISE_METHOD 05
void GraphicsPipeline::initMultisampling()
{
	multisampling.setMinSampleShading(1);
}

//@EXERCISE_METHOD 05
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

//@EXERCISE_METHOD XX
void GraphicsPipeline::initColorBlendAttachment()
{
	colorBlending.setAttachmentCount(colorBlendAttachments.size())
	    .setPAttachments(colorBlendAttachments.data());
}

//@EXERCISE_METHOD XX
void GraphicsPipeline::initDynamicState()
{
	dynamicState.add(vk::DynamicState::eViewport);
	dynamicState.add(vk::DynamicState::eScissor);
	dynamicState.add(vk::DynamicState::eLineWidth);

	dynamicStateInfo.setDynamicStateCount(dynamicState.size())
	    .setPDynamicStates(dynamicState.begin());
}

//@EXERCISE_METHOD 05
void GraphicsPipeline::createGraphicsPipeline(vk::Device     device,
                                              vk::RenderPass renderPass)
{
	initInputAssembly();

	vk::GraphicsPipelineCreateInfo createInfo;

	//TODO fill the createInfo structure and create the graphics pipeline
	//@EXERCISE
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

	vkCreateGraphicsPipelines(device,
	                          vk::PipelineCache(),
	                          1,
	                          (VkGraphicsPipelineCreateInfo *)&createInfo,
	                          nullptr,
	                          (VkPipeline *)&pipeline);
	// <==
}
