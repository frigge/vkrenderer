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
	ctx.dev.freeCommandBuffers(
	    ctx.commandPool, commandBuffers.size(), commandBuffers.begin());
}

void Renderer::init()
{
	ctx.init();
	createSyncObjects();
}

void Renderer::resize()
{
	ctx.swapchain.setup(ctx);
}

void Renderer::reset()
{
	imageAvailableSemaphore.clear();
	renderFinishedSemaphore.clear();
	inFlightFences.clear();

	for (auto &pass : passes) {
		pass.renderPass.reset();
	}
	ctx.reset();
}

void Renderer::setupCommandBuffers()
{
	vk::CommandBufferAllocateInfo allocInfo;
	commandBuffers.resize(ctx.swapchain.images.size());
	allocInfo.setCommandBufferCount(commandBuffers.size())
	    .setCommandPool(ctx.commandPool)
	    .setLevel(vk::CommandBufferLevel::ePrimary);
	ctx.dev.allocateCommandBuffers(&allocInfo, commandBuffers.begin());
}

vk::CommandBuffer Renderer::beginRecordCommandBuffer(uint32_t i)
{
	auto cmd = commandBuffers[i];
	// cmd.begin({vk::CommandBufferUsageFlagBits::eSimultaneousUse});
	cmd.begin({vk::CommandBufferUsageFlagBits::eOneTimeSubmit});

	return cmd;
}

void Renderer::endRecordCommandBuffer(vk::CommandBuffer cmd)
{
	cmd.end();
}

void Renderer::createSyncObjects()
{
	for (int i = 0; i < MAX_FRAMES_IN_FLIGHT; ++i) {
		imageAvailableSemaphore.push_back(
		    ctx.dev.createSemaphoreUnique({}));
		renderFinishedSemaphore.push_back(
		    ctx.dev.createSemaphoreUnique({}));
		inFlightFences.push_back(ctx.dev.createFenceUnique(
		    {vk::FenceCreateFlagBits::eSignaled}));
	}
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
	    .setPWaitSemaphores(&(*renderFinishedSemaphore[currentFrame]))
	    .setSwapchainCount(1)
	    .setPSwapchains(&(*ctx.swapchain.swapchain))
	    .setPImageIndices(&imageIndex);

	try {
		ctx.presentQueue.presentKHR(presentInfo);
		// vkQueueWaitIdle((VkQueue)ctx.presentQueue);
		ctx.presentQueue.waitIdle();
	} catch (vk::OutOfDateKHRError &e) {
		ctx.resize();
		throw e;
	}

	currentFrame = (currentFrame + 1) % MAX_FRAMES_IN_FLIGHT;
}

void Renderer::draw(uint32_t imageIndex)
{
	auto cmd = beginRecordCommandBuffer(imageIndex);
	try {
		executeQueue(cmd, queue, imageIndex);
		endRecordCommandBuffer(cmd);

		vk::SubmitInfo         submitInfo;
		vk::PipelineStageFlags waitStages =
		    vk::PipelineStageFlagBits::eColorAttachmentOutput;

		submitInfo.setCommandBufferCount(1)
		    .setPCommandBuffers(&(commandBuffers[imageIndex]))
		    .setWaitSemaphoreCount(1)
		    .setPWaitSemaphores(&(*imageAvailableSemaphore[currentFrame]))
		    .setPWaitDstStageMask(&waitStages)
		    .setSignalSemaphoreCount(1)
		    .setPSignalSemaphores(&(*renderFinishedSemaphore[currentFrame]));

		ctx.graphicsQueue.submit({submitInfo}, *inFlightFences[currentFrame]);
		present(imageIndex);
	} catch (vk::OutOfDateKHRError &) {
		resize();
	}
}

void Renderer::waitForLastFrame()
{
	ctx.dev.waitForFences({*inFlightFences[currentFrame]}, VK_TRUE, 1000);
	ctx.dev.resetFences({*inFlightFences[currentFrame]});
}

uint32_t Renderer::prepareDraw()
{
	auto imageIndex = ctx.dev.acquireNextImageKHR(
	    *ctx.swapchain.swapchain, ~0u, *imageAvailableSemaphore[currentFrame], nullptr);

	nextImage = imageIndex.value;

	waitForLastFrame();
	return imageIndex.value;
}
