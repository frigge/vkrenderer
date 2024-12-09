#include <vulkan/vulkan_core.h>
#include "vulkan_include.h"

#define PARSER_BASE_IMPL
#include "rendergraph.h"
#include "rendergraph_parser.h"
#include "hashmap.h"

using namespace RenderGraph;
namespace cfg
{
enum NodeType
{
	NODETYPE_Ignore,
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

NodeType parse_node_type(const Node &node)
{
	if (node.type_string == "Include" || node.type_string.empty()) return NODETYPE_Ignore;
	
	if (node.type_string == "VertexAttribute") return NODETYPE_VertexAttribute;
	if (node.type_string == "Asset") return NODETYPE_Asset;
	if (node.type_string == "RenderPass") return NODETYPE_RenderPass;
	if (node.type_string == "Shader") return NODETYPE_Shader;
	if (node.type_string == "Buffer") return NODETYPE_Buffer;
	if (node.type_string == "Image") return NODETYPE_Image;
	if (node.type_string == "Pipeline") return NODETYPE_Pipeline;
	if (node.type_string == "DescriptorSet") return NODETYPE_DescriptorSet;
	if (node.type_string == "AccelerationStructure")
		return NODETYPE_AccelerationStructure;

	String msg;
	msg.format("Unknown Node Type: %s", node.type_string.begin());
	report_error_and_exit(report_parser_error(node.parser_state, msg));

	return NODETYPE_Ignore;
}

vk::Format parse_format(StringView str)
{
	if (str == "r8u") return vk::Format::eR8Uint;
	if (str == "r8") return vk::Format::eR8Unorm;
	if (str == "rg8") return vk::Format::eR8G8Snorm;
	if (str == "rgba8") return vk::Format::eR8G8B8A8Unorm;

	if (str == "r16u") return vk::Format::eR16Uint;
	if (str == "r16") return vk::Format::eR16Sfloat;
	if (str == "rgba16") return vk::Format::eR16G16B16A16Sfloat;

	if (str == "r32") return vk::Format::eR32Sfloat;
	if (str == "d32") return vk::Format::eD32Sfloat;
	if (str == "rg32") return vk::Format::eR32G32Sfloat;
	if (str == "rg16") return vk::Format::eR16G16Sfloat;
	if (str == "rgb32") return vk::Format::eR32G32B32Sfloat;
	if (str == "rgba32") return vk::Format::eR32G32B32A32Sfloat;

	if (str == "r32i") return vk::Format::eR32Sint;
	if (str == "r32u") return vk::Format::eR32Uint;

	printf("Unknown format: %s\n", String(str).begin());
	assert(false);
	exit(EXIT_FAILURE);
}

vk::Filter parse_filter_type(StringView str)
{
	if (str == "linear") return vk::Filter::eLinear;
	if (str == "nearest") return vk::Filter::eNearest;

	printf("Unknown filter type: %s\n", String(str).begin());
	assert(false);
	exit(EXIT_FAILURE);
}

vk::IndexType parse_indextype(StringView str)
{
	if (str == "uint32") return vk::IndexType::eUint32;
	if (str == "uint16") return vk::IndexType::eUint16;

	printf("Unknown index type: %s\n", String(str).begin());
	assert(false);
	exit(EXIT_FAILURE);
}

vk::BlendFactor parse_blendfactor(StringView str)
{
	if (str == "src_alpha") return vk::BlendFactor::eSrcAlpha;
	if (str == "one_minus_src_alpha") return vk::BlendFactor::eOneMinusSrcAlpha;
	if (str == "zero") return vk::BlendFactor::eZero;
	if (str == "one") return vk::BlendFactor::eOne;

	printf("Unknown blend factor: %s\n", String(str).begin());
	assert(false);
	exit(EXIT_FAILURE);
}

PipelineType parse_pipeline_type(StringView str)
{
	if (str == "graphics") return PipelineType::Graphics;
	if (str == "compute") return PipelineType::Compute;
	if (str == "raytracing") return PipelineType::Raytracing;
	if (str == "none") return PipelineType::None;

	printf("Unknown Pipeline type: %s\n", String(str).begin());
	assert(false);
	exit(EXIT_FAILURE);
}

vk::ShaderStageFlagBits parse_shader_stage(ParserState &state, StringView str)
{
    if (str == "all") return vk::ShaderStageFlagBits::eAll;
	if (str == "allgraphics") return vk::ShaderStageFlagBits::eAllGraphics;
	if (str == "vertex") return vk::ShaderStageFlagBits::eVertex;
	if (str == "fragment") return vk::ShaderStageFlagBits::eFragment;
    if (str == "compute") return vk::ShaderStageFlagBits::eCompute;
    if (str == "geometry") return vk::ShaderStageFlagBits::eGeometry;
	if (str == "raygen") return vk::ShaderStageFlagBits::eRaygenKHR;
	if (str == "intersection") return vk::ShaderStageFlagBits::eIntersectionKHR;
	if (str == "closesthit") return vk::ShaderStageFlagBits::eClosestHitKHR;
	if (str == "anyhit") return vk::ShaderStageFlagBits::eAnyHitKHR;
    if (str == "miss") return vk::ShaderStageFlagBits::eMissKHR;
    if (str == "task") return vk::ShaderStageFlagBits::eTaskEXT;
    if (str == "mesh") return vk::ShaderStageFlagBits::eMeshEXT;

	String msg;
	msg.format("Unknown Shader Stage: %s", String(str).begin());
	report_error_and_exit(report_parser_error(state, msg));
	return vk::ShaderStageFlagBits::eVertex;
}

vk::ShaderStageFlags parse_shader_stage_flags(ParserState &value_parser)
{
	vk::ShaderStageFlags shaderStages{vk::ShaderStageFlagBits::eAllGraphics};
	if (value_parser.str[value_parser.i] == ':') {
		shaderStages = vk::ShaderStageFlags();
		advance(value_parser);
		ParserState stages_parser = value_parser;
		auto value = parse_until_space(value_parser);
		stages_parser.str = value;
		stages_parser.i = 0;
		for (; stages_parser.i < value.size();) {
			shaderStages |= parse_shader_stage(
			    stages_parser, parse_next_token(stages_parser).str);
		}
	}
	return shaderStages;
}

void parse_buffer_nodes(Graph &graph, Parser &parser)
{
	for (const auto &node : parser.nodes) {
		if (node.type != NODETYPE_Buffer) continue;
		for (const auto &kv : node.settings.list) {
			auto &bufferNode = graph.getBufferNode(node.name.begin());
			if (kv.key == "size") {
				size_t size     = parse_int(kv.value);
				bufferNode.size = size;
			} else if (kv.key == "per_swapchain_image") {
				printf("WARNING: (%s) per_swapchain_image is deprecated\n", node.name.begin());
			} else if (kv.key == "transfer_destination" && parse_bool(kv.value)) {
				bufferNode.usage |= VK_BUFFER_USAGE_TRANSFER_DST_BIT;
			} else if (kv.key == "transfer_source" && parse_bool(kv.value)) {
				bufferNode.usage |= VK_BUFFER_USAGE_TRANSFER_SRC_BIT;
			} else if (kv.key == "external") {
				bufferNode.external = parse_bool(kv.value);
			} else if (kv.key == "hostvisible") {
				bufferNode.host_visible = parse_bool(kv.value);
			} else if (kv.key == "device_address" && parse_bool(kv.value)) {
				bufferNode.usage |= VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT;
			} else if (kv.key == "cuda_visible") {
				bufferNode.cuda_visible = parse_bool(kv.value);
			} else {
				auto msg = String().format("Unknown key: %s", kv.key.begin());
				report_error_and_exit(
				    report_parser_error(kv.value_parser, msg));
			}
		}
	}
}

void parse_acceleration_structure_nodes(Graph &graph, Parser &parser)
{
	for (auto &node : parser.nodes) {
		if (node.type != NODETYPE_AccelerationStructure) continue;
		for (auto &kv : node.settings.list) {
			kv.value_parser.str = kv.value;
			auto &accelerationStructureNode =
			    graph.getAccelerationStructureNode(node.name.begin());
			if (kv.key == "instancedata") {
				auto idx =
				    get_node_idx(graph.bufferNodeMap,
				                 "BufferNode",
				                  kv.value,
				                 report_parser_error(kv.value_parser, ""));

				graph.bufferNodes[idx].usage |=
				    VK_BUFFER_USAGE_ACCELERATION_STRUCTURE_BUILD_INPUT_READ_ONLY_BIT_KHR;
				accelerationStructureNode.instanceDataIdx = idx;
			}
			if (kv.key == "asset") {
				accelerationStructureNode.asset =
				    get_node_idx(graph.assetNodeMap,
				                 "AssetNode",
				                  kv.value,
				                 report_parser_error(kv.value_parser, ""));
				auto &assetNode =
				    graph.assetNodes[accelerationStructureNode.asset];
				// hardcode first vertex attribute of asset for position for now
				// TODO find nicer way to map vertex position buffer
				auto &vertexAttributeNode = graph.vertexAttributeNodes.sub(
				    assetNode.vertexAttributes[0]);

				auto &vertexBufferNode =
				    graph.bufferNodes[vertexAttributeNode.bufferIdx];
				auto &indexBufferNode =
				    graph.bufferNodes[assetNode.indexBufferIdx];
				vertexBufferNode.usage |=
				    VK_BUFFER_USAGE_ACCELERATION_STRUCTURE_BUILD_INPUT_READ_ONLY_BIT_KHR;
				indexBufferNode.usage |=
				    VK_BUFFER_USAGE_ACCELERATION_STRUCTURE_BUILD_INPUT_READ_ONLY_BIT_KHR;
			}
			if (kv.key == "scratch") {
				auto idx =
					get_node_idx(graph.bufferNodeMap,
					             "BufferNode",
					              kv.value,
					             report_parser_error(kv.value_parser, ""));
				graph.bufferNodes[idx].usage |=
					VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT;
				accelerationStructureNode.scratchBufferIdx = idx;
			}
			if (kv.key == "staging") {
				auto idx =
					get_node_idx(graph.bufferNodeMap,
					             "BufferNode",
					              kv.value,
					             report_parser_error(kv.value_parser, ""));
				graph.bufferNodes[idx].usage |= VK_BUFFER_USAGE_TRANSFER_SRC_BIT;
				accelerationStructureNode.stagingBufferIdx = idx;
			}
			if (kv.key == "top_level_storage") {
				auto idx =
					get_node_idx(graph.bufferNodeMap,
					             "BufferNode",
					              kv.value,
					             report_parser_error(kv.value_parser, ""));
				graph.bufferNodes[idx].usage |=
					VK_BUFFER_USAGE_ACCELERATION_STRUCTURE_STORAGE_BIT_KHR;
				accelerationStructureNode.topLevelAccelBufferIdx = idx;
			}
			if (kv.key == "bottom_level_storage") {
				auto idx =
					get_node_idx(graph.bufferNodeMap,
					             "BufferNode",
					              kv.value,
					             report_parser_error(kv.value_parser, ""));
				graph.bufferNodes[idx].usage |=
					VK_BUFFER_USAGE_ACCELERATION_STRUCTURE_STORAGE_BIT_KHR;
				accelerationStructureNode.bottomLevelAccelBufferIdx = idx;
			}
			if (kv.key == "transformations") {
				auto idx =
					get_node_idx(graph.bufferNodeMap,
					             "BufferNode",
					              kv.value,
					             report_parser_error(kv.value_parser, ""));
				
				graph.bufferNodes[idx].usage |=
					VK_BUFFER_USAGE_ACCELERATION_STRUCTURE_BUILD_INPUT_READ_ONLY_BIT_KHR | VK_BUFFER_USAGE_TRANSFER_DST_BIT;
				accelerationStructureNode.transformationsIdx = idx;
			}
		}
	}
}

void parse_image_nodes(Graph &graph, Parser &parser)
{
	for (auto &node : parser.nodes) {
		if (node.type != NODETYPE_Image) continue;
		auto &imageNode = graph.getImageNode(node.name.begin());
		for (auto &kv : node.settings.list) {
			if (kv.key == "size") {
				int dim = 0;
				for (kv.value_parser.str = kv.value;
				     kv.value_parser.i < kv.value.size();
				     ++dim) {
					int value =
					    parse_int(parse_next_token(kv.value_parser).str);
					switch (dim) {
					case 0: imageNode.width = value; break;
					case 1: imageNode.height = value; break;
					case 2: imageNode.depth = value; break;
					default:
						report_error_and_exit(report_parser_error(
						    kv.value_parser, "Too many dimensions"));
					}
				}
				imageNode.inherit_swapchain_resolution = ImageNode::NONE;
			}
			else if (kv.key == "levels") {
				if (kv.value == "full" || kv.value == "all") {
					imageNode.levels = ~0;
				} else {
					imageNode.levels = parse_int(kv.value);
				}
			} else if (kv.key == "cube") {
				imageNode.cube = parse_bool(kv.value);
			} else if (kv.key == "arraysize") {
				imageNode.array_size = parse_int(kv.value);
			} else if (kv.key == "layers") {
				imageNode.layers = parse_int(kv.value);
			} else if (kv.key == "format") {
				imageNode.format = parse_format(kv.value);
			} else if (kv.key == "transfer_destination") {
				imageNode.usage |= VK_IMAGE_USAGE_TRANSFER_DST_BIT;
			} else if (kv.key == "transfer_source") {
				imageNode.usage |= VK_IMAGE_USAGE_TRANSFER_SRC_BIT;
			} else if (kv.key == "per_swapchain_image") {
				printf("WARNING: (%s) per_swapchain_image is deprecated\n",
				       node.name.begin());

			} else if (kv.key == "cuda_visible") {
				imageNode.cuda_visible = parse_bool(kv.value);
			} else if (kv.key == "sampled") {
				if (parse_bool(kv.value)) {
					imageNode.usage |= VK_IMAGE_USAGE_SAMPLED_BIT;
				}
			} else if (kv.key == "inherit_swapchain_resolution"
					   || kv.key == "inherit_resolution") {
				imageNode.inherit_swapchain_resolution =
				    parse_bool(kv.value) ? ImageNode::SWAPCHAIN
				                         : ImageNode::NONE;
			} else {
				String msg;
				msg.format("Unknown key: %s", kv.key.begin());
				report_error_and_exit(
				    report_parser_error(kv.value_parser, msg));
			}
		}
	}
}

void parse_vertexattribute_nodes(Graph &graph, Parser &parser)
{
	for (auto &node : parser.nodes) {
		if (node.type != NODETYPE_VertexAttribute) continue;
		auto &vertexAttribute = graph.getVertexAttributeNode(node.name.begin());

		for (auto &kv : node.settings.list) {
			if (kv.key == "format") {
				for (kv.value_parser.str = kv.value;
				     kv.value_parser.i < kv.value.size();) {
					auto format =
					    parse_format(parse_next_token(kv.value_parser).str);
					vertexAttribute.formats.add(format);
				}
			}
			else if (kv.key == "buffer") {
				kv.value_parser.str = kv.value;
				auto bufferName     = parse_next_token(kv.value_parser).str;
				vertexAttribute.bufferIdx =
				    get_node_idx(graph.bufferNodeMap,
				                 "BufferNode",
				                  bufferName,
				                 report_parser_error(kv.value_parser, ""));

				auto &bufferNode = graph.bufferNodes[vertexAttribute.bufferIdx];
				bufferNode.usage |= VK_BUFFER_USAGE_TRANSFER_DST_BIT |
				                    VK_BUFFER_USAGE_VERTEX_BUFFER_BIT;
			}
			else {
				String msg;
				msg.format("Unknown key: %s", kv.key.begin());
				report_error_and_exit(
				    report_parser_error(kv.value_parser, msg));
			}
		}
	}
}

void parse_asset_nodes(Graph &graph, Parser &parser)
{
	for (auto &node : parser.nodes) {
		if (node.type != NODETYPE_Asset) continue;

		auto &asset = graph.getAssetNode(node.name.begin());
		for (auto &kv : node.settings.list) {
			if (kv.key == "transformations") {
				asset.transformationBufferIdx =
				    get_node_idx(graph.bufferNodeMap,
				                 "BufferNode",
				                  kv.value,
				                 report_parser_error(kv.value_parser, ""));
			} else if (kv.key == "indirect_buffer") {
				asset.indirectBufferIdx =
				    get_node_idx(graph.bufferNodeMap,
				                 "BufferNode",
				                  kv.value,
				                 report_parser_error(kv.value_parser, ""));

				auto &indirectBufferNode =
				    graph.bufferNodes[asset.indirectBufferIdx];
				indirectBufferNode.usage |= VK_BUFFER_USAGE_INDIRECT_BUFFER_BIT;
			} else if (kv.key == "index_buffer") {
				asset.indexBufferIdx = get_node_idx(
				    graph.bufferNodeMap,
				    "BufferNode",
				     kv.value,
				    report_parser_error(kv.value_parser, ""));

				auto &indexBufferNode = graph.bufferNodes[asset.indexBufferIdx];
				indexBufferNode.usage |= VK_BUFFER_USAGE_TRANSFER_DST_BIT |
				                         VK_BUFFER_USAGE_INDEX_BUFFER_BIT;
			}
			else if (kv.key == "indextype")
				asset.indexType = parse_indextype(kv.value);
			else if (kv.key == "attributes") {
				asset.vertexAttributes.clear();
				for (kv.value_parser.str = kv.value;
				     kv.value_parser.i < kv.value_parser.str.size();) {
					auto name = parse_next_token(kv.value_parser).str;
					asset.vertexAttributes.add(
					    get_node_idx(graph.vertexAttributeNodes.map,
					                 "VertexAttributeNode",
					                  name,
					                 report_parser_error(kv.value_parser, "")));
				}
			}
			else {
				report_error_and_exit(report_parser_error(
				    kv.value_parser,
				    String()
				        .format("Unknown key: %s", kv.key.begin())
				        .begin()));
			}
		}
	}
}

void parse_shader_nodes(Graph &graph, Parser &parser)
{
	for (const auto &node : parser.nodes) {
		if (node.type != NODETYPE_Shader) continue;
		auto &shaderNode = graph.getShaderNode(node.name.begin());
		for (const auto &kv : node.settings.list) {
			if (kv.key == "path") shaderNode.byteCodeFileName = kv.value.begin();
			else {
				report_error_and_exit(report_parser_error(
				    kv.value_parser,
				    String()
				        .format("Unknown key: %s", kv.key.begin())
				        .begin()));
			}
		}
	}
}

void parse_descriptorset_nodes(Graph &graph, Parser &parser)
{
	for (auto &node : parser.nodes) {
		if (node.type != NODETYPE_DescriptorSet) continue;
		auto &descriptorSetNode =
		    graph.getDescriptorSetNode(node.name.begin());
		for (auto &kv : node.settings.list) {
			uint32_t bindingOffset = descriptorSetNode.descriptors.size();

			if (kv.key == "ubos") {
				for (kv.value_parser.str = kv.value;
				     kv.value_parser.i < kv.value.size();) {
					auto str_name = parse_next_token(kv.value_parser).str;
					auto bufferNodeIdx =
					    get_node_idx(graph.bufferNodeMap,
					                 "BufferNode",
					                  str_name,
					                 report_parser_error(kv.value_parser, ""));

					auto &bufferNode = graph.bufferNodes[bufferNodeIdx];
					bufferNode.usage |= VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT;
					vk::ShaderStageFlags shaderStages =
					    parse_shader_stage_flags(kv.value_parser);
					descriptorSetNode.descriptors.add(
					    {bufferNodeIdx,
					     bindingOffset++,
					     vk::DescriptorType::eUniformBuffer,
					     shaderStages});
				}
			}

			else if (kv.key == "storagebuffers") {
				for (kv.value_parser.str = kv.value;
				     kv.value_parser.i < kv.value.size();) {
					auto name = parse_next_token(kv.value_parser).str;
					vk::ShaderStageFlags shaderStages =
					    parse_shader_stage_flags(kv.value_parser);
					auto bufferNodeIdx =
					    get_node_idx(graph.bufferNodeMap,
					                 "BufferNode",
					                  name,
					                 report_parser_error(kv.value_parser, ""));

					auto &bufferNode = graph.bufferNodes[bufferNodeIdx];
					bufferNode.usage |= VK_BUFFER_USAGE_STORAGE_BUFFER_BIT;

					descriptorSetNode.descriptors.add(
					    {bufferNodeIdx,
					     bindingOffset++,
					     vk::DescriptorType::eStorageBuffer,
					     shaderStages});
				}
			}
			else if (kv.key == "textures") {
				for (kv.value_parser.str = kv.value;
				     kv.value_parser.i < kv.value.size();) {
					uint32_t baseMipLevel = 0;
					uint32_t layer_start  = 0;
					uint32_t layer_end    = ~0u;
					auto     nameToken    = parse_next_token(kv.value_parser);
					auto next_token = peek_next_token(kv.value_parser);
					if (next_token.type == Token::Type::OpenAngleBracket) {
						skip_next_token(kv.value_parser);
						auto mipToken = parse_next_token(kv.value_parser);

						assert_token_type(kv.value_parser,
						                  mipToken,
						                  Token::Type::Number);
						baseMipLevel = parse_int(mipToken.str);

						assert_token_type(kv.value_parser,
						                  parse_next_token(kv.value_parser),
						                  Token::Type::CloseAngleBracket);
					} else if (next_token.type ==
					           Token::Type::OpenParens) {
						skip_next_token(kv.value_parser);
						auto layer_start_token =
						    parse_next_token(kv.value_parser);

						assert_token_type(kv.value_parser,
						                  layer_start_token,
						                  Token::Type::Number);

						layer_start = parse_int(layer_start_token.str);
						auto next_token = parse_next_token(kv.value_parser);
						if (next_token.type == Token::Type::Comma) {
							auto layer_end_token = parse_next_token(kv.value_parser);
							assert_token_type(kv.value_parser,
							                  layer_end_token,
							                  Token::Type::Number);
							layer_end = parse_int(layer_end_token.str);
						}
						assert_token_type(kv.value_parser,
						                  peek_next_token(kv.value_parser),
						                  Token::Type::CloseParens);
						skip_next_token(kv.value_parser);
					}
					else {
						assert_token_type(
						    kv.value_parser, next_token, Token::Type::Colon);
					}
					vk::ShaderStageFlags shaderStages =
					    parse_shader_stage_flags(kv.value_parser);

					auto imageIdx =
					    get_node_idx(graph.imageNodeMap,
					                 "ImageNode",
					                  nameToken.str,
					                 report_parser_error(kv.value_parser, ""));

					graph.imageNodes[imageIdx].usage |=
					    VK_IMAGE_USAGE_SAMPLED_BIT;

					descriptorSetNode.descriptors.add(
					    {(uint32_t)descriptorSetNode.imageViewMeta.size(),
					     bindingOffset++,
					     vk::DescriptorType::eCombinedImageSampler,
					     shaderStages});

					descriptorSetNode.imageViewMeta.add(
					    {imageIdx, baseMipLevel, ~0u, layer_start, layer_end});
				}
			}
			else if (kv.key == "storageimages") {
				for (kv.value_parser.str = kv.value;
				     kv.value_parser.i < kv.value.size();) {
					uint32_t baseMipLevel  = 0;
					uint32_t mipLevelCount = 1;
					auto     nameToken     = parse_next_token(kv.value_parser);
					if (peek_next_token(kv.value_parser).type ==
					    Token::Type::OpenAngleBracket) {
						skip_next_token(kv.value_parser);

						auto mipToken = parse_next_token(kv.value_parser);
						assert_token_type(
						    kv.value_parser, mipToken, Token::Type::Number);
						baseMipLevel = parse_int(mipToken.str);

						if (peek_next_token(kv.value_parser).type ==
						    Token::Type::Comma) {
							skip_next_token(kv.value_parser);
							auto range_end_token =
							    parse_next_token(kv.value_parser);
							uint32_t range_end = parse_int(range_end_token.str);
							assert(range_end > baseMipLevel);
							mipLevelCount = range_end - baseMipLevel;
						}
						assert_token_type(kv.value_parser,
						                  parse_next_token(kv.value_parser),
						                  Token::Type::CloseAngleBracket);
					}
					auto imageIdx =
					    get_node_idx(graph.imageNodeMap,
					                 "ImageNode",
					                  nameToken.str,
					                 report_parser_error(kv.value_parser, ""));

					vk::ShaderStageFlags shaderStages =
					    parse_shader_stage_flags(kv.value_parser);

					graph.imageNodes[imageIdx].usage |= VK_IMAGE_USAGE_STORAGE_BIT;

					descriptorSetNode.descriptors.add(
					    {(uint32_t)descriptorSetNode.imageViewMeta.size(),
					     bindingOffset++,
					     vk::DescriptorType::eStorageImage,
					     shaderStages});

					descriptorSetNode.imageViewMeta.add(
					    {imageIdx, baseMipLevel, mipLevelCount});
				}
			}
			else if (kv.key == "accelerationstructures") {
				for (kv.value_parser.str = kv.value;
				     kv.value_parser.i < kv.value.size();) {
					auto name = parse_next_token(kv.value_parser).str;
					vk::ShaderStageFlags shaderStages =
					    parse_shader_stage_flags(kv.value_parser);
					descriptorSetNode.descriptors.add(
					    {get_node_idx(graph.accelerationStructureNodeMap,
					                  "AccelerationStructureNode",
					                   name,
					                  report_parser_error(kv.value_parser, "")),
					     bindingOffset++,
					     vk::DescriptorType::eAccelerationStructureKHR,
					     shaderStages});
				}
			}
			else if (kv.key == "sampler") {
				descriptorSetNode.samplerFilter = parse_filter_type(kv.value);
			}
			else {
				String msg;
				msg.format("Unknown key: %s", kv.key.begin());
				report_error_and_exit(
				    report_parser_error(kv.value_parser, msg.begin()));
			}
		}
	}
}

vk::PolygonMode parse_polygon_mode(ParserState &state, StringView str)
{
	if (str == "fill") { return vk::PolygonMode::eFill; }
	if (str == "line") { return vk::PolygonMode::eLine; }
	if (str == "point") { return vk::PolygonMode::ePoint; }
	String msg;
	msg.format("Unknown Polygon Mode: %s", String(str).begin());
	report_error_and_exit(report_parser_error(state, msg.begin()));

	return vk::PolygonMode::eFill;
}

vk::CullModeFlagBits parse_cull_mode(ParserState &state, StringView str)
{
	if (str == "front") { return vk::CullModeFlagBits::eFront; }
	if (str == "back") { return vk::CullModeFlagBits::eBack; }
	String msg;
	msg.format("Unknown Polygon Mode: %s", String(str).begin());
	report_error_and_exit(report_parser_error(state, msg.begin()));

	return vk::CullModeFlagBits::eNone;
}

vk::PrimitiveTopology parse_topology(ParserState &state, StringView str)
{
	if (str == "triangle_list") { return vk::PrimitiveTopology::eTriangleList; }
	if (str == "point_list") { return vk::PrimitiveTopology::ePointList; }
	if (str == "line_list") { return vk::PrimitiveTopology::eLineList; }
	if (str == "line_strip") { return vk::PrimitiveTopology::eLineStrip; }
	String msg;
	msg.format("Unknown Topology: %s", String(str).begin());
	report_error_and_exit(report_parser_error(state, msg.begin()));
	return {};
}

void parse_pipeline_nodes(Graph &graph, Parser &parser)
{
	for (auto &node : parser.nodes) {
		if (node.type != NODETYPE_Pipeline) continue;
		for (auto &kv : node.settings.list) {
			auto &pipelineNode = graph.getPipelineNode(node.name.begin());
			if (kv.key == "assets") {
				for (kv.value_parser.str = kv.value;
				     kv.value_parser.i < kv.value.size();) {
					auto name = parse_next_token(kv.value_parser).str;
					uint32_t assetNodeIdx =
					    get_node_idx(graph.assetNodeMap,
					                 "AssetNode",
					                 name,
					                 report_parser_error(kv.value_parser, ""));
					pipelineNode.assets.add(assetNodeIdx);
				}
			} else if (kv.key == "polygonmode") {
				pipelineNode.polygonMode =
				    parse_polygon_mode(kv.value_parser, kv.value);
			} else if (kv.key == "cullmode") {
				pipelineNode.cullMode = parse_cull_mode(kv.value_parser, kv.value);
			} else if (kv.key == "topology") {
				pipelineNode.topology =
				    parse_topology(kv.value_parser, kv.value);
			} else if (kv.key == "color_blend_factors") {
				kv.value_parser.str = kv.value;
				pipelineNode.colorBlendFactors.src =
				    parse_blendfactor(parse_next_token(kv.value_parser).str);
				pipelineNode.colorBlendFactors.dst =
				    parse_blendfactor(parse_next_token(kv.value_parser).str);
			} else if (kv.key == "linewidth") {
				pipelineNode.lineWidth = std::atof(kv.value.begin());
			} else if (kv.key == "alpha_blend_factors") {
				kv.value_parser.str = kv.value;
				pipelineNode.alphaBlendFactors.src =
				    parse_blendfactor(parse_next_token(kv.value_parser).str);
				pipelineNode.alphaBlendFactors.dst =
				    parse_blendfactor(parse_next_token(kv.value_parser).str);
			} else if (kv.key == "type") {
				pipelineNode.type = parse_pipeline_type(kv.value);
			} else if (kv.key == "maxrecursiondepth") {
				pipelineNode.maxRecursionDepth =
				    std::atoi(String(kv.value).begin());
			} else if (kv.key == "shaderbindingtable") {
				pipelineNode.bindingTableNodeIdx =
				    get_node_idx(graph.bufferNodeMap,
				                 "BufferNode",
				                 kv.value,
				                 report_parser_error(kv.value_parser, ""));

				auto &bufferNode =
				    graph.bufferNodes[pipelineNode.bindingTableNodeIdx];
				bufferNode.usage |=
				    VK_BUFFER_USAGE_SHADER_BINDING_TABLE_BIT_KHR;
			} else if (kv.key == "shaders") {
				pipelineNode.shaders.clear();
				for (kv.value_parser.str = kv.value;
				     kv.value_parser.i < kv.value.size();) {
					auto name = parse_next_token(kv.value_parser).str;
					auto idx =
					    get_node_idx(graph.shaderNodeMap,
					                 "Shader",
					                 name,
					                 report_parser_error(kv.value_parser, ""));

					auto stage_parser = kv.value_parser;
					if (kv.value_parser.str[kv.value_parser.i] != ':')
						report_error_and_exit(report_parser_error(
						    kv.value_parser, "missing shader stage"));
					stage_parser.str =
					    parse_next_token(advance(kv.value_parser)).str;
					if (kv.value_parser.str[kv.value_parser.i] != ':')
						report_error_and_exit(report_parser_error(
						    kv.value_parser, "missing entry point"));
					auto entry = parse_next_token(advance(kv.value_parser)).str;
					pipelineNode.shaders.add(
					    {idx,
					     parse_shader_stage(stage_parser, stage_parser.str),
					     String(entry)});
				}
			} else if (kv.key == "pushconstants") {
				pipelineNode.pushConstants.clear();
				for (kv.value_parser.str = kv.value;
				     kv.value_parser.i < kv.value.size();) {
					uint32_t size = std::atoi(
					    String(parse_next_token(kv.value_parser).str).begin());

					auto stage_parser = kv.value_parser;
					if (kv.value_parser.str[kv.value_parser.i] != ':')
						report_error_and_exit(report_parser_error(
						    kv.value_parser, "missing shader stage"));
					stage_parser.str =
					    parse_next_token(advance(kv.value_parser)).str;
					pipelineNode.pushConstants.add(
					    {size,
					     parse_shader_stage(stage_parser, stage_parser.str)});
				}
			} else if (kv.key == "descriptorsets") {
				pipelineNode.descriptorSets.clear();

				for (kv.value_parser.str = kv.value;
				     kv.value_parser.i < kv.value.size();) {
					auto name = parse_next_token(kv.value_parser).str;
					auto idx =
					    get_node_idx(graph.descriptorSetNodeMap,
					                 "DescriptorSet",
					                 name,
					                 report_parser_error(kv.value_parser, ""));
					pipelineNode.descriptorSets.add(idx);
					++graph.descriptorSetNodes[idx].usage_cnt;
				}
			} else if (kv.key == "compute_threads") {
				pipelineNode.compute_threads = parse_int(kv.value);
			} else if (kv.key == "enabled") {
				pipelineNode.enabled = parse_bool(kv.value);
			} else {
				String msg;
				msg.format("Unknown key: %s", kv.key.begin());
				report_error_and_exit(
				    report_parser_error(kv.value_parser, msg.begin()));
			}
		}
	}
}

vk::ImageLayout parse_image_layout(ParserState state, StringView str)
{
	if (str == "shaderreadonlyoptimal")
		return vk::ImageLayout::eShaderReadOnlyOptimal;
	if (str == "depthstencilattachment")
		return vk::ImageLayout::eDepthStencilAttachmentOptimal;
	if (str == "general")
		return vk::ImageLayout::eGeneral;

	String msg;
	msg.format("Unknown Image Layout: \"%s\"", String(str).begin());
	report_error_and_exit(report_parser_error(state, msg.begin()));

	return vk::ImageLayout::eUndefined;
}

void parse_renderpass_nodes(Graph &graph, Parser &parser)
{
	for (auto &node : parser.nodes) {
		if (node.type != NODETYPE_RenderPass) continue;
		uint32_t renderPassNodeIdx = graph.renderPassNodeMap[node.name.begin()];
		auto &renderPassNode = graph.renderPassNodes[renderPassNodeIdx];
		for (auto &kv : node.settings.list) {
			kv.value_parser.str = kv.value;
			if (kv.key == "depthimage") {
				renderPassNode.depthImageIdx =
				    get_node_idx(graph.imageNodeMap,
				                 "ImageNode",
				                 kv.value,
				                 report_parser_error(kv.value_parser, ""));
				auto &imageNode =
				    graph.imageNodes[renderPassNode.depthImageIdx];
				imageNode.usage |= VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT;
				imageNode.inherit_swapchain_resolution = ImageNode::RENDERPASS;
				imageNode.renderPassIdx                = renderPassNodeIdx;
			} else if (kv.key == "inherit_swapchain_resolution") {
				renderPassNode.inherit_swapchain_resolution = parse_bool(kv.value);
			} else if (kv.key == "size") {
				renderPassNode.width =
				    parse_int(parse_next_token(kv.value_parser).str);
				renderPassNode.height = renderPassNode.width;
				if (peek_next_token(kv.value_parser).type == Token::Type::Number) {
					renderPassNode.height =
					    parse_int(parse_next_token(kv.value_parser).str);
				}
				renderPassNode.inherit_swapchain_resolution = false;
			} else if (kv.key == "clearcolor") {
				glm::vec4 col;
				size_t    j{0};
				for (; kv.value_parser.i < kv.value.size();) {
					col[j++] = std::atof(
					    String(parse_next_token(kv.value_parser).str).begin());
				}
				renderPassNode.clearSettings.color       = col;
				renderPassNode.clearSettings.clear_color = true;
			}

			else if (kv.key == "dependencies") {		
				if (peek_next_token(kv.value_parser).type != Token::Type::Plus) {
						renderPassNode.dependencies.clear();
				} else {
					skip_next_token(kv.value_parser);
				}

				for (; kv.value_parser.i < kv.value.size();) {
					auto token = parse_next_token(kv.value_parser);

					uint32_t depIdx =
					    get_node_idx(graph.renderPassNodeMap,
					                 "RenderPass",
					                 token.str,
					                 report_parser_error(kv.value_parser, ""));
					renderPassNode.dependencies.add(depIdx);
				}
			}

			else if (kv.key == "cleardepth") {
				renderPassNode.clearSettings.clear_depth =
				    ClearValueType::DontCare;
				auto token = parse_next_token(kv.value_parser);
				if (token.type == Token::Type::Number) {
					renderPassNode.clearSettings.depth =
					    std::atof(String(token.str).begin());
					renderPassNode.clearSettings.clear_depth =
					    ClearValueType::Clear;
				} else if (token.type == Token::Type::Name) {
					if (token.str == "load") {
						renderPassNode.clearSettings.clear_depth =
						    ClearValueType::Load;
					}
				}
			}

			else if (kv.key == "enabled") {
				renderPassNode.enabled = parse_bool(kv.value);
			}

			else if (kv.key == "outputs") {
				// the last "outputs" wins
				renderPassNode.outputs.clear();
				for (; kv.value_parser.i < kv.value.size();) {
					String name = String(parse_next_token(kv.value_parser).str);
					auto   imageNodeIdx =
					    get_node_idx(graph.imageNodeMap,
					                 "ImageNode",
					                 name,
					                 report_parser_error(kv.value_parser, ""));

					uint32_t baseMipLevel = 0;
					if (peek_next_token(kv.value_parser).type ==
					    Token::Type::OpenAngleBracket) {
						skip_next_token(kv.value_parser);

						auto mipToken = parse_next_token(kv.value_parser);
						assert_token_type(
						    kv.value_parser, mipToken, Token::Type::Number);
						baseMipLevel = parse_int(mipToken.str);

						assert_token_type(kv.value_parser,
						                  parse_next_token(kv.value_parser),
						                  Token::Type::CloseAngleBracket);
					}

					renderPassNode.addOutput(imageNodeIdx, baseMipLevel);
				}
			}

			else if (kv.key == "pipelines") {
				renderPassNode.pipelines.clear();
				for (; kv.value_parser.i < kv.value.size();) {
					auto name         = parse_next_token(kv.value_parser).str;
					auto pipeline_idx =
					    get_node_idx(graph.pipelineNodeMap,
					                 "PipelineNode",
					                  name,
					                 report_parser_error(kv.value_parser, ""));
					renderPassNode.pipelines.add(pipeline_idx);
					auto &pipelineNode = graph.pipelineNodes[pipeline_idx];
					pipelineNode.renderPassIdx = renderPassNodeIdx;
				}
			} else {
				String msg;
				msg.format("Unknown key: %s", kv.key.begin());
				report_error_and_exit(
				    report_parser_error(kv.value_parser, msg));
			}
		}
		for (uint32_t imgNodeIdx : renderPassNode.outputs) {
			auto &imgNode  = graph.imageNodes[imgNodeIdx];
			imgNode.width  = renderPassNode.width;
			imgNode.height = renderPassNode.height;
		}
	}
}

//TODO either pointer or reference
template<typename T>
void maybe_create_node(Graph                     *graph,
                       Renderer                  *renderer,
                       Array<T>                  &rendergraph_nodes,
                       hashmap<String, uint32_t> &map,
                       Node                      &parser_node)
{
	if (map.contains(parser_node.name)) return;

	if (parser_node.is_override) {
		String msg;
		msg.format("Overwritten Node %s not previously defined",
		           parser_node.name.begin());
		report_error_and_exit(
		    report_parser_error(parser_node.parser_state, msg));
	}

	uint32_t idx = rendergraph_nodes.size();
	rendergraph_nodes.add(T());

	rendergraph_nodes[idx].graph    = graph;
	rendergraph_nodes[idx].renderer = renderer;
	rendergraph_nodes[idx].name     = parser_node.name;
	map.insert(parser_node.name, idx);
}

Graph* parse_render_graph(Renderer *renderer, Parser &parser, uint32_t window_count)
{
	auto graph = new Graph(renderer, parser, window_count);
	for (auto &node : parser.nodes) {
		node.type = parse_node_type(node);
		if (node.type == NODETYPE_Ignore) continue;
		switch (node.type) {
		case NODETYPE_Asset:
		{
			maybe_create_node<AssetNode>(
			    graph, renderer, graph->assetNodes, graph->assetNodeMap, node);
			break;
		}
		case NODETYPE_VertexAttribute:
		{
			maybe_create_node<VertexAttributeNode>(
				graph,
				renderer,
			    graph->vertexAttributeNodes.list,
			    graph->vertexAttributeNodes.map,
			    node);
			break;
		}
		case NODETYPE_RenderPass: {
			maybe_create_node<RenderPassNode>(
				graph,
				renderer,
			    graph->renderPassNodes, graph->renderPassNodeMap, node);
			break;
		}

		case NODETYPE_Buffer:
		{
			maybe_create_node<BufferNode>(
				graph,
				renderer,
			    graph->bufferNodes, graph->bufferNodeMap, node);
			break;
		}
		
		case NODETYPE_Shader:
		{
			maybe_create_node<ShaderNode>(
				graph,
				renderer,
			    graph->shaderNodes, graph->shaderNodeMap, node);
			break;
		}
		case NODETYPE_Image:
		{
			maybe_create_node<ImageNode>(
				graph,
				renderer,
			    graph->imageNodes, graph->imageNodeMap, node);
			break;
		}
		case NODETYPE_Pipeline:
		{
			maybe_create_node<PipelineNode>(
				graph,
				renderer,
			    graph->pipelineNodes, graph->pipelineNodeMap, node);
			break;
		}
		case NODETYPE_DescriptorSet:
		{
			maybe_create_node<DescriptorSetNode>(
				graph,
				renderer,
			    graph->descriptorSetNodes, graph->descriptorSetNodeMap, node);
			break;
		}
		case NODETYPE_AccelerationStructure:
		{
			maybe_create_node<AccelerationStructureNode>(
				graph,
				renderer,
			    graph->accelerationStructureNodes,
			    graph->accelerationStructureNodeMap,
			    node);
			break;
		}
		}

	}

	parse_image_nodes(*graph, parser);
	parse_buffer_nodes(*graph, parser);

	parse_vertexattribute_nodes(*graph, parser);
	parse_shader_nodes(*graph, parser);

	parse_asset_nodes(*graph, parser);
	parse_acceleration_structure_nodes(*graph, parser);
	parse_pipeline_nodes(*graph, parser);
	parse_descriptorset_nodes(*graph, parser);

	parse_renderpass_nodes(*graph, parser);
	return graph;
}
}
