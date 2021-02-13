#pragma once

#include "context.h"

#include "renderpass.h"
#include "descriptorset.h"
#include "pipeline.h"
#include "assimploader.h"
#include "list.h"

struct RenderQueueElement
{
	Array<uint32_t>     queue;
	RenderQueueElement *next{nullptr};
	bool                enabled{true};
};

struct Renderer
{
	Renderer(const char **extensions, const size_t extCount);
	Renderer(Array<String> const &                  instanceExtensions,
	         Array<get_device_extensions_fn> const &deviceExtensionsCallbacks);
	~Renderer();
	
	void init();
	void resize();

	void draw(RenderQueueElement &queue);
	void executeQueue(vk::CommandBuffer         cmd,
	                  const RenderQueueElement &queue);

	vk::CommandBuffer beginRecordCommandBuffer(uint32_t i);

	uint32_t prepareDraw();
	void     present(uint32_t imageIndex);

	void waitForLastFrame();

	Device ctx;

	Array<RenderPass>         passes;
	Array<GraphicsPipeline>   graphicsPipelines;
	Array<ComputePipeline>    computePipelines;
	Array<RaytracingPipeline> raytracingPipelines;
	Array<DescriptorSet>      descriptorSets;
	Array<ShaderModule>       shaderModules;

	Array<SubmissionQueueElement> submissionQueueElements;

	static const int MAX_FRAMES_IN_FLIGHT{2};
	uint32_t currentFrame{0};
};
