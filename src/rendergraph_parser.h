#pragma once

#include <string>
#include <vector>

namespace RenderGraph
{
	struct Graph;
}

namespace cfg
{
RenderGraph::Graph load_render_graph(std::string filename, uint32_t width, uint32_t height);
}
