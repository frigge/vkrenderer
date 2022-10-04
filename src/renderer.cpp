#include <vector>
#include <string>
#include <chrono>

#include "renderer.h"
#include "vulkan_include.h"

int Renderer::MAX_FRAMES_IN_FLIGHT = 2;

Renderer::Renderer(Array<String>              &instanceExtensions,
                   vk::PhysicalDeviceFeatures &deviceFeatures) :
    ctx(instanceExtensions, deviceFeatures)
{
}

Renderer::~Renderer()
{
	ctx.dev.waitIdle();
	for (auto &element : submissionQueueElements) {
		ctx.dev.waitForFences({element.fence}, VK_TRUE, 1e9);
		vkDestroyFence((VkDevice)ctx.dev, (VkFence)element.fence, nullptr);
		// ctx.dev.destroyFence(element.fence);
		vkDestroySemaphore(
		    (VkDevice)ctx.dev, (VkSemaphore)element.waitSemaphore, nullptr);
		vkDestroySemaphore(
		    (VkDevice)ctx.dev, (VkSemaphore)element.signalSemaphore, nullptr);
		// ctx.dev.destroySemaphore(element.waitSemaphore);
		// ctx.dev.destroySemaphore(element.signalSemaphore);
	}
}

void Renderer::init()
{
	MAX_FRAMES_IN_FLIGHT =
	    std::min(MAX_FRAMES_IN_FLIGHT, int(ctx.swapchain.images.size()));
	for (int i = 0; i < MAX_FRAMES_IN_FLIGHT; ++i) {
		submissionQueueElements.add({});
		auto &element = submissionQueueElements.last();

		VkSemaphoreCreateInfo createInfo = {};
		createInfo.sType = VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO;
		vkCreateSemaphore((VkDevice)ctx.dev,
		                  &createInfo,
		                  nullptr,
		                  (VkSemaphore *)&element.waitSemaphore);
		vkCreateSemaphore((VkDevice)ctx.dev,
		                  &createInfo,
		                  nullptr,
		                  (VkSemaphore *)&element.signalSemaphore);
		VkFenceCreateInfo fenceCreateInfo = {};
		fenceCreateInfo.sType             = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO;
		fenceCreateInfo.flags             = VK_FENCE_CREATE_SIGNALED_BIT;
		vkCreateFence((VkDevice)ctx.dev,
		              &fenceCreateInfo,
		              nullptr,
		              (VkFence *)&element.fence);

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
				// TODO move layout transitions to RenderQueueElement
				// and record them here
				passes[passIdx].execute(cmd, currentFrame);
			}
		}
	} while ((e = e->next));
}

void resize(Renderer *renderer) { renderer->ctx.resize(); }

bool Renderer::present(uint32_t imageIndex)
{
	vk::PresentInfoKHR      presentInfo;
	SubmissionQueueElement &queueElement =
	    submissionQueueElements[currentFrame];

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
	CHECK_VK_ERROR(cmd.end());

	auto &element = submissionQueueElements[currentFrame];
	if (!ctx.submit(element)) {
		resize(this);
		return false;
	}
	return true;
}

void Renderer::waitForLastFrame()
{
	auto status = vkGetFenceStatus(
	    ctx.dev, (VkFence)submissionQueueElements[currentFrame].fence);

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
			exit(EXIT_FAILURE);
		}
	}

	status = vkGetFenceStatus(
	    ctx.dev, (VkFence)submissionQueueElements[currentFrame].fence);

	ctx.dev.resetFences({submissionQueueElements[currentFrame].fence});
}

uint32_t Renderer::prepareDraw()
{
	uint32_t imageIndex = 2;
	while (imageIndex > 1) {
		imageIndex =
		    ctx.dev
		        .acquireNextImageKHR(
		            *ctx.swapchain.swapchain,
		            ~0u,
		            submissionQueueElements[currentFrame].waitSemaphore,
		            nullptr)
		        .value;
	}

	waitForLastFrame();
	return imageIndex;
}

void Renderer::waitIdle() { ctx.waitIdle(); }
