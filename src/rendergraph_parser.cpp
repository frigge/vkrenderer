#include "rendergraph_parser.h"
#include <fstream>
#include "hashmap.h"

#include "parser_base.h"

using namespace RenderGraph;

namespace
{
enum NodeType
{
	NODETYPE_VertexAttribute,
	NODETYPE_Asset,
	NODETYPE_RenderPass,
	NODETYPE_UniformBuffer,
	NODETYPE_Shader,
	NODETYPE_Image,
	NODETYPE_Pipeline,
	NODETYPE_Error
};

NodeType parse_type(std::string_view typestr)
{
	if (typestr == "VertexAttribute") return NODETYPE_VertexAttribute;
	if (typestr == "Asset") return NODETYPE_Asset;
	if (typestr == "RenderPass") return NODETYPE_RenderPass;
	if (typestr == "Shader") return NODETYPE_Shader;
	if (typestr == "UniformBuffer") return NODETYPE_UniformBuffer;
	if (typestr == "Image") return NODETYPE_Image;
	if (typestr == "Pipeline") return NODETYPE_Pipeline;

	return NODETYPE_Error;
}

void parse_file(std::string filename, std::vector<Node> &nodes);
  
void parse_module_node(std::vector<Node> &nodes, const Node &node)
{
	const auto &settings = node.settings;
	for (const auto &kv : node.settings) {
		if (kv.key == "path") {
			parse_file(kv.value, nodes);
		}
	}
}

void parse_file(std::string filename, std::vector<Node> &nodes)
{
	std::ifstream graph_file(filename, std::ios_base::ate);

	if (!graph_file) {
		auto err = fmt::format("Graph file \"{}\" not found", filename);
		throw std::runtime_error(err);
	}

	size_t end = graph_file.tellg();
	graph_file.seekg(0);

	std::vector<char> file_content(end + 1);
	graph_file.read(file_content.data(), file_content.size());

	std::string_view str(file_content.data(), file_content.size());

	for (size_t i = 0; i < str.size(); ++i) {
		consume_all_ignorable(str, i);
		switch (str[i]) {
		case '[': {
			std::string_view node_type = parse_next_token(str, ++i);
			std::string_view node_name = parse_next_token(str, ++i);

			if (node_type == "Module") {
				Node moduleNode;
				moduleNode.name = node_name;
				parse_key_values(str, moduleNode, ++i);
				parse_module_node(nodes, moduleNode);
			}
			else {
				nodes.emplace_back();
				nodes.back().name = node_name;
				nodes.back().type = parse_type(node_type);

				parse_key_values(str, nodes.back(), ++i);
			}
			break;
		}
		default: break;
		}
	}

}

vk::Format parse_format(std::string_view str)
{
	if (str == "rgba8") return vk::Format::eR8G8B8A8Unorm;
	if (str == "rgba16") return vk::Format::eR16G16B16A16Sfloat;
	if (str == "rgb32") return vk::Format::eR32G32B32Sfloat;
	if (str == "rg32") return vk::Format::eR32G32Sfloat;
	return vk::Format(0);
}

vk::IndexType parse_indextype(std::string_view str)
{
	if (str == "uint32") return vk::IndexType::eUint32;
	if (str == "uint16") return vk::IndexType::eUint16;
}

void parse_ubo_node(Graph &graph, const Node &node)
{
	if (node.type != NODETYPE_UniformBuffer) return;
	if (node.settings.size() != 1 || node.settings[0].key != "size")
		throw std::runtime_error(
			"UniformBuffers must have a \"size\" field and nothing "
			"else");
	size_t size = std::atoi(std::string(node.settings[0].value).data());
	auto &uboNode = graph.getUniformBufferNode(std::string(node.name));
	uboNode.byteSize = size;
}

void parse_image_node(Graph &graph, const Node &node)
{
	if (node.type != NODETYPE_Image) return;
	auto &imageNode = graph.getImageNode(std::string(node.name));
	for (const auto &kv : node.settings) {
		if (kv.key == "format") {
			imageNode.format = parse_format(kv.value);
		}
		if (kv.key == "transfer_destination") {
			imageNode.transferDst = parse_bool(kv.value);
		}
		if (kv.key == "transfer_destination") {
			imageNode.transferDst = parse_bool(kv.value);
		}
		if (kv.key == "size") {
			size_t i{0};
			imageNode.width =
			    std::atoi(std::string(parse_next_token(kv.value, i)).c_str());
			imageNode.height =
			    std::atoi(std::string(parse_next_token(kv.value, i)).c_str());
		}
	}
}

void parse_vertexattribute_node(Graph &graph, const Node &node)
{
	if (node.type != NODETYPE_VertexAttribute) return;
	auto &vertexAttribute = graph.getVertexAttributeNode(std::string(node.name));

	size_t byteSize{0};
	for (const auto &kv : node.settings) {
		if (kv.key == "size") {
			vertexAttribute.size = std::atoi(std::string(kv.value).data());
		}
		if (kv.key == "format") {
			for (size_t i = 0; i < kv.value.size();) {
				auto format = parse_format(parse_next_token(kv.value, i));
				vertexAttribute.formats.push_back(format);
				switch (format) {
				case vk::Format::eR8G8B8A8Unorm: {
					byteSize += 1 * 4;
					break;
				}
				case vk::Format::eR16G16B16A16Sfloat: {
					byteSize += 2 * 4;
					break;
				}
				case vk::Format::eR32G32B32Sfloat: {
					byteSize += 4 * 3;
					break;
				}
				case vk::Format::eR32G32Sfloat: {
					byteSize += 4 * 2;
					break;
				}
				default: break;
				}
			}
		}
		if (kv.key == "data") {
			for (size_t i = 0; i < kv.value.size();) {
				float value = std::atof(
				    std::string(parse_next_token(kv.value, i)).data());
				vertexAttribute.data.push_back(value);
			}
		}
	}
	if (!vertexAttribute.data.empty()) {
		vertexAttribute.size = vertexAttribute.data.size() * byteSize;
	}
}

void parse_asset_node(Graph &graph, const Node &node)
{
	if (node.type != NODETYPE_Asset) return;

	auto &asset = graph.getAssetNode(std::string(node.name));
	for (const auto &kv : node.settings) {
		if (kv.key == "imageplane" && parse_bool(kv.value)) {
		}
		if (kv.key == "indices") {
			for (size_t i = 0; i < kv.value.size();) {
				uint32_t idx = std::atoi(
				    std::string(parse_next_token(kv.value, i)).data());
				asset.objects.meshData.perTriangle.indices.push_back(idx);
			}
		}
		if (kv.key == "indextype")
			asset.indexType = parse_indextype(kv.value);
		if (kv.key == "attributes") {
			auto attributes = kv.value;
			for (size_t i = 0; i < attributes.size();) {
				auto name = parse_next_token(attributes, i);
				asset.vertexAttributes.push_back(
				    graph.vertexAttributeNodeMap[std::string(name)]);
			}
		}
	}
}

void parse_shader_node(Graph &graph, const Node &node)
{
	if (node.type != NODETYPE_Shader) return;
	auto &shaderNode = graph.getShaderNode(std::string(node.name));
	for (const auto &kv : node.settings) {
		if (kv.key == "vertex") shaderNode.vertexShader = kv.value;
		if (kv.key == "fragment") shaderNode.fragmentShader = kv.value;
	}
}

void parse_pipeline_node(Graph &graph, const Node &node)
{
	if (node.type != NODETYPE_Pipeline) return;
	for (const auto &kv : node.settings) {
		auto &pipelineNode = graph.getPipelineNode(std::string(node.name));
		if (kv.key == "assets") {
			for (size_t i = 0; i < kv.value.size();) {
				uint32_t assetNodeIdx = graph.assetNodeMap[std::string(
				    parse_next_token(kv.value, i))];
				pipelineNode.assets.emplace_back(assetNodeIdx);
			}
		}
		if (kv.key == "ubo") {
			pipelineNode.uniformBuffers.emplace_back(
				graph.uboNodeMap[std::string(kv.value)]);
		}
		if (kv.key == "shader") {
			pipelineNode.shaderNodeIdx =
				graph.shaderNodeMap[std::string(kv.value)];
		}
		if (kv.key == "pushconstants") {
			for (size_t i = 0; i < kv.value.size();) {
				uint32_t size = std::atoi(
				    std::string(parse_next_token(kv.value, i)).data());
				pipelineNode.pushConstants.push_back(size);
			}
		}
	}
}

void parse_renderpass_node(Graph &     graph,
                           const Node &node,
                           uint32_t    width,
                           uint32_t    height)
{
	if (node.type != NODETYPE_RenderPass) return;
	auto &renderpass = graph.getRenderPassNode(std::string(node.name));
	for (const auto &kv : node.settings) {
		if (kv.key == "depth") { renderpass.depth = parse_bool(kv.value); }
		if (kv.key == "clearcolor") {
			glm::vec4 col;
			size_t    i{0}, j{0};
			auto      outputs = kv.value;
			while (i < outputs.size()) {
				col[j++] = std::atof(
					std::string(parse_next_token(outputs, i)).data());
			}
			renderpass.clearSettings.color = col;
			renderpass.clearSettings.clear = true;
		}

		if (kv.key == "cleardepth") {
			renderpass.clearSettings.depth =
				std::atof(std::string(kv.value).data());
			renderpass.clearSettings.clear = true;
		}

		if (kv.key == "pipelines") {
			for (size_t i = 0; i < kv.value.size();) {
				auto pipeline_name = parse_next_token(kv.value, i);
				auto pipeline_idx = graph.pipelineNodeMap[std::string(kv.value)];
				renderpass.pipelines.push_back(pipeline_idx);
			}
		}
	}
}

std::vector<hashmap<std::string_view, uint32_t>> parse_renderpass_outputs(
    Graph &                  graph,
    const std::vector<Node> &nodes,
    uint32_t                 width,
    uint32_t                 height)
{
	std::vector<hashmap<std::string_view, uint32_t>> outputMap;
	for (const auto &node : nodes) {
		if (node.type != NODETYPE_RenderPass) continue;
		auto &renderPassNode =
		    graph.renderPassNodes[graph.renderPassNodeMap[std::string(
		        node.name)]];
		outputMap.emplace_back();
		for (const auto &kv : node.settings) {
			if (kv.key != "outputs") continue;

			size_t i{0};
			auto   outputs = kv.value;
			//the last "outputs" wins
			renderPassNode.outputs.clear();
			while (i < outputs.size()) {
				auto output_name = parse_next_token(outputs, i);
				outputMap.back().insert(output_name, renderPassNode.outputs.size());
				renderPassNode.outputs.push_back(graph.imageNodeMap[std::string(output_name)]);
			}
		}
	}
	return outputMap;
}

void parse_pipeline_inputs(
    Graph &                                                graph,
    const std::vector<Node> &                              nodes,
    const std::vector<hashmap<std::string_view, uint32_t>> outputMap,
    uint32_t                                               width,
    uint32_t                                               height)
{
	for (const auto &node : nodes) {
		if (node.type != NODETYPE_Pipeline) continue;
		auto &pipelineNode = graph.getPipelineNode(std::string(node.name));
		for (const auto &kv : node.settings) {
			if (kv.key != "inputs") continue;

			size_t i{0};
			auto   inputs = kv.value;
			while (i < inputs.size()) {
				auto input_image = parse_next_token(inputs, i);
				auto imageIdx = graph.imageNodeMap[std::string(input_image)];
				pipelineNode.inputs.push_back(imageIdx);
			}
		}
	}
}

template<typename T>
void maybe_create_node(std::vector<T> &                rendergraph_nodes,
                       hashmap<std::string, uint32_t> &map,
                       const Node &                    parser_node)
{
	uint32_t idx;
	if (map.contains(parser_node.name)) {
		idx = map[parser_node.name]; 
	}
	else {
		idx = rendergraph_nodes.size();
		rendergraph_nodes.emplace_back();
	}
	map.insert(parser_node.name, idx);
	rendergraph_nodes[idx].name = parser_node.name;
}

void parse_graph(Graph &            graph,
                 std::vector<Node> &nodes,
                 uint32_t           width,
                 uint32_t           height)
{
	for (const auto &node : nodes) {
		switch (node.type) {
		case NODETYPE_Asset:
		{
			maybe_create_node(graph.assetNodes, graph.assetNodeMap, node);
			break;
		}
		case NODETYPE_VertexAttribute:
		{
			maybe_create_node(
			    graph.vertexAttributeNodes, graph.vertexAttributeNodeMap, node);
			break;
		}
		case NODETYPE_RenderPass:
		{
			size_t idx;
			if (graph.renderPassNodeMap.contains(node.name)) {
				idx = graph.renderPassNodeMap[node.name]; 
			}
			else {
				idx = graph.renderPassNodes.size();
				graph.renderPassNodes.emplace_back(node.name, width, height);
			}
			graph.renderPassNodeMap.insert(node.name, idx);
			break;
		}

		case NODETYPE_UniformBuffer:
		{
			maybe_create_node(graph.uniformBufferNodes, graph.uboNodeMap, node);
			break;
		}
		
		case NODETYPE_Shader:
		{
			maybe_create_node(graph.shaderNodes, graph.shaderNodeMap, node);
			break;
		}
		case NODETYPE_Image:
		{
			maybe_create_node(graph.imageNodes, graph.imageNodeMap, node);
			break;
		}
		case NODETYPE_Pipeline:
		{
			maybe_create_node(graph.pipelineNodes, graph.pipelineNodeMap, node);
			break;
		}
		}

		parse_vertexattribute_node(graph, node);
		parse_asset_node(graph, node);
		parse_ubo_node(graph, node);
		parse_image_node(graph, node);
		parse_shader_node(graph, node);
		parse_renderpass_node(graph, node, width, height);
		parse_pipeline_node(graph, node);
	}

	auto outputMap = parse_renderpass_outputs(graph, nodes, width, height);
	parse_pipeline_inputs(graph, nodes, outputMap, width, height);
}
}  // namespace

Graph load_graph(std::string filename, uint32_t width, uint32_t height)
{
	std::vector<Node> nodes;
	parse_file(filename, nodes);

	RenderGraph::Graph graph;
	parse_graph(graph, nodes, width, height);
	return graph;
}
