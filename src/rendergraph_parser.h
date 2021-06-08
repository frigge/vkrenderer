#pragma once

#include "parser_base.h"

namespace RenderGraph
{
	struct Graph;
}

namespace cfg
{
	RenderGraph::Graph parse_render_graph(Parser &parser);
}
