#include <fstream>
#include "rendergraph.h"

using namespace RenderGraph;

void ImageNode::createImage(Graph *   graph,
                            Renderer *renderer,
                            uint32_t  width,
                            uint32_t  height)
{
	for (int i = 0; i < renderer->ctx.swapchain.images.size(); ++i) {
		if (name == "swapchain") {
			format = renderer->ctx.getSwapchainFormat().format;
			views.push_back(*renderer->ctx.swapchain.views[i]);
		} else {
			auto imageUsage = vk::ImageUsageFlagBits::eColorAttachment |
			        vk::ImageUsageFlagBits::eSampled;
			if (transferDst) imageUsage |= vk::ImageUsageFlagBits::eTransferDst;

			graph->imageStore.emplace_back(
			    renderer->ctx.allocator,
			    *renderer->ctx.dev,
			    width,
			    height,
			    1,
			    vk::Format(format),
				imageUsage,
			    vk::ImageAspectFlagBits::eColor);

			renderer->ctx.setColorImageLayoutTransition(
			    graph->imageStore.back().image,
			    1,
			    vk::ImageLayout::eUndefined,
			    vk::ImageLayout::eShaderReadOnlyOptimal);

			views.push_back(graph->imageStore.back().view);
		}
	}
}

void AssetNode::createGeometryBuffers(Graph *graph, Renderer *renderer)
{
	for (const auto &attribIdx : vertexAttributes) {
		auto &attrib = graph->vertexAttributeNodes[attribIdx];
		if (attrib.size > 0 &&! attrib.buffer.buffer.buffer) {
			attrib.buffer = VertexBuffer(renderer->ctx.allocator, attrib.size);
		}
		if (!attrib.data.empty()) {
			RenderGraph::AssetNode::uploadData(
			    renderer, attrib.data, attrib.buffer);
		}
	}
}

void AssetNode::bindAttributes(Graph *           graph,
                               Renderer *        renderer,
                               RenderPassNode *  renderPassNode,
                               vk::CommandBuffer cmd)
{
	std::vector<vk::Buffer>     buffers;
	std::vector<vk::DeviceSize> offsets;
	buffers.reserve((vertexAttributes.size()));
	for (auto &attribIdx : vertexAttributes) {
		auto &attrib = graph->vertexAttributeNodes[attribIdx];
		buffers.push_back(attrib.buffer.buffer.buffer);
		offsets.push_back(0);
	}

	cmd.bindVertexBuffers(0, buffers, offsets);
	cmd.bindIndexBuffer(indexBuffer.buffer.buffer, 0, indexType);
}

void AssetNode::uploadGeometry(Graph *graph, Renderer *renderer)
{
	if (objects.meshData.perTriangle.indices.empty())
		return;
	indexBuffer = IndexBuffer(
	    renderer->ctx.allocator,
	    objects.meshData.perTriangle.indices.size() * sizeof(uint32_t));

	RenderGraph::AssetNode::uploadData(
	    renderer, objects.meshData.perTriangle.indices, indexBuffer);
}

void AssetNode::uploadTexture(Renderer *renderer, Texture &tx, Image &img)
{
	auto device    = *renderer->ctx.dev;
	auto allocator = renderer->ctx.allocator;

	StagingBuffer stagingBuffer(allocator, tx.size());

	{
		BufferMapper mapper(device, stagingBuffer);
		std::memcpy(mapper.data, tx.data(), stagingBuffer.info.size);
	}

	renderer->ctx.setColorImageLayoutTransition(
	    img.image,
	    tx.levels(),
	    vk::ImageLayout::eUndefined,
	    vk::ImageLayout::eTransferDstOptimal);

	std::vector<vk::BufferImageCopy> copyRegions;
	vk::DeviceSize                   offset{0};
	for (int i = 0; i < tx.levels(); ++i) {
		copyRegions.emplace_back();
		copyRegions.back()
		    .setBufferOffset(offset)
		    .setImageExtent({tx.width(i), tx.height(i), 1})
		    .imageSubresource.setAspectMask(vk::ImageAspectFlagBits::eColor)
		    .setMipLevel(i)
		    .setLayerCount(1);
		offset += tx.size(i);
	}

	renderer->ctx.copyBufferToImage(
	    stagingBuffer.buffer.buffer, img.image, copyRegions);

	renderer->ctx.setColorImageLayoutTransition(
	    img.image,
	    tx.levels(),
	    vk::ImageLayout::eTransferDstOptimal,
	    vk::ImageLayout::eShaderReadOnlyOptimal);
}

vk::ImageView AssetNode::loadTexture(Renderer *          renderer,
                                     const std::string & filepath,
                                     std::vector<Image> &texture_storage)
{
	Texture    tx(filepath);
	vk::Format format = (vk::Format)tx.format();

	texture_storage.emplace_back(
	    renderer->ctx.allocator,
	    *renderer->ctx.dev,
	    tx.width(),
	    tx.height(),
	    tx.levels(),
	    format,
	    vk::ImageUsageFlagBits::eSampled | vk::ImageUsageFlagBits::eTransferDst,
	    vk::ImageAspectFlagBits::eColor);

	uploadTexture(renderer, tx, texture_storage.back());

	return texture_storage.back().view;
}

void AssetNode::loadTextures(Graph *graph, Renderer *renderer)
{
	if (objects.textures.empty())
		return;

	uint32_t i = 0;
	for (const auto &tx : objects.textures) {
		auto objIdx = material_to_object_mapping[i];
		if (!tx.albedo.empty()) {
			auto albedo = loadTexture(renderer, tx.albedo, graph->imageStore);
			albedoViews.push_back(albedo);
			textureIndices.albedo[objIdx] = i;
		}
		if (!tx.specular.empty()) {
			auto specular = loadTexture(renderer, tx.specular, graph->imageStore);
			specularViews.push_back(specular);
			textureIndices.specular[objIdx] = i;
		}
		++i;
	}
	auto lastAlbedoView   = albedoViews.back();
	auto lastSpecularView = specularViews.back();

	// fill up views so that we have the expected amount of descriptors
	auto nalbedoViews   = albedoViews.size();
	auto nspecularViews = specularViews.size();
	for (int i = 0; i < (MAX_TEXTURES - nalbedoViews); ++i) {
		albedoViews.push_back(lastAlbedoView);
	}

	for (int i = 0; i < (MAX_TEXTURES - nspecularViews); ++i) {
		specularViews.push_back(lastSpecularView);
	}

	for (size_t i = 0; i < renderer->ctx.swapchain.images.size() - 1; ++i) {
		for (size_t j = 0; j < MAX_TEXTURES; ++j) {
			albedoViews.push_back(albedoViews[j]);
			specularViews.push_back(specularViews[j]);
		}
	}

	if (!objects.textures.empty()) {
		txIndicesBuffer = UniformBuffer(renderer->ctx.allocator,
		                                sizeof(textureIndices));

		for (size_t i = 0; i < renderer->ctx.swapchain.images.size();
		     ++i) {
			txIndicesBufferRefs.push_back(txIndicesBuffer.buffer);
		}
	}

	{
		auto device = *renderer->ctx.dev;

		BufferMapper mapper(device, txIndicesBuffer);
		std::memcpy(mapper.data, &textureIndices, sizeof(TextureIndices));
	}
}

void AssetNode::initGeometry(Graph *graph, Renderer *renderer)
{
	createGeometryBuffers(graph, renderer);
	uploadGeometry(graph, renderer);

	if (objects.object_names.empty())
		return;

	std::vector<VkDrawIndexedIndirectCommand> hostIndirectBuffer(
	    objects.meshData.perObject.firstIndex.size());

	material_to_object_mapping.resize(objects.textures.size());
	std::memset(material_to_object_mapping.data(),
	            0,
	            sizeof(uint32_t) * objects.textures.size());

	for (int i = 0; i < objects.meshData.perObject.firstIndex.size(); ++i) {
		hostIndirectBuffer[i] = VkDrawIndexedIndirectCommand{
		    .indexCount    = objects.meshData.perObject.triangleCnt[i] * 3,
		    .instanceCount = 1,
		    .firstIndex    = objects.meshData.perObject.firstIndex[i],
		    .vertexOffset  = 0,
		    .firstInstance = 0};

		// associate materials / textures
		auto matIdx =
		    objects.meshData.perTriangle
		        .materials[objects.meshData.perObject.firstIndex[i] / 3];

		if (matIdx < material_to_object_mapping.size())
			material_to_object_mapping[matIdx] = i;
	}

	size_t indirectBufferSize = objects.meshData.perObject.vertexCnt.size() *
	                            sizeof(VkDrawIndexedIndirectCommand);
	indirectBuffer = Buffer(renderer->ctx.allocator,
	                        indirectBufferSize,
	                        vk::BufferUsageFlagBits::eIndirectBuffer,
	                        HostVisible::flags);

	{
		auto device = *renderer->ctx.dev;

		BufferMapper mapper(device, indirectBuffer);
		std::memcpy(mapper.data, hostIndirectBuffer.data(), indirectBufferSize);
	}
}

void AssetNode::init(Graph *graph, Renderer *renderer)
{
	std::memset(&textureIndices, ~0, sizeof(TextureIndices));

	initGeometry(graph, renderer);
	loadTextures(graph, renderer);
}

void UniformBufferNode::createBuffer(Renderer *renderer)
{
	for (size_t i = 0; i < renderer->ctx.swapchain.images.size(); ++i) {
		buffers.push_back(UniformBuffer(renderer->ctx.allocator, byteSize));
		bufferRefs.push_back(buffers.back().buffer);
	}
}

std::vector<uint32_t> ShaderNode::readShader(std::string filepath) const
{
	std::ifstream file(filepath, std::ios::binary | std::ios::ate);
	if (!file.is_open()) {
		throw std::runtime_error(
		    fmt::format("could not open shader file %s", filepath));
	}

	uint32_t size = file.tellg();
	file.seekg(0);
	std::vector<uint32_t> code(size / sizeof(uint32_t));
	file.read((char*)code.data(), size);

	return code;
}

std::vector<uint32_t> ShaderNode::getVertexShaderByteCode()
{
	if (!vertexShader.empty())
		return readShader(vertexShader);
	return vertexShaderByteCode;
}

std::vector<uint32_t> ShaderNode::getFragmentShaderByteCode()
{
	if (!fragmentShader.empty())
		return readShader(fragmentShader);
	return fragmentShaderByteCode;
}

void PipelineNode::init(Graph *   graph,
                        Renderer *renderer)
{
	auto &pass = renderer->passes[idx];
	auto &shaderNode = graph->shaderNodes[shaderNodeIdx];
	pass.pipeline.addShader(vk::ShaderStageFlagBits::eVertex,
	                        shaderNode.getVertexShaderByteCode());
	pass.pipeline.addShader(vk::ShaderStageFlagBits::eFragment,
	                        shaderNode.getFragmentShaderByteCode());

	for (auto uboNodeIdx : uniformBuffers) {
		auto &ubo = graph->uniformBufferNodes[uboNodeIdx];
		pass.pipeline.addUniformBufferBinding(renderer->ctx, ubo.bufferRefs);
	}

	hashmap<std::string, bool> addedAttributes;
	for (auto assetNodeIdx : assets) {
		auto &asset = graph->assetNodes[assetNodeIdx];
		asset.init(graph, renderer);

		if (!asset.albedoViews.empty())
			pass.pipeline.addTextureBinding(renderer->ctx, asset.albedoViews);

		if (!asset.specularViews.empty())
			pass.pipeline.addTextureBinding(renderer->ctx, asset.specularViews);

		if (!asset.txIndicesBufferRefs.empty())
			pass.pipeline.addUniformBufferBinding(renderer->ctx,
			                                      asset.txIndicesBufferRefs);

		for (const auto &attribIdx : asset.vertexAttributes) {
			auto &attrib = graph->vertexAttributeNodes[attribIdx];
			if (!addedAttributes.contains(attrib.name)) {
				addedAttributes.insert(attrib.name, true);
				size_t stride{0};
				uint32_t binding =
				    pass.pipeline.vertexAttributes.bindingDescriptions.size();
				for (auto format : attrib.formats) {
					size_t size{0};
					if (format == vk::Format::eR8G8B8A8Unorm) {
						size = sizeof(uint32_t);
					} else if (format == vk::Format::eR32G32B32Sfloat) {
						size = sizeof(float) * 3;
					} else if (format == vk::Format::eR32G32Sfloat) {
						size = sizeof(float) * 2;
					}
					pass.pipeline.addVertexAttribute(binding, format, stride);
					stride += size;
				}
				pass.pipeline.addVertexBinding(stride);
			}
		}
	}

	for (auto imageIdx : inputs) {
		auto &image = graph->imageNodes[imageIdx];
		assert(image.views.size());
		pass.pipeline.addTextureBinding(renderer->ctx, image.views);
	}
}

RenderPassNode::RenderPassNode(std::string name, uint32_t width, uint32_t height) :
	name(name), width(width), height(height)
{
}

void RenderPassNode::initImages(Graph *graph, Renderer *renderer)
{
	for (auto imageIdx : outputs) {
		auto &imageNode = graph->imageNodes[imageIdx];
		if (imageNode.views.empty()) {
			uint32_t w = imageNode.width > 0 ? imageNode.width : width;
			uint32_t h = imageNode.height > 0 ? imageNode.height : height;
			imageNode.createImage(graph, renderer, w, h);
		}
	}
}

void RenderPassNode::init(Graph *graph, Renderer *renderer)
{
	renderPassIdx = renderer->passes.size();
	renderer->passes.emplace_back(&renderer->ctx, name);
	auto &pass = renderer->passes.back();

	for (auto pipelineIdx : pipelines) {
		auto &pipelineNode = graph->pipelineNodes[pipelineIdx];
		// TODO 1 to 1 mapping of renderpass and pipeline, thus index is the
		// same for now. MIGHT NOT BE TRUE IN THE FUTURE.
		pipelineNode.idx = renderPassIdx;
	}

	pass.clearSettings = clearSettings;

	initImages(graph, renderer);
	for (auto &outputIdx : outputs) {
		auto &output = graph->imageNodes[outputIdx];
		renderer->passes[renderPassIdx].addOutput(vk::Format(output.format),
		                                          outputIdx == 0); // idx 0 is swapchain image
	}

	std::vector<vk::ImageView> views;
	for (int i = 0; i < renderer->ctx.swapchain.images.size(); ++i) {
		for (size_t j = 0; j < outputs.size(); ++j) {
			auto &output = graph->imageNodes[outputs[j]];
			views.push_back(output.views[i]);
		}
	}

	for (uint32_t pipelineIdx : pipelines) {
		auto &pipeline = graph->pipelineNodes[pipelineIdx];
		for (uint32_t pc : pipeline.pushConstants)
			renderer->passes[renderPassIdx].pipeline.addConstant(pc);
	}
	renderer->passes[renderPassIdx].init(renderer->ctx, width, height, views, depth);
}

vk::CommandBuffer RenderPassNode::beginSubCommandBuffer(Graph *   graph,
                                                        Renderer *renderer,
                                                        uint32_t  i)
{
	auto &pass = renderer->passes[renderPassIdx];
	vk::CommandBuffer &cmd = *pass.commandBuffers[i];
	vk::CommandBufferInheritanceInfo inheritanceInfo;
	inheritanceInfo.setRenderPass(*pass.renderPass)
		.setFramebuffer(*pass.framebuffers[i]);
	cmd.begin({vk::CommandBufferUsageFlagBits::eSimultaneousUse |
	                    vk::CommandBufferUsageFlagBits::eRenderPassContinue,
	                &inheritanceInfo});
	return cmd;
}

void RenderPassNode::fillCommandBuffer(Graph *   graph,
                                       Renderer *renderer,
                                       uint32_t  i)
{
	if (customDraw) customDraw(renderer, i);
	else defaultDraw(graph, renderer, i);
}

void RenderPassNode::bindPipelineData(Graph *           graph,
                                      Renderer *        renderer,
                                      AssetNode &       assetNode,
                                      uint32_t          i,
                                      vk::CommandBuffer cmd)
{
	assetNode.bindAttributes(graph, renderer, this, cmd);
	cmd.bindDescriptorSets(
	    vk::PipelineBindPoint::eGraphics,
	    *renderer->passes[renderPassIdx].pipeline.pipelineLayout,
	    0,
	    renderer->passes[renderPassIdx].pipeline.descriptorSets[i],
	    {});
}

void RenderPassNode::defaultDraw(Graph *            graph,
                                 Renderer *         renderer,
                                 uint32_t           i)
{
	auto cmd = beginSubCommandBuffer(graph, renderer, i);
	auto &pass = renderer->passes[renderPassIdx];
	for (uint32_t pipelineIdx : pipelines) {
		auto &pipelineNode = graph->pipelineNodes[pipelineIdx];
		pass.pipeline.bind(cmd, width, height);
		for (auto assetIdx : pipelineNode.assets) {
			auto &assetNode = graph->assetNodes[assetIdx];
			bindPipelineData(graph, renderer, assetNode, i, cmd);

			if (assetNode.indirectBuffer.buffer.buffer) {
				cmd.drawIndexedIndirect(
				    assetNode.indirectBuffer.buffer.buffer,
				    0,
				    assetNode.indirectBuffer.buffer.size /
				        sizeof(VkDrawIndexedIndirectCommand),
				    sizeof(VkDrawIndexedIndirectCommand));
			} else {
				cmd.drawIndexed(
				    assetNode.indexBuffer.buffer.size / sizeof(uint32_t),
				    1,
				    0,
				    0,
				    0);
			}
		}
	}
	cmd.end();
}

VertexAttributeNode& Graph::getVertexAttributeNode(std::string name)
{
	return vertexAttributeNodes[vertexAttributeNodeMap[name]];
}

AssetNode& Graph::getAssetNode(std::string name)
{
	return assetNodes[assetNodeMap[name]];
}

RenderPassNode& Graph::getRenderPassNode(std::string name)
{
	return renderPassNodes[renderPassNodeMap[name]];
}

UniformBufferNode& Graph::getUniformBufferNode(std::string name)
{
	return uniformBufferNodes[uboNodeMap[name]];
}

ShaderNode& Graph::getShaderNode(std::string name)
{
	return shaderNodes[shaderNodeMap[name]];
}

ImageNode& Graph::getImageNode(std::string name)
{
	return imageNodes[imageNodeMap[name]];
}

PipelineNode& Graph::getPipelineNode(std::string name)
{
	return pipelineNodes[pipelineNodeMap[name]];
}

Graph::Graph()
{
	//hardcode swapchaing image
	imageNodes.emplace_back();
	imageNodes.back().name = "swapchain";
	imageNodeMap.insert("swapchain", 0);
}

void Graph::configureRenderer(Renderer *renderer)
{
	for (auto &ubo : uniformBufferNodes) { ubo.createBuffer(renderer); }

	for (auto &pass : renderPassNodes) { pass.init(this, renderer); }

	for (auto &pipeline : pipelineNodes) { pipeline.init(this, renderer); }
	renderer->ctx.setupDescriptorPool();
	for (auto &pipeline : pipelineNodes) {
		auto &pass = renderer->passes[pipeline.idx];
		pass.pipeline.init(renderer->ctx,
		                   *pass.renderPass,
		                   pass.attachmentRefs.size(),
		                   pass.width,
		                   pass.height,
		                   (bool)pass.depthImage.image);
	}

	renderer->setupCommandBuffers();
	for (int i = 0; i < renderer->ctx.swapchain.images.size(); ++i) {
		for (auto &node : renderPassNodes) {
			node.fillCommandBuffer(this, renderer, i);
		}
	}
}
