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
	Renderer(const Array<const char *> &instanceExtensions,
	         uint32_t                   preferredDeviceIdx = 0);
	~Renderer();

	void init();

	void draw(const RenderQueueElement &queue);
	void executeQueue(vk::CommandBuffer cmd, const RenderQueueElement &queue);
	void nextFrame();

	vk::CommandBuffer beginRecordCommandBuffer(uint32_t i);

	uint32_t prepareDraw(uint32_t i);
	bool     present(uint32_t i);

	void waitForLastFrame();
	void waitIdle() const;

	uint32_t addPass(const String &name, bool isGraphicsPass);

	Device ctx;

	Array<RenderPass>         passes;
	Array<GraphicsPipeline>   graphicsPipelines;
	Array<ComputePipeline>    computePipelines;
	Array<RaytracingPipeline> raytracingPipelines;
	Array<DescriptorSet>      descriptorSets;
	Array<ShaderModule>       shaderModules;

	Array<SubmissionQueueElement> submissionQueueElements;

	//TODO: renderer should hold all the resources as well, so that
	//the RenderGraph really only configures the renderer

	uint32_t currentFrame{0};

	static int              MAX_FRAMES_IN_FLIGHT;
	Array<Array<vk::Fence>> inFlightFences;
	Array<uint32_t>         currentSwapchainImages;
};
