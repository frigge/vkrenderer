#pragma once

#include <string>
#include <vector>

namespace RenderGraph
{
	struct Graph;
}

namespace cfg
{
struct Node;
void parse_render_graph(RenderGraph::Graph &graph,
                        std::vector<Node> & nodes,
                        uint32_t            width,
                        uint32_t            height);
}
