#include <vector>
#include <string>
#include <chrono>

#include <vulkan/vulkan.hpp>
#include "renderer.h"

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
	allocInfo.setCommandBufferCount(uint32_t(ctx.swapchain.images.size()))
	    .setCommandPool(*ctx.commandPool)
	    .setLevel(vk::CommandBufferLevel::ePrimary);
	commandBuffers = ctx.dev->allocateCommandBuffersUnique(allocInfo);
}

vk::CommandBuffer Renderer::beginRecordCommandBuffer(uint32_t i)
{
	auto cmd = *commandBuffers[i];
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
		    ctx.dev->createSemaphoreUnique({}));
		renderFinishedSemaphore.push_back(
		    ctx.dev->createSemaphoreUnique({}));
		inFlightFences.push_back(ctx.dev->createFenceUnique(
		    {vk::FenceCreateFlagBits::eSignaled}));
	}
}

void Renderer::executeQueue(vk::CommandBuffer      cmd,
                            const Array<uint32_t> &queue,
                            uint32_t               imageIndex)
{
	for (auto &passIdx : queue) {
		passes[passIdx].execute(cmd, imageIndex);
	}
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
		vkQueueWaitIdle((VkQueue)ctx.presentQueue);
		// presentQueue.waitIdle();
	} catch (vk::OutOfDateKHRError &e) {
		ctx.resize();
		throw e;
	}

	currentFrame = (currentFrame + 1) % MAX_FRAMES_IN_FLIGHT;
}

void Renderer::draw(uint32_t imageIndex)
{
	waitForLastFrame();
	auto cmd = beginRecordCommandBuffer(imageIndex);
	executeQueue(cmd, queue, imageIndex);
	endRecordCommandBuffer(cmd);
	try {
		vk::SubmitInfo         submitInfo;
		vk::PipelineStageFlags waitStages =
		    vk::PipelineStageFlagBits::eColorAttachmentOutput;

		submitInfo.setCommandBufferCount(1)
		    .setPCommandBuffers(&(*commandBuffers[imageIndex]))
		    .setWaitSemaphoreCount(1)
		    .setPWaitSemaphores(
		        &(*imageAvailableSemaphore[currentFrame]))
		    .setPWaitDstStageMask(&waitStages)
		    .setSignalSemaphoreCount(1)
		    .setPSignalSemaphores(
		        &(*renderFinishedSemaphore[currentFrame]));

		ctx.graphicsQueue.submit({submitInfo}, *inFlightFences[currentFrame]);
		present(imageIndex);
	} catch (vk::OutOfDateKHRError &) {
		resize();
	}
}

void Renderer::waitForLastFrame()
{
	ctx.dev->waitForFences({*inFlightFences[currentFrame]}, VK_TRUE, ~0);
	ctx.dev->resetFences({*inFlightFences[currentFrame]});
}

uint32_t Renderer::prepareDraw()
{
	auto imageIndex = ctx.dev->acquireNextImageKHR(
	    *ctx.swapchain.swapchain, ~0u, *imageAvailableSemaphore[currentFrame], nullptr);

	nextImage = imageIndex.value;

	return imageIndex.value;
}
