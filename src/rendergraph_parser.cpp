#include "rendergraph_parser.h"
#include <cctype>
#include <fstream>
#include "hashmap.h"

using namespace RenderGraph;

namespace
{
struct KeyValuePair
{
	std::string_view key;
	std::string_view value;
};

enum class NodeType
{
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
	if (typestr == "Asset") return NodeType::Asset;
	if (typestr == "RenderPass") return NodeType::RenderPass;
	if (typestr == "Shader") return NodeType::Shader;
	if (typestr == "UniformBuffer") return NodeType::UniformBuffer;

	return NodeType::Error;
}

bool parse_bool(std::string_view val)
{
	if (val == "true") return true;
	return false;
}

bool is_end_of_token(char c)
{
	return isspace(c) || iscntrl(c) || c == ';' || c == ':' || c == ']' ||
	       c == '[';
};

bool consume_comment(std::string_view str, size_t &i)
{
	if (str[i] != '#') return false;
	while (str[i++] != '\n')
		;
	return true;
}

bool consume_whitespace(std::string_view str, size_t &i)
{
	if (!isspace(str[i]) && !iscntrl(str[i])) return false;
	for (; i < str.size() && isspace(str[i]) || iscntrl(str[i]); ++i)
		;
	return true;
}

void consume_all_ignorable(std::string_view str, size_t &i)
{
	while (consume_comment(str, i) || consume_whitespace(str, i))
		;
}

std::string_view parse_next_token(std::string_view str, size_t &i)
{
	consume_all_ignorable(str, i);
	const char *token_start = &str[i];
	size_t      cnt         = 0;
	for (; i < str.size() && !is_end_of_token(str[i]); ++i, ++cnt)
		;

	return std::string_view(token_start, cnt);
}

std::string_view strip_end(std::string_view v)
{
	while (isspace(v[v.size() - 1])) v.remove_suffix(1);
	return v;
}

std::string_view parse_until(std::string_view str, size_t &i, char c)
{
	size_t      cnt   = 0;
	const char *start = &str[i];
	for (; i < str.size() && str[i] != c; ++i, ++cnt)
		;
	return std::string_view(start, cnt);
}

void parse_key_values(std::string_view str, Node &node, size_t &i)
{
	for (; i < str.size() && str[i] != '['; ++i) {
		consume_all_ignorable(str, i);
		if (str[i] == '[' || i >= str.size()) {
			// step one char back because node headers are identified
			// by the bracket and the main parser loop advances one
			// step after this function finished, missing the bracket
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
			    t,
			    str[i]);
			throw std::runtime_error(err);
		}
		++i;  // jump over '='
		consume_all_ignorable(str, i);
		node.settings.back().value = strip_end(parse_until(str, i, ';'));
		++i;  // jump over ';'
	}
}

void parse_asset_settings(const Node &node, AssetNode &asset)
{
	for (const auto &kv : node.settings) {
		if (kv.key == "filepath")
			asset.filepath = kv.value;

		if (kv.key == "imageplane" && parse_bool(kv.value)) {
			asset.objects.meshData.perVertex.positions = {
			    {-1, 1, 0},
			    {1, 1, 0},
			    {1, -1, 0},
			    {-1, -1, 0},
			};

			asset.objects.meshData.perTriangle.indices = {0, 1, 2, 2, 3, 0};
			asset.objects.meshData.perVertex.uvs       = {
                {0, 1}, {1, 1}, {1, 0}, {0, 0}};
		}
		if (kv.key == "attributes") {
			auto attributes = kv.value;
			for (size_t i = 0; i < attributes.size();) {
				auto name       = parse_next_token(attributes, i);
				auto format_str = parse_next_token(attributes, ++i);

				vk::Format format;
				if (format_str == "rgb32")
					format = vk::Format::eR32G32B32Sfloat;
				if (format_str == "rg32")
					format = vk::Format::eR32G32Sfloat;
				if (format_str == "rgba8")
					format = vk::Format::eR8G8B8A8Snorm;
					
				asset.vertexAttributes.push_back({std::string(name), format});
			}
		}
	}
}

hashmap<std::string_view, uint32_t> parse_ubo_nodes(
    Graph &graph, const std::vector<Node> &nodes)
{
	hashmap<std::string_view, uint32_t> nodeMap;
	for (const auto &node : nodes) {
		if (node.type != NodeType::UniformBuffer) continue;
		nodeMap.insert(node.name, graph.uniformBufferNodes.size());

		if (node.settings.size() != 1 || node.settings[0].key != "size")
			throw std::runtime_error(
			    "UniformBuffers must have a \"size\" field and nothing "
			    "else");
		size_t size = std::atoi(std::string(node.settings[0].value).data());
		graph.uniformBufferNodes.push_back(size);
	}
	return nodeMap;
}

void parse_asset_nodes(Graph &graph, const std::vector<Node> &nodes)
{
	for (const auto &node : nodes) {
		if (node.type != NodeType::Asset) continue;
		graph.assetNodeMap.insert(node.name, graph.assetNodes.size());
		graph.assetNodes.emplace_back();
		parse_asset_settings(node, graph.assetNodes.back());
	}
}

hashmap<std::string_view, uint32_t> parse_shader_nodes(
    Graph &graph, const std::vector<Node> &nodes)
{
	hashmap<std::string_view, uint32_t> nodeMap;
	for (const auto &node : nodes) {
		if (node.type != NodeType::Shader) continue;
		nodeMap.insert(node.name, graph.shaderNodes.size());
		graph.shaderNodes.emplace_back();
		auto &shaderNode = graph.shaderNodes.back();
		for (const auto &kv : node.settings) {
			if (kv.key == "vertex") shaderNode.vertexShader = kv.value;
			if (kv.key == "fragment") shaderNode.fragmentShader = kv.value;
		}
	}
	return nodeMap;
}

hashmap<std::string_view, uint32_t> parse_renderpass_nodes(
    Graph &                                    graph,
    const std::vector<Node> &                  nodes,
    const hashmap<std::string_view, uint32_t> &assetNodeMap,
    const hashmap<std::string_view, uint32_t> &uboNodeMap,
    const hashmap<std::string_view, uint32_t> &shaderNodeMap)
{
	hashmap<std::string_view, uint32_t> nodeMap;
	for (const auto &node : nodes) {
		if (node.type != NodeType::RenderPass) continue;
		nodeMap.insert(node.name, graph.renderPassNodes.size());
		graph.renderPassNodes.emplace_back(std::string(node.name));

		auto &renderpass = graph.renderPassNodes.back();
		for (const auto &kv : node.settings) {
			if (kv.key == "asset") {
				uint32_t assetNodeIdx = assetNodeMap[kv.value];
				renderpass.assets.emplace_back(assetNodeIdx);
			}
			if (kv.key == "depth") { renderpass.depth = parse_bool(kv.value); }
			if (kv.key == "ubo") {
				renderpass.uniformBuffers.emplace_back(uboNodeMap[kv.value]);
			}
			if (kv.key == "shader") {
				renderpass.shaderNodeIdx = shaderNodeMap[kv.value];
			}
			if (kv.key == "clearcolor") {
				glm::vec4 col;
				size_t    i{0}, j{0};
				auto      outputs = kv.value;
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

std::vector<hashmap<std::string_view, uint32_t>> parse_renderpass_outputs(
    Graph &                                   graph,
    const std::vector<Node> &                 nodes,
    const hashmap<std::string_view, uint32_t> nodeMap,
    uint32_t                                  width,
    uint32_t                                  height)
{
	std::vector<hashmap<std::string_view, uint32_t>> outputMap;
	for (const auto &node : nodes) {
		if (node.type != NodeType::RenderPass) continue;
		auto &renderPassNode = graph.renderPassNodes[nodeMap[node.name]];
		outputMap.emplace_back();
		for (const auto &kv : node.settings) {
			if (kv.key != "outputs") continue;

			size_t i{0};
			auto   outputs = kv.value;
			while (i < outputs.size()) {
				auto output_name   = parse_next_token(outputs, i);
				auto output_format = parse_next_token(outputs, ++i);

				outputMap.back().insert(output_name, renderPassNode.outputs.size());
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
    Graph &                                                graph,
    const std::vector<Node> &                              nodes,
    const hashmap<std::string_view, uint32_t>              nodeMap,
    const std::vector<hashmap<std::string_view, uint32_t>> outputMap,
    uint32_t                                               width,
    uint32_t                                               height)
{
	for (const auto &node : nodes) {
		if (node.type != NodeType::RenderPass) continue;
		auto &renderPassNode = graph.renderPassNodes[nodeMap[node.name]];
		for (const auto &kv : node.settings) {
			if (kv.key != "inputs") continue;

			size_t i{0};
			auto   inputs = kv.value;
			while (i < inputs.size()) {
				auto input_node = parse_next_token(inputs, i);
				auto output     = parse_next_token(inputs, ++i);
				auto nodeIdx    = nodeMap[input_node];
				renderPassNode.connectTexture(
				    {uint32_t(nodeIdx),
				     uint32_t(outputMap[nodeIdx][output])});
			}
		}
	}
}

void parse_graph(Graph &                  graph,
                 const std::vector<Node> &nodes,
                 uint32_t                 width,
                 uint32_t                 height)
{
	parse_asset_nodes(graph, nodes);

	hashmap<std::string_view, uint32_t> uboNodeMap =
	    parse_ubo_nodes(graph, nodes);

	graph.shaderNodeMap = parse_shader_nodes(graph, nodes);

	hashmap<std::string_view, uint32_t> renderpassNodeMap =
	    parse_renderpass_nodes(
	        graph, nodes, graph.assetNodeMap, uboNodeMap, graph.shaderNodeMap);

	auto outputMap = parse_renderpass_outputs(
	    graph, nodes, renderpassNodeMap, width, height);
	parse_renderpass_inputs(
	    graph, nodes, renderpassNodeMap, outputMap, width, height);
}
}  // namespace

Graph load_graph(std::string filename, uint32_t width, uint32_t height)
{
	std::ifstream graph_file(filename, std::ios_base::ate);

	if (!graph_file) throw std::runtime_error("graph file not found");

	size_t end = graph_file.tellg();
	graph_file.seekg(0);

	std::vector<char> file_content(end + 1);
	graph_file.read(file_content.data(), file_content.size());

	std::string_view str(file_content.data(), file_content.size());

	std::vector<Node>                   nodes;
	hashmap<std::string_view, uint32_t> nodeMap;

	for (size_t i = 0; i < str.size(); ++i) {
		consume_all_ignorable(str, i);
		switch (str[i]) {
		case '[': {
			std::string_view node_type = parse_next_token(str, ++i);
			std::string_view node_name = parse_next_token(str, ++i);
			nodes.emplace_back();
			nodes.back().name = node_name;
			nodes.back().type = parse_type(node_type);

			parse_key_values(str, nodes.back(), ++i);
			break;
		}
		default: break;
		}
	}

	RenderGraph::Graph graph;
	parse_graph(graph, nodes, width, height);
	return graph;
}
