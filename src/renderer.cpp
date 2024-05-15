#include <chrono>

#include "renderer.h"
#include "vulkan_include.h"

int Renderer::MAX_FRAMES_IN_FLIGHT = 2;

Renderer::Renderer(Array<String> &instanceExtensions,
                   uint32_t       preferredDeviceIdx) :
    ctx(instanceExtensions, preferredDeviceIdx)
{
}

Renderer::~Renderer()
{
	waitIdle();
	for (auto &element : submissionQueueElements) {
		CHECK_VK_ERROR(ctx.dev.waitForFences({element.fence}, VK_TRUE, 1e9));
		vkDestroyFence((VkDevice)ctx.dev, (VkFence)element.fence, nullptr);
		// ctx.dev.destroyFence(element.fence);
		vkDestroySemaphore(
		    (VkDevice)ctx.dev, (VkSemaphore)element.waitSemaphore, nullptr);
		vkDestroySemaphore(
		    (VkDevice)ctx.dev, (VkSemaphore)element.signalSemaphore, nullptr);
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

void resize(Renderer *renderer) { renderer->ctx.resize(); }

bool Renderer::present(Array<uint32_t> imageIndices)
{
	vk::PresentInfoKHR      presentInfo;
	SubmissionQueueElement &queueElement =
	    submissionQueueElements[currentFrame];

	Array<vk::SwapchainKHR> swapchains;
	for (auto &swapchain : ctx.swapchains) swapchains.add(*swapchain.swapchain);

	presentInfo.setWaitSemaphoreCount(1)
	    .setPWaitSemaphores(&queueElement.signalSemaphore)
	    .setSwapchainCount(swapchains.size())
	    .setPSwapchains(swapchains.begin())
	    .setPImageIndices(imageIndices.begin());

	if (vkQueuePresentKHR(ctx.presentQueue,
	                      (const VkPresentInfoKHR *)&presentInfo) !=
	    VK_SUCCESS) {
		resize(this);
		return false;
	}

	currentFrame = (currentFrame + 1) % MAX_FRAMES_IN_FLIGHT;
	return true;
}

bool Renderer::draw(const RenderQueueElement &queue)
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
	if (!ctx.submit(element)) {
		resize(this);
		return false;
	}
	return true;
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

//TODO resize handling here as well
Array<uint32_t> Renderer::prepareDraw()
{
	waitForLastFrame();
	for (uint32_t i = 0; i < ctx.swapchains.size(); ++i) {
		currentSwapchainImages[i] =
		    ctx.dev
		        .acquireNextImageKHR(*ctx.swapchains[i].swapchain,
		                             ~0ull,
		                             VK_NULL_HANDLE,
		                             inFlightFences[i][currentFrame])
		        .value;
	}

	return currentSwapchainImages;
}

void Renderer::waitIdle() const { ctx.waitIdle(); }
