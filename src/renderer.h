#pragma once

#include "renderpass.h"
#include "pipeline.h"
#include "assimploader.h"
#include "context.h"

struct Renderer
{
	void init();
	void resize();
	void reset();

	void updateUniformBuffers(uint32_t idx);
	void draw(uint32_t idx);

	void setupCommandBuffers();
	vk::CommandBuffer beginRecordCommandBuffer(uint32_t i);
	void endRecordCommandBuffer(vk::CommandBuffer cmd);

	Device                               ctx;
	std::vector<RenderPass>              passes;
	std::vector<GraphicsPipeline>        pipelines;
	std::vector<DescriptorSet>           descriptorSets;
	std::vector<vk::UniqueCommandBuffer> commandBuffers;
};
