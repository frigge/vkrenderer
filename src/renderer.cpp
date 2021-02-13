#include <vector>
#include <string>
#include <chrono>

#include "vulkan_include.h"
#include "renderer.h"

Array<String> make_extension_array(const char **extensions,
                                   const size_t extCount)
{
	Array<String> instanceExtensions;
	for (size_t i = 0; i < extCount; i++) {
		instanceExtensions.add(extensions[i]);
	}
	return instanceExtensions;
}

Renderer::Renderer(const char **extensions, const size_t extCount) :
    ctx(make_extension_array(extensions, extCount),
        Array<get_device_extensions_fn>())
{
}

Renderer::Renderer(
    Array<String> const &                  instanceExtensions,
    Array<get_device_extensions_fn> const &deviceExtensionsCallbacks) :
    ctx(instanceExtensions, deviceExtensionsCallbacks)
{
}

//@EXERCISE_METHOD 06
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

		//TODO create primary command buffer
		//@EXERCISE
		element.cmd =
		    CommandBuffer(ctx.dev, ctx.commandPool, ctx.graphicsQueue);
		//<==
	}
}

//@EXERCISE_METHOD 06
vk::CommandBuffer Renderer::beginRecordCommandBuffer(uint32_t i)
{
	//TODO get a reference to the ith CommandBuffer in
	//'submissionQueueElements', begin recording it and return the
	//vk::CommandBuffer stored inside of it.
	//@EXERCISE
	auto &cmd = submissionQueueElements[i].cmd;
	cmd.begin();
	//<==
	return cmd.cmd;
}

//@EXERCISE_METHOD 06
void Renderer::executeQueue(vk::CommandBuffer         cmd,
                            const RenderQueueElement &renderQueueElement)
{
	const auto *e = &renderQueueElement;
	do {
		if (e->enabled) {
			for (auto &passIdx : e->queue) {
				passes[passIdx].execute(cmd, currentFrame);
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
	    .setPWaitSemaphores(&queueElement.signalSemaphore)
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
void Renderer::draw(RenderQueueElement &queue)
{
	auto cmd = beginRecordCommandBuffer(currentFrame);
	executeQueue(cmd, queue);
	cmd.end();

	auto &element = submissionQueueElements[currentFrame];
	try {
		ctx.submit(element);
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
