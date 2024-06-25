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
		CHECK_VK_ERROR(ctx.dev.waitForFences({element.fence}, VK_TRUE, 1e9));
		vkDestroyFence((VkDevice)ctx.dev, (VkFence)element.fence, nullptr);
		// ctx.dev.destroyFence(element.fence);
        for (int i = 0; i < ctx.swapchains.size(); ++i) {
			vkDestroySemaphore((VkDevice)ctx.dev,
			                   (VkSemaphore)element.signalSemaphores[i],
			                   nullptr);
		}
		// ctx.dev.destroySemaphore(element.waitSemaphore);
		// ctx.dev.destroySemaphore(element.signalSemaphore);
	}

	for (auto &fences : inFlightFences) {
		for (vk::Fence &fence : fences) { ctx.dev.destroyFence(fence); }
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

	inFlightFences.resize(ctx.swapchains.size());

	for (int frame = 0; frame < MAX_FRAMES_IN_FLIGHT; ++frame) {
		submissionQueueElements.add({});
		auto &element = submissionQueueElements.last();

		VkSemaphoreCreateInfo createInfo = {};
		createInfo.sType = VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO;
		for (int i = 0; i < ctx.swapchains.size(); ++i) {
            element.signalSemaphores.add({});
			vkCreateSemaphore((VkDevice)ctx.dev,
			                  &createInfo,
			                  nullptr,
			                  (VkSemaphore *)&element.signalSemaphores[i]);
		}
		VkFenceCreateInfo fenceCreateInfo = {};
		fenceCreateInfo.sType             = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO;
		fenceCreateInfo.flags             = VK_FENCE_CREATE_SIGNALED_BIT;
		vkCreateFence((VkDevice)ctx.dev,
		              &fenceCreateInfo,
		              nullptr,
		              (VkFence *)&element.fence);

		element.cmd =
		    CommandBuffer(ctx.dev, ctx.commandPool, ctx.graphicsQueue);

		for (uint32_t i = 0; i < ctx.swapchains.size(); ++i) {
			inFlightFences[i].resize(MAX_FRAMES_IN_FLIGHT);
			inFlightFences[i][frame] =
			    ctx.dev.createFence({vk::FenceCreateFlagBits::eSignaled}).value;
		}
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

	if (vkQueuePresentKHR(ctx.presentQueue,
	                      (const VkPresentInfoKHR *)&presentInfo) !=
	    VK_SUCCESS) {
		ctx.swapchains[i].reset(ctx);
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

	Array<VkFence> frameFences;
	for (auto &fences : inFlightFences) {
		frameFences.add(fences[currentFrame]);
	}

	VkResult res;
	while ((res = vkWaitForFences(ctx.dev,
	                              frameFences.size(),
	                              frameFences.begin(),
	                              VK_TRUE,
	                              1e10)) != VK_SUCCESS) {
		if (res == VK_ERROR_DEVICE_LOST) {
			fprintf(stderr,
			        "ERROR: waitForFence returned VK_ERROR_DEVICE_LOST\n");
			assert(false);
			exit(EXIT_FAILURE);
		}
	}

	auto &element = submissionQueueElements[currentFrame];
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
	for (uint32_t i = 0; i < inFlightFences.size(); ++i) {
		ctx.dev.resetFences({inFlightFences[i][currentFrame]});
	}
}

uint32_t Renderer::prepareDraw(uint32_t i)
{
    currentSwapchainImages[i] =
        ctx.dev
            .acquireNextImageKHR(*ctx.swapchains[i].swapchain,
                                 ~0ull,
                                 VK_NULL_HANDLE,
                                 inFlightFences[i][currentFrame])
            .value;

	return currentSwapchainImages[i];
}

void Renderer::waitIdle() const { ctx.waitIdle(); }
