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
		ctx.dev.destroyFence(element.fence);
		ctx.dev.freeCommandBuffers(ctx.commandPool, 1, &element.cmd);
		ctx.dev.destroySemaphore(element.waitSemaphore);
		ctx.dev.destroySemaphore(element.signalSemaphore);
	}
}

void Renderer::init()
{
	ctx.init();

	for (int i = 0; i < MAX_FRAMES_IN_FLIGHT; ++i) {
		submissionQueueElements.add({});
		auto &element           = submissionQueueElements.last();
		element.waitSemaphore   = ctx.dev.createSemaphore({});
		element.signalSemaphore = ctx.dev.createSemaphore({});
		element.fence =
		    ctx.dev.createFence({vk::FenceCreateFlagBits::eSignaled});

		vk::CommandBufferAllocateInfo allocInfo;
		allocInfo.setCommandBufferCount(1)
			.setCommandPool(ctx.commandPool)
			.setLevel(vk::CommandBufferLevel::ePrimary);
		ctx.dev.allocateCommandBuffers(&allocInfo, &element.cmd);
	}
}

void Renderer::resize()
{
	ctx.swapchain.setup(ctx);
}

vk::CommandBuffer Renderer::beginRecordCommandBuffer(uint32_t i)
{
	auto cmd = submissionQueueElements[i].cmd;
	cmd.begin({vk::CommandBufferUsageFlagBits::eOneTimeSubmit});
	return cmd;
}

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

void Renderer::present(uint32_t imageIndex)
{
	vk::PresentInfoKHR presentInfo;
	presentInfo.setWaitSemaphoreCount(1)
	    .setPWaitSemaphores(&submissionQueueElements[currentFrame].signalSemaphore)
	    .setSwapchainCount(1)
	    .setPSwapchains(&(*ctx.swapchain.swapchain))
	    .setPImageIndices(&imageIndex);
	try {
		ctx.presentQueue.presentKHR(presentInfo);
		// vkQueueWaitIdle((VkQueue)ctx.presentQueue);
	} catch (vk::OutOfDateKHRError &e) {
		ctx.resize();
	}

	currentFrame = (currentFrame + 1) % MAX_FRAMES_IN_FLIGHT;
}

void Renderer::draw(RenderQueueElement &queue, uint32_t imageIndex)
{
	auto cmd = beginRecordCommandBuffer(imageIndex);
	executeQueue(cmd, queue, imageIndex);
	cmd.end();

	try {
		auto &element = submissionQueueElements[currentFrame];
		ctx.submit({cmd,
		            element.waitSemaphore,
		            element.signalSemaphore,
		            element.fence});
	} catch (vk::OutOfDateKHRError &) {
		resize();
	}
}

void Renderer::waitForLastFrame()
{
	ctx.dev.waitForFences({submissionQueueElements[currentFrame].fence}, VK_TRUE, 1e9);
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
