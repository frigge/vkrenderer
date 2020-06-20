#include <vector>
#include <string>
#include <chrono>

#include "vulkan_include.h"
#include "renderer.h"

Renderer::Renderer(const char **extensions, const size_t extCount) : 
	ctx(extensions, extCount) 
{
}

//@EXERCISE_METHOD 06
Renderer::~Renderer()
{
	ctx.dev.waitIdle();
	for (auto &element : submissionQueueElements) {
		ctx.dev.waitForFences({element.fence}, VK_TRUE, 1e9);
		ctx.dev.destroyFence(element.fence);
		//TODO free the primary command buffer stored in element
		//@EXERCISE
		ctx.dev.freeCommandBuffers(ctx.commandPool, 1, &element.cmd);
		//<==
		ctx.dev.destroySemaphore(element.waitSemaphore);
		ctx.dev.destroySemaphore(element.signalSemaphore);
	}
}

//@EXERCISE_METHOD 06
void Renderer::init()
{
	for (int i = 0; i < MAX_FRAMES_IN_FLIGHT; ++i) {
		submissionQueueElements.add({});
		auto &element           = submissionQueueElements.last();
		element.waitSemaphore   = ctx.dev.createSemaphore({});
		element.signalSemaphore = ctx.dev.createSemaphore({});
		element.fence =
		    ctx.dev.createFence({vk::FenceCreateFlagBits::eSignaled});

		vk::CommandBufferAllocateInfo allocInfo;
		//TODO allocate a primary command buffer (pool can be accessed from 'ctx')
		//@EXERCISE
		allocInfo.setCommandBufferCount(1)
			.setCommandPool(ctx.commandPool)
			.setLevel(vk::CommandBufferLevel::ePrimary);
		ctx.dev.allocateCommandBuffers(&allocInfo, &element.cmd);
		//<==
	}
}

//@EXERCISE_METHOD 06
vk::CommandBuffer Renderer::beginRecordCommandBuffer(uint32_t i)
{
	auto cmd = submissionQueueElements[i].cmd;
	//TODO begin recording the primary command buffer (we only submit
	//this once since we rerecord it each frame)
	//@EXERCISE
	cmd.begin({vk::CommandBufferUsageFlagBits::eOneTimeSubmit});
	//<==
	return cmd;
}

//@EXERCISE_METHOD 06
void Renderer::executeQueue(vk::CommandBuffer         cmd,
                            const RenderQueueElement &renderQueueElement,
                            uint32_t                  imageIndex)
{
	const auto *e = &renderQueueElement;
	do {
		if (e->enabled) {
			for (auto &passIdx : e->queue) {
				passes[passIdx].execute(cmd, imageIndex);
			}
		}
	} while (e = e->next);
}

//@EXERCISE_METHOD 06
void Renderer::present(uint32_t imageIndex)
{
	vk::PresentInfoKHR presentInfo;
	SubmissionQueueElement &queueElement = submissionQueueElements[currentFrame];

	//Here we present the rendered image to the screen. We have to
	//wait on the signalSemaphore on the current queueElement, which
	//will be signaled when the primary command buffer finished
	//executing.
	//TODO fill the presentInfo and present the current
	//swapchain image (swapchain can be queried from ctx.swapchain)
	//@EXERCISE
	presentInfo.setWaitSemaphoreCount(1)
	    .setPWaitSemaphores(&.signalSemaphore)
	    .setSwapchainCount(1)
	    .setPSwapchains(&(*ctx.swapchain.swapchain))
	    .setPImageIndices(&imageIndex);
	try {
		ctx.presentQueue.presentKHR(presentInfo);
	} catch (vk::OutOfDateKHRError &e) {
		ctx.resize();
	}
	//<==

	currentFrame = (currentFrame + 1) % MAX_FRAMES_IN_FLIGHT;
}

//@EXERCISE_METHOD 06
void Renderer::draw(RenderQueueElement &queue, uint32_t imageIndex)
{
	auto cmd = beginRecordCommandBuffer(imageIndex);
	executeQueue(cmd, queue, imageIndex);
	cmd.end();

	auto &element = submissionQueueElements[currentFrame];
	try {
		ctx.submit({cmd,
		            element.waitSemaphore,
		            element.signalSemaphore,
		            element.fence});
	} catch (vk::OutOfDateKHRError &) {
		ctx.resize();
	}
}

//@EXERCISE_METHOD 06
void Renderer::waitForLastFrame()
{
	ctx.dev.waitForFences({submissionQueueElements[currentFrame].fence}, VK_TRUE, 1e9);
	ctx.dev.resetFences({submissionQueueElements[currentFrame].fence});
}

//@EXERCISE_METHOD 06
uint32_t Renderer::prepareDraw()
{
	auto imageIndex = ctx.dev.acquireNextImageKHR(
	    *ctx.swapchain.swapchain,
	    ~0u,
	    submissionQueueElements[currentFrame].waitSemaphore,
	    nullptr);

	waitForLastFrame();
	return imageIndex.value;
}
