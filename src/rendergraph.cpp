#include "rendergraph.h"

using namespace RenderGraph;

void AssetNode::uploadGeometry(Renderer *            renderer,
                               VkMesh &              mesh,
                               geometryloader::Scene objects)
{
	mesh.posBuffer = VertexBuffer(
	    renderer->ctx.allocator,
	    objects.meshData.perVertex.positions.size() * sizeof(glm::vec3));
	uploadData(renderer, objects.meshData.perVertex.positions, mesh.posBuffer);

	mesh.indexBuffer = IndexBuffer(
	    renderer->ctx.allocator,
	    objects.meshData.perTriangle.indices.size() * sizeof(uint32_t));

	uploadData(
	    renderer, objects.meshData.perTriangle.indices, mesh.indexBuffer);

	if (!objects.meshData.perVertex.normals.empty()) {
		mesh.normalBuffer = VertexBuffer(
		    renderer->ctx.allocator,
		    objects.meshData.perVertex.normals.size() * sizeof(glm::vec3));
		uploadData(
		    renderer, objects.meshData.perVertex.normals, mesh.normalBuffer);
	}
	if (!objects.meshData.perVertex.uvs.empty()) {
		mesh.coordBuffer = VertexBuffer(
		    renderer->ctx.allocator,
		    objects.meshData.perVertex.uvs.size() * sizeof(glm::vec2));
		uploadData(renderer, objects.meshData.perVertex.uvs, mesh.coordBuffer);
	}
}

void AssetNode::uploadTexture(Renderer *renderer, Texture &tx, Image &img)
{
	auto device    = *renderer->ctx.dev;
	auto allocator = renderer->ctx.allocator;

	StagingBuffer stagingBuffer(allocator, tx.size());

	{
		BufferMapper<uint8_t> mapper(device, stagingBuffer);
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

void AssetNode::loadTextures(Graph *graph)
{
	if (objects.textures.empty())
		return;

	uint32_t i = 0;
	for (const auto &tx : objects.textures) {
		auto objIdx = material_to_object_mapping[i];
		if (!tx.albedo.empty()) {
			auto albedo = loadTexture(graph->renderer, tx.albedo, graph->imageStore);
			albedoViews.push_back(albedo);
			textureIndices.albedo[objIdx] = i;
		}
		if (!tx.specular.empty()) {
			auto specular = loadTexture(graph->renderer, tx.specular, graph->imageStore);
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

	for (size_t i = 0; i < graph->renderer->ctx.swapchain.images.size() - 1; ++i) {
		for (size_t j = 0; j < MAX_TEXTURES; ++j) {
			albedoViews.push_back(albedoViews[j]);
			specularViews.push_back(specularViews[j]);
		}
	}

	if (!objects.textures.empty()) {
		txIndicesBuffer = UniformBuffer(graph->renderer->ctx.allocator,
		                                sizeof(textureIndices));

		for (size_t i = 0; i < graph->renderer->ctx.swapchain.images.size();
		     ++i) {
			txIndicesBufferRefs.push_back(txIndicesBuffer.buffer);
		}
	}

	{
		auto device = *graph->renderer->ctx.dev;

		BufferMapper<TextureIndices> mapper(device, txIndicesBuffer);
		std::memcpy(mapper.data, &textureIndices, sizeof(TextureIndices));
	}
}

void AssetNode::initGeometry(Graph *graph)
{
	if (!filepath.empty())
		objects = geometryloader::load(filepath);

	uploadGeometry(graph->renderer, mesh, objects);

	if (objects.object_names.empty())
		return;

	std::vector<VkDrawIndexedIndirectCommand> hostIndirectBuffer(
	    objects.meshData.perObject.firstIndex.size());

	material_to_object_mapping.resize(objects.textures.size());
	std::memset(material_to_object_mapping.data(),
	            0,
	            sizeof(uint32_t) * objects.textures.size());

	std::memset(&textureIndices, ~0, sizeof(TextureIndices));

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
	indirectBuffer =
	    GPUBuffer<HostVisible>(graph->renderer->ctx.allocator,
	                           indirectBufferSize,
	                           vk::BufferUsageFlagBits::eIndirectBuffer);

	{
		auto device = *graph->renderer->ctx.dev;

		BufferMapper<VkDrawIndexedIndirectCommand> mapper(
		    device, indirectBuffer);
		std::memcpy(mapper.data, hostIndirectBuffer.data(), indirectBufferSize);
	}
}

void AssetNode::init(Graph *graph)
{
	initGeometry(graph);
	loadTextures(graph);
}

UniformBufferNode::UniformBufferNode(Renderer *renderer, size_t size) :
	byteSize(size)
{
	createBuffer(renderer);
}

void UniformBufferNode::createBuffer(Renderer *renderer)
{
	for (size_t i = 0; i < renderer->ctx.swapchain.images.size(); ++i) {
		buffers.push_back(UniformBuffer(renderer->ctx.allocator, byteSize));
		bufferRefs.push_back(buffers.back().buffer);
	}
}

RenderPassOutput::RenderPassOutput(Renderer *  renderer,
                                   uint32_t    idx,
                                   std::string name,
                                   uint32_t    width,
                                   uint32_t    height,
                                   vk::Format  format,
                                   bool        present) :
    name(name),
    width(width),
    height(height),
    format(format)
{
	//TODO defer until initialization
	renderer->passes[idx].addOutput(format, present);
}

RenderPassNode::RenderPassNode(Renderer *renderer, std::string name) :
	idx(renderer->passes.size())
{
	//TODO defer until initialization
	renderer->passes.emplace_back(&renderer->ctx, name);
}

void RenderPassNode::initRenderPass(Graph *graph)
{
	uint32_t width  = 0;
	uint32_t height = 0;

	auto *renderer = graph->renderer;

	std::vector<vk::ImageView> views;
	for (int i = 0; i < renderer->ctx.swapchain.images.size(); ++i) {
		for (size_t j = 0; j < outputs.size(); ++j) {
			width  = std::max(outputs[j].width, width);
			height = std::max(outputs[j].height, height);
			views.push_back(outputs[j].views[i]);
		}
	}
	renderer->passes[idx].init(renderer->ctx, width, height, views, depth);
}

void RenderPassNode::fillCommandBuffer(Graph *graph, vk::CommandBuffer &cmd, uint32_t i)
{
		graph->renderer->passes[idx].beginRenderPass(cmd, i);
		for (auto assetIdx : assets) {
			auto &assetNode = graph->assetNodes[assetIdx];

			std::vector<vk::Buffer> buffers = { assetNode.mesh.posBuffer.buffer.buffer };
			if (assetNode.mesh.normalBuffer.buffer.buffer)
				buffers.push_back(assetNode.mesh.normalBuffer.buffer.buffer);
			if (assetNode.mesh.coordBuffer.buffer.buffer)
				buffers.push_back(assetNode.mesh.coordBuffer.buffer.buffer);

			cmd.bindVertexBuffers(
				0,
				buffers,
				graph->renderer->passes[idx].pipeline.vertexAttributes.offsets);
			cmd.bindIndexBuffer(assetNode.mesh.indexBuffer.buffer.buffer,
								0,
								vk::IndexType::eUint32);
			cmd.bindDescriptorSets(vk::PipelineBindPoint::eGraphics,
								   *graph->renderer->passes[idx].pipeline.pipelineLayout,
								   0,
								   graph->renderer->passes[idx].descriptorSets[i],
								   {});

		    if (assetNode.indirectBuffer.buffer.buffer) {
			    cmd.drawIndexedIndirect(
			        assetNode.indirectBuffer.buffer.buffer,
			        0,
			        assetNode.indirectBuffer.buffer.size /
			            sizeof(VkDrawIndexedIndirectCommand),
			        sizeof(VkDrawIndexedIndirectCommand));
		    } else {
			    cmd.drawIndexed(
			        assetNode.mesh.indexBuffer.buffer.size / sizeof(uint32_t),
			        1,
			        0,
			        0,
			        0);
		    }
	    }
	    cmd.endRenderPass();
}

void RenderPassNode::connectTexture(Renderer *                 renderer,
                                    std::vector<vk::ImageView> views)
{
	//TODO defer until initialization
	renderer->passes[idx].addTextureBinding(renderer->ctx, views);
}

void RenderPassNode::initAssets(Graph *graph)
{
	bool has_vertices = false;
	bool has_normals  = false;
	bool has_uvs      = false;
	for (auto assetNodeIdx : assets) {
		auto &asset = graph->assetNodes[assetNodeIdx];
		asset.init(graph);

		if (!asset.albedoViews.empty())
			graph->renderer->passes[idx].addTextureBinding(graph->renderer->ctx,
			                                               asset.albedoViews);

		if (!asset.specularViews.empty())
			graph->renderer->passes[idx].addTextureBinding(graph->renderer->ctx,
			                                               asset.specularViews);

		if (!asset.txIndicesBufferRefs.empty())
			graph->renderer->passes[idx].addUniformBufferBinding(
			    graph->renderer->ctx, asset.txIndicesBufferRefs);

		if (!has_vertices) {
			graph->renderer->passes[idx].pipeline.addVertexAttribute(
			    sizeof(glm::vec3), vk::Format::eR32G32B32Sfloat);
			has_vertices = true;
		}

		if (!has_normals && asset.mesh.normalBuffer.buffer.size > 0) {
			graph->renderer->passes[idx].pipeline.addVertexAttribute(
			    sizeof(glm::vec3), vk::Format::eR32G32B32Sfloat);
			has_normals = true;
		}

		if (!has_uvs && asset.mesh.coordBuffer.buffer.size > 0) {
			graph->renderer->passes[idx].pipeline.addVertexAttribute(
			    sizeof(glm::vec2), vk::Format::eR32G32Sfloat);
			has_uvs = true;
		}
	}
}

void RenderPassNode::addOutput(Renderer *  renderer,
                               std::string name,
                               uint32_t    width,
                               uint32_t    height,
                               vk::Format  format,
                               bool        present)
{
	outputs.emplace_back(renderer, idx, name, width, height, format, present);
}

void RenderPassNode::addUniformInput(Graph *graph, uint32_t uboNodeIdx)
{
	auto &ubo = graph->uniformBufferNodes[uboNodeIdx];
	//TODO defer until initialization
	graph->renderer->passes[idx].addUniformBufferBinding(graph->renderer->ctx,
	                                                     ubo.bufferRefs);
}

void RenderPassNode::setShaderNode(Graph *graph, uint32_t shaderNodeIdx)
{
	shaderNode = shaderNodeIdx;
	//TODO defer until initialization
	graph->renderer->passes[idx].addShader(
	    vk::ShaderStageFlagBits::eVertex,
	    graph->shaderNodes[shaderNodeIdx].vertexShader);
	graph->renderer->passes[idx].addShader(
	    vk::ShaderStageFlagBits::eFragment,
	    graph->shaderNodes[shaderNodeIdx].fragmentShader);
}

void RenderPassNode::createOutputTextures(Graph *graph)
{
	auto offset = graph->imageStore.size();
	//TODO defer until initialization
	for (int i = 0; i < graph->renderer->ctx.swapchain.images.size(); ++i) {
		for (size_t j = 0; j < outputs.size(); ++j) {
			graph->imageStore.emplace_back(
			    graph->renderer->ctx.allocator,
			    *graph->renderer->ctx.dev,
			    outputs[j].width,
			    outputs[j].height,
			    1,
			    outputs[j].format,
			    vk::ImageUsageFlagBits::eColorAttachment |
			        vk::ImageUsageFlagBits::eSampled,
			    vk::ImageAspectFlagBits::eColor);

			graph->renderer->ctx.setColorImageLayoutTransition(
			    graph->imageStore.back().image,
			    1,
			    vk::ImageLayout::eUndefined,
			    vk::ImageLayout::eShaderReadOnlyOptimal);

			outputs[j].views.push_back(graph->imageStore.back().view);
		}
	}
}

Graph::Graph(Renderer *renderer) :
	renderer(renderer)
{
}

void Graph::fillCommandBuffers()
{
	renderer->setupCommandBuffers();
	auto &mesh = assetNodes[0].mesh;
	for (int i = 0; i < renderer->ctx.swapchain.images.size(); ++i) {
		auto cmd = renderer->beginRecordCommandBuffer(i);
		for (auto &node : renderPassNodes) {
			node.fillCommandBuffer(this, cmd, i);
		}
		renderer->endRecordCommandBuffer(cmd);
	}
}

void Graph::configureRenderer()
{
	for (auto &pass : renderPassNodes) { pass.initAssets(this); }
	renderer->ctx.setupDescriptorPool();

	for (auto &pass : renderPassNodes) { pass.initRenderPass(this); }
	fillCommandBuffers();
}
