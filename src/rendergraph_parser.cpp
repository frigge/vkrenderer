#include "rendergraph_parser.h"
#include "hashmap.h"

#include "parser_base.h"

using namespace RenderGraph;

using namespace cfg;
namespace
{
enum NodeType
{
	NODETYPE_VertexAttribute,
	NODETYPE_Asset,
	NODETYPE_RenderPass,
	NODETYPE_Buffer,
	NODETYPE_Shader,
	NODETYPE_Image,
	NODETYPE_Pipeline,
	NODETYPE_DescriptorSet,
	NODETYPE_AccelerationStructure
};

NodeType parse_type(std::string_view str)
{
	if (str == "VertexAttribute") return NODETYPE_VertexAttribute;
	if (str == "Asset") return NODETYPE_Asset;
	if (str == "RenderPass") return NODETYPE_RenderPass;
	if (str == "Shader") return NODETYPE_Shader;
	if (str == "Buffer") return NODETYPE_Buffer;
	if (str == "Image") return NODETYPE_Image;
	if (str == "Pipeline") return NODETYPE_Pipeline;
	if (str == "DescriptorSet") return NODETYPE_DescriptorSet;
	if (str == "AccelerationStructure") return NODETYPE_AccelerationStructure;

	auto msg = fmt::format("Unknown Node Type: {}", str);
	throw std::runtime_error(msg);
}

vk::Format parse_format(std::string_view str)
{
	if (str == "rgba8") return vk::Format::eR8G8B8A8Unorm;
	if (str == "rgba16") return vk::Format::eR16G16B16A16Sfloat;
	if (str == "rgba32") return vk::Format::eR32G32B32A32Sfloat;
	if (str == "rgb32") return vk::Format::eR32G32B32Sfloat;
	if (str == "rg32") return vk::Format::eR32G32Sfloat;

	auto msg = fmt::format("Unknown format: {}", str);
	throw std::runtime_error(msg);
}

vk::IndexType parse_indextype(std::string_view str)
{
	if (str == "uint32") return vk::IndexType::eUint32;
	if (str == "uint16") return vk::IndexType::eUint16;

	auto msg = fmt::format("Unknown index type: {}", str);
	throw std::runtime_error(msg);
}

vk::BlendFactor parse_blendfactor(std::string_view str)
{
	if (str == "src_alpha") return vk::BlendFactor::eSrcAlpha;
	if (str == "one_minus_src_alpha") return vk::BlendFactor::eOneMinusSrcAlpha;
	if (str == "zero") return vk::BlendFactor::eZero;
	if (str == "one") return vk::BlendFactor::eOne;

	auto msg = fmt::format("Unknown blend factor: {}", str);
	throw std::runtime_error(msg);
}

PipelineType parse_pipeline_type(std::string_view str)
{
	if (str == "graphics") return PipelineType::Graphics;
	if (str == "compute") return PipelineType::Compute;
	if (str == "raytracing") return PipelineType::Raytracing;

	auto msg = fmt::format("Unknown Pipeline type: {}", str);
	throw std::runtime_error(msg);
}

vk::ShaderStageFlagBits parse_shader_stage(std::string_view str)
{
	if (str == "allgraphics") return vk::ShaderStageFlagBits::eAllGraphics;
	if (str == "vertex") return vk::ShaderStageFlagBits::eVertex;
	if (str == "fragment") return vk::ShaderStageFlagBits::eFragment;
	if (str == "compute") return vk::ShaderStageFlagBits::eCompute;
	if (str == "raygen") return vk::ShaderStageFlagBits::eRaygenNV;
	if (str == "intersection") return vk::ShaderStageFlagBits::eIntersectionNV;
	if (str == "closesthit") return vk::ShaderStageFlagBits::eClosestHitNV;
	if (str == "anyhit") return vk::ShaderStageFlagBits::eAnyHitNV;

	auto msg = fmt::format("Unknown Shader Stage: {}", str);
	throw std::runtime_error(msg);
}

void parse_buffer_nodes(Graph &graph, const std::vector<Node> &nodes)
{
	for (const auto &node : nodes) {
		if (node.type != NODETYPE_Buffer) continue;
		for (const auto &kv : node.settings) {
			if (kv.key == "size") {
				size_t size      = std::atoi(std::string(kv.value).data());
				auto & uboNode   = graph.getBufferNode(std::string(node.name));
				uboNode.byteSize = size;
			}
		}
	}
}

void parse_acceleration_structure_nodes(Graph &graph, const std::vector<Node> &nodes)
{
	for (const auto &node : nodes) {
		if (node.type != NODETYPE_AccelerationStructure) continue;
		for (const auto &kv : node.settings) {
			auto &accelerationStructureNode =
			    graph.getAccelerationStructureNode(std::string(node.name));
			if (kv.key == "asset") {
				accelerationStructureNode.asset =
				    std::atoi(std::string(kv.value).data());
			}
		}
	}
}

void parse_image_nodes(Graph &graph, const std::vector<Node> &nodes)
{
	for (const auto &node : nodes) {
		if (node.type != NODETYPE_Image) continue;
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
				imageNode.width = std::atoi(
				    std::string(parse_next_token(kv.value, i)).c_str());
				imageNode.height = std::atoi(
				    std::string(parse_next_token(kv.value, i)).c_str());
			}
		}
	}
}

void parse_vertexattribute_nodes(Graph &graph, const std::vector<Node> &nodes)
{
	for (const auto &node : nodes) {
		if (node.type != NODETYPE_VertexAttribute) continue;
		auto &vertexAttribute = graph.getVertexAttributeNode(std::string(node.name));

		size_t byteSize{0};
		for (const auto &kv : node.settings) {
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
}

void parse_asset_nodes(Graph &graph, const std::vector<Node> &nodes)
{
	for (const auto &node : nodes) {
		if (node.type != NODETYPE_Asset) continue;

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
}

void parse_shader_nodes(Graph &graph, const std::vector<Node> &nodes)
{
	for (const auto &node : nodes) {
		if (node.type != NODETYPE_Shader) continue;
		auto &shaderNode = graph.getShaderNode(std::string(node.name));
		for (const auto &kv : node.settings) {
			if (kv.key == "path") shaderNode.byteCodeFileName = kv.value;
		}
	}
}

void parse_descriptorset_nodes(Graph &graph, const std::vector<Node> &nodes)
{
	for (const auto &node : nodes) {
		if (node.type != NODETYPE_DescriptorSet) continue;
		auto &descriptorSetNode =
		    graph.getDescriptorSetNode(std::string(node.name));
		for (const auto &kv : node.settings) {
			if (kv.key == "ubos") {
				for (size_t i = 0; i < kv.value.size();) {
					std::string name(parse_next_token(kv.value, i));
					auto &      bufferNode = graph.getBufferNode(name);
					bufferNode.usage |= VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT;
					vk::ShaderStageFlags shaderStages{
					    vk::ShaderStageFlagBits::eAllGraphics};
					if (kv.value[i] == ':') {
						shaderStages = vk::ShaderStageFlags();
						auto value = parse_until_space(kv.value, ++i);
						for (size_t j = 0; j < value.size();) {
							shaderStages |= parse_shader_stage(
							    parse_next_token(value, j));
						}
					}
					descriptorSetNode.uniformBuffers.push_back(
					    {get_node_idx(graph.bufferNodeMap, "BufferNode", name),
					     shaderStages});
				}
			}

			if (kv.key == "storagebuffers") {
				for (size_t i = 0; i < kv.value.size();) {
					std::string name(parse_next_token(kv.value, i));
					auto &      bufferNode = graph.getBufferNode(name);
					bufferNode.usage |= VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT;
					vk::ShaderStageFlags shaderStages{
					    vk::ShaderStageFlagBits::eAllGraphics};
					if (kv.value[i] == ':') {
						shaderStages = vk::ShaderStageFlags();
						auto value = parse_until_space(kv.value, ++i);
						for (size_t j = 0; j < value.size();) {
							shaderStages |= parse_shader_stage(
							    parse_next_token(value, j));
						}
					}
					descriptorSetNode.storageBuffers.push_back(
					    {get_node_idx(graph.bufferNodeMap, "BufferNode", name),
					     shaderStages});
				}
			}
			if (kv.key == "textures") {
				for (size_t i = 0; i < kv.value.size();) {
					std::string name(parse_next_token(kv.value, i));
					vk::ShaderStageFlags shaderStages{
					    vk::ShaderStageFlagBits::eAllGraphics};
					if (kv.value[i] == ':') {
						shaderStages = vk::ShaderStageFlags();
						auto value = parse_until_space(kv.value, ++i);
						for (size_t j = 0; j < value.size();) {
							shaderStages |= parse_shader_stage(
							    parse_next_token(value, j));
						}
					}
					descriptorSetNode.textures.push_back(
					    {get_node_idx(graph.imageNodeMap, "ImageNode", name),
					     shaderStages});
				}
			}
			if (kv.key == "storageimages") {
				for (size_t i = 0; i < kv.value.size();) {
					std::string name(parse_next_token(kv.value, i));
					vk::ShaderStageFlags shaderStages{
					    vk::ShaderStageFlagBits::eAllGraphics};
					if (kv.value[i] == ':') {
						shaderStages = vk::ShaderStageFlags();
						auto value = parse_until_space(kv.value, ++i);
						for (size_t j = 0; j < value.size();) {
							shaderStages |= parse_shader_stage(
							    parse_next_token(value, j));
						}
					}
					descriptorSetNode.storageImages.push_back(
					    {get_node_idx(graph.imageNodeMap, "ImageNode", name),
					     shaderStages});
				}
			}
			if (kv.key == "accelerationstructures") {
				for (size_t i = 0; i < kv.value.size();) {
					std::string name (parse_next_token(kv.value, i));
					vk::ShaderStageFlags shaderStages{
					    vk::ShaderStageFlagBits::eAllGraphics};
					if (kv.value[i] == ':') {
						shaderStages = vk::ShaderStageFlags();
						auto value = parse_until_space(kv.value, ++i);
						for (size_t j = 0; j < value.size();) {
							shaderStages |= parse_shader_stage(
							    parse_next_token(value, j));
						}
					}
					descriptorSetNode.accelerationStructures.push_back(
					    {get_node_idx(graph.accelerationStructureNodeMap,
					                  "AccelerationStructureNode",
					                  name),
					     shaderStages});
				}
			}
		}
	}
}

void parse_pipeline_nodes(Graph &graph, const std::vector<Node> &nodes)
{
	for (const auto &node : nodes) {
		if (node.type != NODETYPE_Pipeline) continue;
		for (const auto &kv : node.settings) {
			auto &pipelineNode = graph.getPipelineNode(std::string(node.name));
			if (kv.key == "assets") {
				for (size_t i = 0; i < kv.value.size();) {
					uint32_t assetNodeIdx = graph.assetNodeMap[std::string(
							parse_next_token(kv.value, i))];
					pipelineNode.assets.emplace_back(assetNodeIdx);
				}
			}
			if (kv.key == "color_blend_factors") {
				size_t i{0};
				pipelineNode.colorBlendFactors.src = parse_blendfactor(parse_next_token(kv.value, i));
				pipelineNode.colorBlendFactors.dst = parse_blendfactor(parse_next_token(kv.value, i));
			}
			if (kv.key == "alpha_blend_factors") {
				size_t i{0};
				pipelineNode.alphaBlendFactors.src = parse_blendfactor(parse_next_token(kv.value, i));
				pipelineNode.alphaBlendFactors.dst = parse_blendfactor(parse_next_token(kv.value, i));
			}
			if (kv.key == "type") {
				pipelineNode.type = parse_pipeline_type(kv.value);
			}
			if (kv.key == "shaders") {
				pipelineNode.shaders.clear();
				for (size_t i = 0; i < kv.value.size();) {
					auto idx = get_node_idx(graph.shaderNodeMap,
					                        "Shader",
					                        parse_next_token(kv.value, i));

					auto stage = parse_next_token(kv.value, ++i);
					auto entry = parse_next_token(kv.value, ++i);
					pipelineNode.shaders.push_back(
					    {idx, parse_shader_stage(stage), std::string(entry)});
				}
			}
			if (kv.key == "pushconstants") {
				pipelineNode.pushConstants.clear();
				for (size_t i = 0; i < kv.value.size();) {
					uint32_t size = std::atoi(
						std::string(parse_next_token(kv.value, i)).data());
					pipelineNode.pushConstants.push_back(size);
				}
			}
			if (kv.key == "descriptorsets") {
				pipelineNode.descriptorSets.clear();
				for (size_t i = 0; i < kv.value.size();) {
					auto idx = get_node_idx(graph.descriptorSetNodeMap,
					                        "DescriptorSet",
					                        parse_next_token(kv.value, i));
					pipelineNode.descriptorSets.push_back(idx);
				}
			}
		}
	}
}

void parse_renderpass_nodes(Graph &                  graph,
                            const std::vector<Node> &nodes,
                            uint32_t                 width,
                            uint32_t                 height)
{
	for (const auto &node : nodes) {
		if (node.type != NODETYPE_RenderPass) continue;
		auto &renderPassNode = graph.getRenderPassNode(std::string(node.name));
		for (const auto &kv : node.settings) {
			if (kv.key == "depth") { renderPassNode.depth = parse_bool(kv.value); }
			if (kv.key == "clearcolor") {
				glm::vec4 col;
				size_t    i{0}, j{0};
				auto      outputs = kv.value;
				while (i < outputs.size()) {
					col[j++] = std::atof(
						std::string(parse_next_token(outputs, i)).data());
				}
				renderPassNode.clearSettings.color = col;
				renderPassNode.clearSettings.clear = true;
			}

			if (kv.key == "dependencies") {
				for (size_t i = 0; i < kv.value.size();) {
					uint32_t depIdx =
					    get_node_idx(graph.renderPassNodeMap,
					                 "RenderPass",
					                 parse_next_token(kv.value, i));
					renderPassNode.dependencies.add(depIdx);
				}
			}

			if (kv.key == "cleardepth") {
				renderPassNode.clearSettings.depth =
					std::atof(std::string(kv.value).data());
				renderPassNode.clearSettings.clear = true;
			}

			if (kv.key == "enabled") {
				renderPassNode.enabled = parse_bool(kv.value);
			}

			if (kv.key == "outputs") {
				size_t i{0};
				auto   outputs = kv.value;
				// the last "outputs" wins
				renderPassNode.outputs.clear();
				while (i < outputs.size()) {
					auto output_name = parse_next_token(outputs, i);
					renderPassNode.outputs.push_back(
					    graph.imageNodeMap[std::string(output_name)]);
				}
			}

			if (kv.key == "pipelines") {
				for (size_t i = 0; i < kv.value.size();) {
					auto pipeline_idx =
					    get_node_idx(graph.pipelineNodeMap,
					                 "PipelinesNode",
					                 parse_next_token(kv.value, i));
					renderPassNode.pipelines.push_back(pipeline_idx);
				}
			}
		}
	}
}

template<typename T>
void maybe_create_node(std::vector<T> &                rendergraph_nodes,
                       hashmap<std::string, uint32_t> &map,
                       Node &                          parser_node)
{
	if (map.contains(parser_node.name))
		return;

	uint32_t idx = rendergraph_nodes.size();
	rendergraph_nodes.emplace_back();
	rendergraph_nodes[idx].name = parser_node.name;
	map.insert(parser_node.name, idx);
}

void parse_graph(Graph &            graph,
                 std::vector<Node> &nodes,
                 uint32_t           width,
                 uint32_t           height)
{
	for (auto &node : nodes) {
		node.type = parse_type(node.type_string);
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

		case NODETYPE_Buffer:
		{
			maybe_create_node(graph.bufferNodes, graph.bufferNodeMap, node);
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
		case NODETYPE_DescriptorSet:
		{
			maybe_create_node(graph.descriptorSetNodes, graph.descriptorSetNodeMap, node);
			break;
		}
		case NODETYPE_AccelerationStructure:
		{
			maybe_create_node(graph.accelerationStructureNodes,
			                  graph.accelerationStructureNodeMap,
			                  node);
			break;
		}
		}

	}

	parse_vertexattribute_nodes(graph, nodes);
	parse_image_nodes(graph, nodes);
	parse_buffer_nodes(graph, nodes);
	parse_shader_nodes(graph, nodes);

	parse_asset_nodes(graph, nodes);
	parse_acceleration_structure_nodes(graph, nodes);
	parse_pipeline_nodes(graph, nodes);
	parse_descriptorset_nodes(graph, nodes);

	parse_renderpass_nodes(graph, nodes, width, height);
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
