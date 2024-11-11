#include <chrono>
#include "debug_helper.h"
#include "vulkan_include.h"

#include "renderer.h"

int Renderer::MAX_FRAMES_IN_FLIGHT = 2;

Renderer::Renderer(const Array<const char *> &instanceExtensions,
                   uint32_t                   preferredDeviceIdx) :
    ctx(instanceExtensions, preferredDeviceIdx)
{
    dbout(ctx.surfaces);
}

Renderer::~Renderer()
{
	waitIdle();
	for (auto &element : submissionQueueElements) {
		submission_queue_destroy(ctx.dev, element);
	}
}

void Renderer::init()
{
	int max_image_count = 1;
	for (auto &swapchain : ctx.swapchains) {
		currentSwapchainImages.add(0);
		max_image_count = std::max(max_image_count, int(swapchain.images.size()));
	}
	MAX_FRAMES_IN_FLIGHT = std::min(MAX_FRAMES_IN_FLIGHT, max_image_count);

	for (int frame = 0; frame < MAX_FRAMES_IN_FLIGHT; ++frame) {
		submissionQueueElements.add({});
		auto &element = submissionQueueElements.last();

		submission_queue_create(
		    ctx.dev, ctx.commandPool, element, ctx.swapchains.size());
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
				// TODO move layout transitions to RenderQueueElement
				// and record them here
				passes[passIdx].execute(cmd);
			}
		}
	} while ((e = e->next));
}

void Renderer::nextFrame()
{
	currentFrame = (currentFrame + 1) % MAX_FRAMES_IN_FLIGHT;
}

bool Renderer::present(uint32_t i)
{
	vk::PresentInfoKHR      presentInfo;
	SubmissionQueueElement &queueElement =
	    submissionQueueElements[currentFrame];

	presentInfo.setWaitSemaphoreCount(1)
	    .setPWaitSemaphores(&queueElement.signalSemaphores[i])
	    .setSwapchainCount(1)
	    .setPSwapchains(&*ctx.swapchains[i].swapchain)
	    .setPImageIndices(&currentSwapchainImages[i]);

	if (vkQueuePresentKHR(ctx.queue.queue,
	                      (const VkPresentInfoKHR *)&presentInfo) !=
	    VK_SUCCESS) {
		ctx.swapchains[i].reset();
		ctx.swapchains[i].setup(ctx, i);
		return false;
	}
	return true;
}

void Renderer::draw(const RenderQueueElement &queue)
{
	auto cmd = beginRecordCommandBuffer(currentFrame);
	executeQueue(cmd, queue);
	CHECK_VK_ERROR(cmd.end());

	auto &element = submissionQueueElements[currentFrame];
	for (auto &swapchain : ctx.swapchains) { swapchain.waitForImage(); }
	ctx.submit(element);
}

uint32_t Renderer::addPass(const String &name, bool isGraphicsPass)
{
	uint32_t idx = passes.size();
	passes.add(RenderPass(name.begin(), isGraphicsPass, this));

	return idx;
}

void Renderer::waitForLastFrame()
{
	// 1 second should be plenty. But just in case we have a very slow
	// shader, try not to crash directly
	VkResult res;
	while ((res = vkWaitForFences(
	            ctx.dev,
	            1,
	            (VkFence *)&submissionQueueElements[currentFrame].fence,
	            VK_TRUE,
	            1e10)) != VK_SUCCESS) {
		if (res == VK_ERROR_DEVICE_LOST) {
			fprintf(stderr,
			        "ERROR: waitForFence returned VK_ERROR_DEVICE_LOST\n");
			assert(false);
			exit(EXIT_FAILURE);
		}
	}

	ctx.dev.resetFences({submissionQueueElements[currentFrame].fence});
}

uint32_t Renderer::prepareDraw(uint32_t i)
{
	currentSwapchainImages[i] = ctx.swapchains[i].nextImage();
	return currentSwapchainImages[i];
}

void Renderer::waitIdle() const { ctx.waitIdle(); }
