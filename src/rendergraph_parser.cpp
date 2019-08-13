#include <fstream>
#include <cctype>
#include <unordered_map>
#include "rendergraph_parser.h"

using namespace RenderGraph;

namespace {
struct KeyValuePair {
	std::string_view key;
	std::string_view value;
};

enum class NodeType {
	Asset,
	RenderPass,
	UniformBuffer,
	Shader,
	Error
};

struct Node
{
	std::string_view          name;
	NodeType                  type;
	std::vector<KeyValuePair> settings;
};

NodeType parse_type(std::string_view typestr)
{
	if (typestr == "Asset")
		return NodeType::Asset;
	if (typestr == "RenderPass")
		return NodeType::RenderPass;
	if (typestr == "Shader")
		return NodeType::Shader;
	if (typestr == "UniformBuffer")
		return NodeType::UniformBuffer;

	return NodeType::Error;
}

bool parse_bool(std::string_view val)
{
	if (val == "true") return true;
	return false;
}

bool is_end_of_token(char c)
{
	return isspace(c) || iscntrl(c) || c == ';' || c == ':' || c == ']' || c == '[';
};

void consume_whitespace(std::string_view str, size_t &i)
{
	if (!isspace(str[i]) && !iscntrl(str[i])) return;
	for (; i < str.size() && isspace(str[i]) || iscntrl(str[i]); ++i);
}

std::string_view parse_next_token(std::string_view str, size_t &i)
{
	consume_whitespace(str, i);
	const char *token_start = &str[i];
	size_t cnt = 0;
	for (; i < str.size() && !is_end_of_token(str[i]); ++i, ++cnt);

	auto ret = std::string_view(token_start, cnt);
	return ret;
}

std::string_view strip_end(std::string_view v)
{
	while(isspace(v[v.size() - 1])) v.remove_suffix(1);
	return v;
}

std::string_view parse_until(std::string_view str, size_t &i, char c)
{
	size_t cnt = 0;
	const char *start = &str[i];
	for (; i < str.size() && str[i] != c; ++i, ++cnt);
	auto ret = std::string_view(start, cnt);
	return ret;
}

void parse_key_values(std::string_view str, Node &node, size_t &i)
{
	for (; i < str.size() && str[i] != '['; ++i) {
		consume_whitespace(str, i);
		if (str[i] == '[' || i >= str.size()) {
			--i;
			return;
		}
		node.settings.emplace_back();
		node.settings.back().key = parse_next_token(str, i);

		auto t = parse_next_token(str, ++i);
		if (t != "=") {
			std::string err = tfm::format(
			    "Rendergraph Parser ERROR: Unexpected token; expected '=', "
			    "but got '%s', (i is at char '%c')",
			    t, str[i]);
			throw std::runtime_error(err);
		}
		++i; //jump over '='
		consume_whitespace(str, i);
		node.settings.back().value = strip_end(parse_until(str, i, ';'));
		++i; //jump over ';'
	}
}

void setupRenderGraph(Graph &graph, uint32_t width, uint32_t height)
{
	auto &outputNode  = graph.renderPassNodes[1];

	// outputNode.connectTexture({0, 0});
	// outputNode.connectTexture({0, 1});
	// outputNode.connectTexture({0, 2});
}
void parse_asset_settings(const Node &node, AssetNode &asset)
{
	for (const auto &kv : node.settings) {
		if (kv.key == "filepath")
			asset.filepath = kv.value;

		else if (kv.key == "imageplane" && parse_bool(kv.value)) {
			asset.objects.meshData.perVertex.positions = {
			    {-1, 1, 0},
			    {1, 1, 0},
			    {1, -1, 0},
			    {-1, -1, 0},
			};

			asset.objects.meshData.perTriangle.indices = {
			    0, 1, 2, 2, 3, 0};
			asset.objects.meshData.perVertex.uvs = {
			    {0, 1}, {1, 1}, {1, 0}, {0, 0}};
		}
	}
}

std::unordered_map<std::string_view, size_t> parse_ubo_nodes(
    Graph &graph, const std::vector<Node> &nodes)
{
	std::unordered_map<std::string_view, size_t> nodeMap;
	for (const auto &node : nodes) {
		if (node.type != NodeType::UniformBuffer) continue;
		nodeMap[node.name] = graph.uniformBufferNodes.size();

		if (node.settings.size() != 1 || node.settings[0].key != "size")
			throw std::runtime_error(
				"UniformBuffers must have a \"size\" field and nothing "
				"else");
		size_t size = std::atoi(std::string(node.settings[0].value).data());
		graph.uniformBufferNodes.emplace_back(size);
	}
	return nodeMap;
}

std::unordered_map<std::string_view, size_t> parse_asset_nodes(
    Graph &graph, const std::vector<Node> &nodes)
{
	std::unordered_map<std::string_view, size_t> nodeMap;
	for (const auto &node : nodes) {
		if (node.type != NodeType::Asset) continue;
		nodeMap[node.name] = graph.assetNodes.size();
		graph.assetNodes.emplace_back();
		parse_asset_settings(node, graph.assetNodes.back());
	}
	return nodeMap;
}

std::unordered_map<std::string_view, size_t> parse_shader_nodes(
    Graph &graph, const std::vector<Node> &nodes)
{
	std::unordered_map<std::string_view, size_t> nodeMap;
	for (const auto &node : nodes) {
		if (node.type != NodeType::Shader) continue;
		nodeMap[node.name] = graph.shaderNodes.size();
		graph.shaderNodes.emplace_back();
		auto &shaderNode = graph.shaderNodes.back();
		for (const auto &kv : node.settings) {
			if (kv.key == "vertex")
				shaderNode.vertexShader = kv.value;
			if (kv.key == "fragment")
				shaderNode.fragmentShader = kv.value;
		}
	}
	return nodeMap;
}

std::unordered_map<std::string_view, size_t> parse_renderpass_nodes(
    Graph &                                            graph,
    const std::vector<Node> &                          nodes,
    const std::unordered_map<std::string_view, size_t> assetNodeMap,
    const std::unordered_map<std::string_view, size_t> uboNodeMap,
    const std::unordered_map<std::string_view, size_t> shaderNodeMap)
{
	std::unordered_map<std::string_view, size_t> nodeMap;
	for (const auto &node : nodes) {
		if (node.type != NodeType::RenderPass) continue;
		nodeMap[node.name] = graph.renderPassNodes.size();
		graph.renderPassNodes.emplace_back(std::string(node.name));

		auto &renderpass = graph.renderPassNodes.back();
		for (const auto &kv : node.settings) {
			if (kv.key == "asset") {
				renderpass.assets.emplace_back(assetNodeMap.at(kv.value));
			}
			if (kv.key == "depth") { renderpass.depth = parse_bool(kv.value); }
			if (kv.key == "ubo") {
				renderpass.uniformBuffers.emplace_back(uboNodeMap.at(kv.value));
			}
			if (kv.key == "shader") {
				renderpass.shaderNodeIdx = shaderNodeMap.at(kv.value);
			}
			if (kv.key == "clearcolor") {
				glm::vec4 col;
				size_t i{0}, j{0};
				auto outputs = kv.value;
				while (i < outputs.size()) {
					col[j++] = std::atof(
					    std::string(parse_next_token(outputs, i)).data());
				}
				renderpass.clearSettings.color = col;
			}

			if (kv.key == "cleardepth") {
				renderpass.clearSettings.depth =
				    std::atof(std::string(kv.value).data());
			}
		}
	}
	return nodeMap;
}

OutputFormat parse_format(std::string_view str)
{
	if (str == "rgba16") return OutputFormat::RGBA16;
	if (str == "rgba8") return OutputFormat::RGBA8;
	if (str == "present") return OutputFormat::Present;
	return OutputFormat::None;
}

std::vector<std::unordered_map<std::string_view, size_t>>
parse_renderpass_outputs(
    Graph &                                            graph,
    const std::vector<Node> &                          nodes,
    const std::unordered_map<std::string_view, size_t> nodeMap,
    uint32_t                                           width,
    uint32_t                                           height)
{
	std::vector<std::unordered_map<std::string_view, size_t>> outputMap;
	for (const auto &node : nodes) {
		if (node.type != NodeType::RenderPass) continue;
		auto &renderPassNode = graph.renderPassNodes[nodeMap.at(node.name)];
		outputMap.emplace_back();
		for (const auto &kv : node.settings) {
			if (kv.key != "outputs") continue;

			size_t i{0};
			auto outputs = kv.value;
			while (i < outputs.size()) {
				auto output_name   = parse_next_token(outputs, i);
				auto output_format = parse_next_token(outputs, ++i);

				outputMap.back()[output_name] = renderPassNode.outputs.size();
				renderPassNode.outputs.push_back({std::string(output_name),
				                                  width,
				                                  height,
				                                  parse_format(output_format)});
			}
		}
	}
	return outputMap;
}

void parse_renderpass_inputs(
    Graph &                                                         graph,
    const std::vector<Node> &                                       nodes,
    const std::unordered_map<std::string_view, size_t>              nodeMap,
    const std::vector<std::unordered_map<std::string_view, size_t>> outputMap,
    uint32_t                                                        width,
    uint32_t                                                        height)
{
	for (const auto &node : nodes) {
		if (node.type != NodeType::RenderPass) continue;
		auto &renderPassNode = graph.renderPassNodes[nodeMap.at(node.name)];
		for (const auto &kv : node.settings) {
			if (kv.key != "inputs") continue;

			size_t i{0};
			auto   inputs = kv.value;
			while (i < inputs.size()) {
				auto     input_node = parse_next_token(inputs, i);
				auto     output     = parse_next_token(inputs, ++i);
				uint32_t nodeIdx    = nodeMap.at(input_node);
				renderPassNode.connectTexture(
				    {nodeIdx, outputMap[nodeIdx].at(output)});
			}
		}
	}
}

void parse_graph(Graph &                  graph,
                 const std::vector<Node> &nodes,
                 uint32_t                 width,
                 uint32_t                 height)
{
	std::unordered_map<std::string_view, size_t> assetNodeMap =
	    parse_asset_nodes(graph, nodes);

	std::unordered_map<std::string_view, size_t> uboNodeMap =
	    parse_ubo_nodes(graph, nodes);

	std::unordered_map<std::string_view, size_t> shaderNodeMap =
	    parse_shader_nodes(graph, nodes);

	std::unordered_map<std::string_view, size_t> renderpassNodeMap =
	    parse_renderpass_nodes(
	        graph, nodes, assetNodeMap, uboNodeMap, shaderNodeMap);

	auto outputMap = parse_renderpass_outputs(
	    graph, nodes, renderpassNodeMap, width, height);
	parse_renderpass_inputs(
	    graph, nodes, renderpassNodeMap, outputMap, width, height);
}
}

Graph load_graph(std::string filename, uint32_t width, uint32_t height)
{
	std::ifstream graph_file(filename, std::ios_base::ate);

	if (!graph_file)
		throw std::runtime_error("graph file not found");

	size_t end = graph_file.tellg();
	graph_file.seekg(0);

	std::vector<char> file_content(end + 1);
	graph_file.read(file_content.data(), file_content.size());

	std::string_view str(file_content.data(), file_content.size());

	std::vector<Node> nodes;
	std::unordered_map<std::string_view, size_t> nodeMap;

	for (size_t i = 0; i < str.size(); ++i) {
		consume_whitespace(str, i);
		switch(str[i]) {
		case '[':
		{
			std::string_view node_type = parse_next_token(str, ++i);
			std::string_view node_name = parse_next_token(str, ++i);
			nodes.emplace_back();
			nodes.back().name = node_name;
			nodes.back().type = parse_type(node_type);

			parse_key_values(str, nodes.back(), ++i);
			break;
		}
		default:
			break;
		}
	}

	RenderGraph::Graph graph;
	parse_graph(graph, nodes, width, height);
	setupRenderGraph(graph, width, height);
	return graph;
}
