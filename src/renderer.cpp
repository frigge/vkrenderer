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

void Renderer::executeQueue(vk::CommandBuffer      cmd,
                            const Array<uint32_t> &queue,
                            uint32_t               imageIndex)
{
	for (auto &passIdx : queue) {
		passes[passIdx].execute(cmd, imageIndex);
	}
}

void Renderer::draw(uint32_t imageIndex)
{
	ctx.waitForLastFrame();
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
		        &(*ctx.imageAvailableSemaphore[ctx.currentFrame]))
		    .setPWaitDstStageMask(&waitStages)
		    .setSignalSemaphoreCount(1)
		    .setPSignalSemaphores(
		        &(*ctx.renderFinishedSemaphore[ctx.currentFrame]));

		ctx.submitDraw(submitInfo);
		ctx.present(imageIndex);
	} catch (vk::OutOfDateKHRError &) {
		resize();
	}
}
