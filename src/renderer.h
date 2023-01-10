#pragma once

#include "context.h"

#include "assimploader.h"
#include "descriptorset.h"
#include "list.h"
#include "pipeline.h"
#include "renderpass.h"

struct RenderQueueElement
{
	Array<uint32_t>     queue;
	RenderQueueElement *next{nullptr};
	bool                enabled{true};
};

struct Renderer
{
	Renderer(Array<String>              &instanceExtensions,
	         vk::PhysicalDeviceFeatures &deviceFeatures);
	~Renderer();

	void init();

	bool draw(RenderQueueElement &queue);
	void executeQueue(vk::CommandBuffer cmd, const RenderQueueElement &queue);

	vk::CommandBuffer beginRecordCommandBuffer(uint32_t i);

	uint32_t prepareDraw();
	bool     present(uint32_t imageIndex);

	void waitForLastFrame();
	void waitIdle() const;

	Device ctx;

	Array<RenderPass>         passes;
	Array<GraphicsPipeline>   graphicsPipelines;
	Array<ComputePipeline>    computePipelines;
	Array<RaytracingPipeline> raytracingPipelines;
	Array<DescriptorSet>      descriptorSets;
	Array<ShaderModule>       shaderModules;

	Array<SubmissionQueueElement> submissionQueueElements;

	uint32_t currentFrame{0};

	static int MAX_FRAMES_IN_FLIGHT;
};
