#pragma once

#include "rendergraph.h"

struct UniformBufferObject
{
	glm::mat4 model;
	glm::mat4 view;
	glm::mat4 proj;
};

RenderGraph::Graph setupRenderGraph(uint32_t width, uint32_t height);
RenderGraph::Graph parseGraph(std::string filename, uint32_t width, uint32_t height);
