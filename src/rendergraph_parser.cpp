#include <fstream>
#include "rendergraph_parser.h"

RenderGraph::Graph setupRenderGraph(uint32_t width, uint32_t height)
{
	RenderGraph::Graph graph;
	graph.assetNodes.emplace_back();
	graph.assetNodes.emplace_back();

	graph.renderPassNodes.emplace_back("gbuffer");
	graph.renderPassNodes.emplace_back("output");

	auto &gbufferNode = graph.renderPassNodes[0];
	auto &outputNode  = graph.renderPassNodes[1];
	outputNode.depth  = false;
	graph.uniformBufferNodes.emplace_back(sizeof(UniformBufferObject));
	gbufferNode.addUniformInput(0);  // mvp
	outputNode.addUniformInput(0);

	gbufferNode.outputs.push_back({"normal", width, height, RenderGraph::OutputFormat::RGBA16});
	gbufferNode.outputs.push_back({"albedo", width, height, RenderGraph::OutputFormat::RGBA8});
	gbufferNode.outputs.push_back({"specular", width, height, RenderGraph::OutputFormat::RGBA8});

	graph.shaderNodes.emplace_back();
	graph.shaderNodes.emplace_back();
	graph.shaderNodes[0].vertexShader   = "shaders/gbuffer.vert.spv";
	graph.shaderNodes[0].fragmentShader = "shaders/gbuffer.frag.spv";
	gbufferNode.setShaderNode(0);
	graph.shaderNodes[1].vertexShader   = "shaders/deferred.vert.spv";
	graph.shaderNodes[1].fragmentShader = "shaders/deferred.frag.spv";
	outputNode.setShaderNode(1);

	outputNode.outputs.push_back({"output", width, height, RenderGraph::OutputFormat::Present});

	gbufferNode.clearSettings.color = glm::vec4(1, 1, 1, 1);

	auto &imagePlaneAsset = graph.assetNodes[1];
	imagePlaneAsset.objects.meshData.perVertex.positions = {
	    {-1, 1, 0},
	    {1, 1, 0},
	    {1, -1, 0},
	    {-1, -1, 0},
	};

	imagePlaneAsset.objects.meshData.perTriangle.indices = {0, 1, 2, 2, 3, 0};
	imagePlaneAsset.objects.meshData.perVertex.uvs       = {
        {0, 1}, {1, 1}, {1, 0}, {0, 0}};

	outputNode.connectTexture({0, 0});
	outputNode.connectTexture({0, 1});
	outputNode.connectTexture({0, 2});

	gbufferNode.assets.push_back(0);
	outputNode.assets.push_back(1);
	return graph;
}


RenderGraph::Graph parseGraph(std::string filename, uint32_t width, uint32_t height)
{
	std::ofstream graph_file(filename);

	if (!graph_file)
		throw std::runtime_error("graph file not found");
	return setupRenderGraph(width, height);
}
