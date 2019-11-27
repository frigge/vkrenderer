#pragma once

#include "renderpass.h"
#include "pipeline.h"
#include "assimploader.h"
#include "context.h"
#include "list.h"

struct Renderer
{
	void init();
	void resize();
	void reset();

	void draw(uint32_t idx);
	void executeQueue(vk::CommandBuffer      cmd,
	                  const Array<uint32_t> &queue,
	                  uint32_t               imageIndex);

	void setupCommandBuffers();
	vk::CommandBuffer beginRecordCommandBuffer(uint32_t i);
	void endRecordCommandBuffer(vk::CommandBuffer cmd);

	Device                               ctx;
	std::vector<RenderPass>              passes;
	std::vector<GraphicsPipeline>        graphicsPipelines;
	std::vector<ComputePipeline>         computePipelines;
	std::vector<RaytracingPipeline>      raytracingPipelines;
	std::vector<DescriptorSet>           descriptorSets;
	std::vector<ShaderModule>            shaderModules;
	std::vector<vk::UniqueCommandBuffer> commandBuffers;
	Array<uint32_t>                      queue;
};
