#pragma once

#include "parser_base.h"

namespace RenderGraph
{
	struct Graph;
}

struct Renderer;
namespace cfg
{
	RenderGraph::Graph* parse_render_graph(Renderer *renderer, Parser &parser, uint32_t window_count);
}
