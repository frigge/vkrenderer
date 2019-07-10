#pragma once

#include "renderpass.h"
#include "assimploader.h"
#include "context.h"

struct Renderer
{
	void init();
	void resize();
	void reset();

	void updateUniformBuffers(uint32_t idx);
	void draw(uint32_t idx);

	Device ctx;
	std::vector<RenderPass> passes;
};
