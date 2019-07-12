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

void Renderer::draw(uint32_t imageIndex)
{
	ctx.waitForLastFrame();
	try {
		for (auto &pass : passes) { pass.draw(ctx, imageIndex); }
		ctx.present(imageIndex);
	} catch (vk::OutOfDateKHRError &) {
		resize();
	}
}
