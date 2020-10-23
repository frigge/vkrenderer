#pragma once

namespace RenderGraph
{
	struct Graph;
}

namespace cfg
{
RenderGraph::Graph load_render_graph(String        filename,
                                     Array<String> search_paths);
}
