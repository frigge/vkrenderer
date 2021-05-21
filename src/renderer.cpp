#include <vector>
#include <string>
#include <chrono>

#include "vulkan_include.h"
#include "renderer.h"

Renderer::Renderer(const char **extensions, const size_t extCount) : 
	ctx(extensions, extCount) 
{
}

Renderer::~Renderer()
{
	ctx.dev.waitIdle();
	for (auto &element : submissionQueueElements) {
		ctx.dev.waitForFences({element.fence}, VK_TRUE, 1e9);
		vkDestroyFence((VkDevice)ctx.dev, (VkFence)element.fence, nullptr);
		// ctx.dev.destroyFence(element.fence);
		vkDestroySemaphore((VkDevice)ctx.dev, (VkSemaphore)element.waitSemaphore, nullptr);
		vkDestroySemaphore((VkDevice)ctx.dev, (VkSemaphore)element.signalSemaphore, nullptr);
		// ctx.dev.destroySemaphore(element.waitSemaphore);
		// ctx.dev.destroySemaphore(element.signalSemaphore);
	}
}

void Renderer::init()
{
	for (int i = 0; i < MAX_FRAMES_IN_FLIGHT; ++i) {
		submissionQueueElements.add({});
		auto &element           = submissionQueueElements.last();
		element.waitSemaphore   = ctx.dev.createSemaphore({});
		element.signalSemaphore = ctx.dev.createSemaphore({});
		element.fence =
		    ctx.dev.createFence({vk::FenceCreateFlagBits::eSignaled});

		element.cmd =
		    CommandBuffer(ctx.dev, ctx.commandPool, ctx.graphicsQueue);
	}
}

vk::CommandBuffer Renderer::beginRecordCommandBuffer(uint32_t i)
{
	auto &cmd = submissionQueueElements[i].cmd;
	cmd.begin();
	return cmd.cmd;
}

void Renderer::executeQueue(vk::CommandBuffer         cmd,
                            const RenderQueueElement &renderQueueElement)
{
	const auto *e = &renderQueueElement;
	do {
		if (e->enabled) {
			for (auto &passIdx : e->queue) {
				//TODO move layout transitions to RenderQueueElement
				//and record them here
				passes[passIdx].execute(cmd, currentFrame);
			}
		}
	} while (e = e->next);
}

void resize(Renderer *renderer)
{
	renderer->ctx.resize();
}

bool Renderer::present(uint32_t imageIndex)
{
	vk::PresentInfoKHR presentInfo;
	SubmissionQueueElement &queueElement = submissionQueueElements[currentFrame];

	presentInfo.setWaitSemaphoreCount(1)
	    .setPWaitSemaphores(&queueElement.signalSemaphore)
	    .setSwapchainCount(1)
	    .setPSwapchains(&(*ctx.swapchain.swapchain))
	    .setPImageIndices(&imageIndex);

	if (vkQueuePresentKHR(ctx.presentQueue,
	                      (const VkPresentInfoKHR *)&presentInfo) !=
	    VK_SUCCESS) {
		resize(this);
		return false;
	}

	currentFrame = (currentFrame + 1) % MAX_FRAMES_IN_FLIGHT;
	return true;
}

bool Renderer::draw(RenderQueueElement &queue)
{
	auto cmd = beginRecordCommandBuffer(currentFrame);
	executeQueue(cmd, queue);
	cmd.end();

	auto &element = submissionQueueElements[currentFrame];
	if (!ctx.submit(element)) {
		resize(this);
		return false;
	}
	return true;
}

void Renderer::waitForLastFrame()
{
	//1 second should be plenty. But just in case we have a very slow
	//shader, try not to crash directly
	while (
	    vkWaitForFences(ctx.dev,
	                    1,
	                    (VkFence *)&submissionQueueElements[currentFrame].fence,
	                    VK_TRUE,
	                    1e9) == VK_TIMEOUT)
		;
	ctx.dev.resetFences({submissionQueueElements[currentFrame].fence});
}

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
