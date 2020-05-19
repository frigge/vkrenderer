#pragma once

#include "context.h"

#include "renderpass.h"
#include "descriptorset.h"
#include "pipeline.h"
#include "assimploader.h"
#include "list.h"

//TODO finish, not used as of now
struct SubmissionQueueElement
{
	vk::UniqueSemaphore semaphore;
	vk::UniqueFence fence;
};

struct RenderQueueElement
{
	Array<uint32_t>     queue;
	RenderQueueElement *next{nullptr};
	bool                enabled{true};
};

struct Renderer
{
	Renderer(const char **extensions, const size_t extCount);
	~Renderer();
	
	void init();
	void resize();
	void reset();

	void draw(uint32_t idx);
	void executeQueue(vk::CommandBuffer         cmd,
	                  const RenderQueueElement &queue,
	                  uint32_t                  imageIndex);

	void setupCommandBuffers();
	vk::CommandBuffer beginRecordCommandBuffer(uint32_t i);
	void endRecordCommandBuffer(vk::CommandBuffer cmd);

	void createSyncObjects();

	uint32_t prepareDraw();
	void     present(uint32_t imageIndex);

	void waitForLastFrame();

	Device                               ctx;
	std::vector<RenderPass>              passes;
	std::vector<GraphicsPipeline>        graphicsPipelines;
	std::vector<ComputePipeline>         computePipelines;
	std::vector<RaytracingPipeline>      raytracingPipelines;
	std::vector<DescriptorSet>           descriptorSets;
	std::vector<ShaderModule>            shaderModules;
	Array<vk::CommandBuffer>             commandBuffers;
	RenderQueueElement                   queue;

	std::vector<vk::UniqueSemaphore> imageAvailableSemaphore;
	std::vector<vk::UniqueSemaphore> renderFinishedSemaphore;

	std::vector<vk::UniqueFence> inFlightFences;

	const int MAX_FRAMES_IN_FLIGHT{2};

	uint32_t currentFrame{0};
	uint32_t nextImage{0};
};
