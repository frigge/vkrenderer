#include <vector>
#include <string>
#include <chrono>

#include <vulkan/vulkan.hpp>
#include "renderer.h"

void Renderer::init()
{
	ctx.init();
}

void Renderer::resize()
{
	ctx.swapchain.setup(ctx);
}

void Renderer::reset()
{
	outputPass.renderPass.reset();
	ctx.reset();
}

void Renderer::createRenderPass(size_t ubosize)
{
	std::vector<vk::ImageView> views;
	for (auto &view : ctx.swapchain.views) {
		dbout("create image view of swapchain image");
		views.push_back(*view);
	}

	outputPass.addColorAttachment(ctx.getSwapchainFormat().format);
	outputPass.initUniformBuffers(ctx, ubosize);
	outputPass.init(ctx, ctx.swapchain.width, ctx.swapchain.height, views, true);
}

void Renderer::draw(uint32_t imageIndex)
{
	ctx.waitForLastFrame();
	vk::SubmitInfo         submitInfo;
	vk::PipelineStageFlags waitStages =
	    vk::PipelineStageFlagBits::eColorAttachmentOutput;

	submitInfo.setCommandBufferCount(1)
	    .setPCommandBuffers(&(*outputPass.commandBuffers[imageIndex]))
	    .setWaitSemaphoreCount(1)
	    .setPWaitSemaphores(&(*ctx.imageAvailableSemaphore[ctx.currentFrame]))
	    .setPWaitDstStageMask(&waitStages)
	    .setSignalSemaphoreCount(1)
	    .setPSignalSemaphores(&(*ctx.renderFinishedSemaphore[ctx.currentFrame]));

	try {
		ctx.submitDraw(submitInfo, imageIndex);
	} catch (vk::OutOfDateKHRError &) {
		resize();
	}
}
