#pragma once

namespace RenderGraph
{
struct Graph;
}

struct Renderer;
class GLFWwindow;

extern "C" void VKR_DLL_EXPORT initImGui(GLFWwindow *        window,
                                         RenderGraph::Graph &graph,
                                         Renderer &          renderer,
                                         bool                docking = true);

void VKR_DLL_EXPORT renderImGui(RenderGraph::Graph &graph,
                                Renderer &          renderer,
                                uint32_t            i);

void VKR_DLL_EXPORT newFrame();
