#include <unordered_map>
#include <string>
#include <vector>

#include "vulkan_include.h"

#include "glm_include.h"
#include <glm/gtc/matrix_transform.hpp>

#include "debug_helper.h"

#include "pipeline.h"

//@EXERCISE_METHOD 05
void ShaderModule::create(vk::Device device, Array<uint32_t> byteCode)
{
	//TODO create a shadermodule and store it in "module" (see
	//GraphicsPipeline in lib/vkrenderer/pipeline.h)
	//@EXERCISE
	vk::ShaderModuleCreateInfo shaderInfo;
	shaderInfo.setCodeSize(byteCode.size() * sizeof(uint32_t))
	    .setPCode(reinterpret_cast<uint32_t *>(byteCode.begin()));
	module = device.createShaderModuleUnique(shaderInfo);
	// <==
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

//@EXERCISE_METHOD 05
void Pipeline::init(Device &                             device,
                    std::vector<vk::DescriptorSetLayout> descriptorSetLayouts)
{
	vk::PipelineLayoutCreateInfo pipelineLayoutInfo;
	//TODO fill the pipelineLayoutInfo with descriptorSetLayouts and pushConstants
	//@EXERCISE
	if (!descriptorSetLayouts.empty())
		pipelineLayoutInfo.setSetLayoutCount(descriptorSetLayouts.size())
		    .setPSetLayouts(descriptorSetLayouts.data());

	if (!pushConstants.empty())
		pipelineLayoutInfo.setPushConstantRangeCount(pushConstants.size())
		    .setPPushConstantRanges(pushConstants.begin());

	pipelineLayout = device.dev.createPipelineLayoutUnique(pipelineLayoutInfo);
	// <==

	//TODO fill the 'shaderStages' vector. You can assume that all
	//necessary info is present in the 'shaders' vector.
	//@EXERCISE
	for (auto &shader : shaders) {
		shaderStages.add(vk::PipelineShaderStageCreateInfo()
		                     .setStage(shader.stages)
		                     .setModule(shader.module)
		                     .setPName(shader.entry.data()));
		if (!shader.specializationMap.empty()) {
			shader.specializationInfo
			    .setMapEntryCount(shader.specializationMap.size())
			    .setPMapEntries(shader.specializationMap.begin());
			shaderStages.last().setPSpecializationInfo(
			    &shader.specializationInfo);
		}
	}
	//<==
}

//@EXERCISE_METHOD 06
void Pipeline::bind(vk::CommandBuffer cmd)
{
	//TODO bind the pipeline to the given bindPoint (see pipeline.h)
	//@EXERCISE
	cmd.bindPipeline(bindPoint, pipeline);
	//<==
}

//@EXERCISE_METHOD 07
//These are pushConstants; PushConstants are designed to change small
//values often. You set them with "vkCmdPushConstants". Any particular
//types are not part of the interface. It is all just bytes. As with
//most other things in vulkan, it is up to you to provide meaningful
//data and interpret it correctly in the shader. Note that only very
//little memory is provided for these operations, usually in the range
//of ~256 bytes !!. To use it, you have to specify the offset and size
//into this range for each shader stage you want to use a push
//constant in.
void Pipeline::addPushConstant(uint32_t size, vk::ShaderStageFlags shaderStages)
{
	uint32_t offset{0};
	//TODO if there are elements in the pushConstants Array, compute
	//the correct offset by looking at the offset and the size of the last element.
	//@EXERCISE
	if (!pushConstants.empty())
		offset = pushConstants.last().offset + pushConstants.last().size;
	//<==

	//TODO add a vk::PushConstantRange to the pushConstants Array.
	//@EXERCISE
	pushConstants.add({shaderStages, offset, size});
	//<==
}

//@EXERCISE_METHOD 05
void ComputePipeline::init(
    Device &device, std::vector<vk::DescriptorSetLayout> descriptorSetLayouts)
{
	Pipeline::init(device, descriptorSetLayouts);

	vk::ComputePipelineCreateInfo createInfo;
	//TODO fill the createInfo and create the compute pipeline (note,
	//compute pipelines assume only one shaderStage)
	//@EXERCISE
	createInfo.setStage(shaderStages[0]).setLayout(*pipelineLayout);
	vkCreateComputePipelines(device.dev,
	                         vk::PipelineCache(),
	                         1,
	                         (VkComputePipelineCreateInfo *)&createInfo,
	                         nullptr,
	                         (VkPipeline*)&pipeline);
	// <==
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
void GraphicsPipeline::addVertexBinding(uint32_t stride)
{
	//TODO add a new vertex binding to 'vertexBindingDescriptions'
	//set the binding to a homogeneously increasing value (and the stride to ... well ... ;))
	//@EXERCISE
	uint32_t binding = vertexBindingDescriptions.size();
	vertexBindingDescriptions.add({binding, stride});
	// <==
}

//@EXERCISE_METHOD 05
void GraphicsPipeline::addVertexAttribute(uint32_t binding, vk::Format format, size_t offset)
{
	//TODO add a vertex attribute to
	//'vertexAttributeDescriptions'. Set the location similar to the
	//binding above (and the rest ...)
	//@EXERCISE
	uint32_t location = vertexAttributeDescriptions.size();
	vertexAttributeDescriptions.add({});
	auto &attributeDesc = vertexAttributeDescriptions.last();
	attributeDesc.setBinding(binding)
	    .setLocation(location)
	    .setFormat(format)
	    .setOffset(offset);
	// <==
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
	//vertexInputInfo stored in the GraphicsPipeline (vertexInputInfo)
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
	//TODO configure the scissor and viewport state (scissor,
	//viewport, viewportState in /lib/vkrenderer/pipeline.h)
	//@EXERCISE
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
	// <==
}

//@EXERCISE_METHOD 06
void GraphicsPipeline::bind(vk::CommandBuffer cmd,
                            uint32_t          width,
                            uint32_t          height)
{
	//TODO bind the pipeline to the correct bindPoint
	//@EXERCISE
	cmd.bindPipeline(bindPoint, pipeline);
	// <==

	// TODO Update ViewportState to match current set
	uint32_t viewportCount = numViewports ? numViewports : viewports.size() - viewportOffset;
	uint32_t scissorCount = numScissors ? numScissors : scissors.size() - scissorOffset;

    viewportState.setPViewports(viewports.begin() + viewportOffset);
    viewportState.setViewportCount(viewportCount);
    viewportState.setPScissors(scissors.begin() + scissorOffset);
    viewportState.setScissorCount(scissorCount);

	//TODO set the viewport and the scissor for this command buffer
	//@EXERCISE
    cmd.setViewport(0,  viewportCount, viewports.begin() + viewportOffset);
    cmd.setScissor(0, viewportCount, scissors.begin() + scissorOffset);
	// <==
}

//@EXERCISE_METHOD 05
void GraphicsPipeline::initRasterizer()
{
	//TODO configure the 'rasterizer' variable (see /lib/vkrenderer/pipeline.h)
	//@EXERCISE
	rasterizer.setCullMode(vk::CullModeFlagBits::eNone)
	    .setFrontFace(vk::FrontFace::eCounterClockwise);
	// <==
}

//@EXERCISE_METHOD 05
void GraphicsPipeline::initMultisampling()
{
	//TODO set the min sample shading
	//@EXERCISE
	multisampling.setMinSampleShading(1);
	// <==
}

//@EXERCISE_METHOD 05
void GraphicsPipeline::initDepthTest(bool depth)
{
	//TODO (maybe) enable the depth test
	//@EXERCISE
	if (depth)
		depthTest.setDepthTestEnable(VK_TRUE)
			.setDepthWriteEnable(VK_TRUE)
			.setDepthCompareOp(vk::CompareOp::eLess);
	else
		depthTest.setDepthTestEnable(VK_FALSE)
			.setDepthWriteEnable(VK_FALSE);
			// .setDepthCompareOp(vk::CompareOp::eAlways);
	// <==
}

//@EXERCISE_METHOD 05
void GraphicsPipeline::initColorBlendAttachment()
{
	//TODO configure blending (see colorBlending in /lib/vkrenderer/pipeline.h)
	//@EXERCISE
	colorBlending.setAttachmentCount(colorBlendAttachments.size())
	    .setPAttachments(colorBlendAttachments.data());
	// <==
}

//@EXERCISE_METHOD 05
void GraphicsPipeline::initDynamicState()
{
	//Most pipeline parameters are static, meaning that if you want to
	//change them you have to create a new pipeline. You can however
	//specify that some of them are dynamic, i.e. that they can be set
	//when the command buffer is recorded.

	//TODO specify that viewport, scissor and linewidth can be set
	//dynamically. (dynamicState, dynamicStateInfo in /lib/vkrenderer/pipeline.h)
	//@EXERCISE
	dynamicState.add(vk::DynamicState::eViewport);
	dynamicState.add(vk::DynamicState::eScissor);
	dynamicState.add(vk::DynamicState::eLineWidth);

	dynamicStateInfo.setDynamicStateCount(dynamicState.size())
	    .setPDynamicStates(dynamicState.begin());
	// <==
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
	// <==
}
