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

void AssetNode::initTextures(Graph *graph)
{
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

		BufferMapper<UniformBufferObject> mapper(device, txIndicesBuffer);
		std::memcpy(mapper.data, &textureIndices, sizeof(TextureIndices));
	}
}

void AssetNode::initGeometry(Graph *graph)
{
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

AssetNode AssetNode::fromFile(Renderer *renderer, std::string filepath)
{
	AssetNode node;
	node.objects = geometryloader::load(filepath);
	uploadGeometry(renderer, node.mesh, node.objects);
	return node;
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
	renderer->passes[idx].addOutput(format, present);
}

RenderPassNode::RenderPassNode(Renderer *renderer, std::string name) :
	idx(renderer->passes.size())
{
	renderer->passes.emplace_back(&renderer->ctx, name);
}

void RenderPassNode::addAsset(Graph *graph, uint32_t assetNodeIdx)
{
	assets.push_back(assetNodeIdx);
	auto &asset = graph->assetNodes[assetNodeIdx];

	graph->renderer->passes[idx].addTextureBinding(graph->renderer->ctx,
	                                               asset.albedoViews);
	graph->renderer->passes[idx].addTextureBinding(graph->renderer->ctx,
	                                               asset.specularViews);

	if (!asset.txIndicesBufferRefs.empty())
		graph->renderer->passes[idx].addUniformBufferBinding(
		    graph->renderer->ctx, asset.txIndicesBufferRefs);

	graph->renderer->passes[idx].pipeline.addVertexAttribute(
	    sizeof(glm::vec3), vk::Format::eR32G32B32Sfloat);

	if (asset.mesh.normalBuffer.buffer.size > 0)
		graph->renderer->passes[idx].pipeline.addVertexAttribute(
			sizeof(glm::vec3), vk::Format::eR32G32B32Sfloat);

	if (asset.mesh.coordBuffer.buffer.size > 0)
	graph->renderer->passes[idx].pipeline.addVertexAttribute(
	    sizeof(glm::vec2), vk::Format::eR32G32Sfloat);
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
	graph->renderer->passes[idx].addUniformBufferBinding(graph->renderer->ctx,
	                                                     ubo.bufferRefs);
}

void RenderPassNode::setShaderNode(Graph *graph, uint32_t shaderNodeIdx)
{
	shaderNode = shaderNodeIdx;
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

Graph::Graph(Renderer *renderer, std::string scene) :
	renderer(renderer)
{
	assetNodes.push_back(AssetNode::fromFile(renderer, scene));

	setupRenderer(scene);
}

void Graph::setupRenderer(std::string scene)
{
	renderer->init();
	auto w = renderer->ctx.swapchain.width;
	auto h = renderer->ctx.swapchain.height;

	uniformBufferNodes.emplace_back(renderer, sizeof(UniformBufferObject));

	renderPassNodes.emplace_back(renderer, "gbuffer");
	auto &node = renderPassNodes.back();
	setupGBufferRenderPass(scene, node);

	std::tuple<std::vector<vk::ImageView>,
	           std::vector<vk::ImageView>,
	           std::vector<vk::ImageView>>
	    gbufferViews = {node.outputs[0].views,
	                    node.outputs[1].views,
	                    node.outputs[2].views};

	setupOutputPass(std::get<0>(gbufferViews),
	                std::get<1>(gbufferViews),
	                std::get<2>(gbufferViews));

	renderer->ctx.setupDescriptorPool();
	std::vector<vk::ImageView> gbufferOutputViews;

	auto gbNormalViews   = std::get<0>(gbufferViews);
	auto gbAlbedoViews   = std::get<1>(gbufferViews);
	auto gbSpecularViews = std::get<2>(gbufferViews);
	for (int i = 0; i < gbNormalViews.size(); ++i) {
		gbufferOutputViews.push_back(gbNormalViews[i]);
		gbufferOutputViews.push_back(gbAlbedoViews[i]);
		gbufferOutputViews.push_back(gbSpecularViews[i]);
	}
	renderer->passes[0].init(renderer->ctx, w, h, gbufferOutputViews, true);

	std::vector<vk::ImageView> swapchainImageViews;
	for (auto &view : renderer->ctx.swapchain.views) {
		swapchainImageViews.push_back(*view);
	}

	renderer->passes[1].init(renderer->ctx, w, h, swapchainImageViews, false);
	fillCommandBuffers();
}

void Graph::fillCommandBuffers()
{
	renderer->setupCommandBuffers();
	auto &mesh = assetNodes[0].mesh;
	for (int i = 0; i < renderer->ctx.swapchain.images.size(); ++i) {
		auto cmd = renderer->beginRecordCommandBuffer(i);
		renderer->passes[0].beginRenderPass(cmd, i);
		cmd.bindVertexBuffers(
		    0,
		    {mesh.posBuffer.buffer.buffer,
		     mesh.normalBuffer.buffer.buffer,
		     mesh.coordBuffer.buffer.buffer},
		    renderer->passes[0].pipeline.vertexAttributes.offsets);
		cmd.bindIndexBuffer(mesh.indexBuffer.buffer.buffer,
		                    0,
		                    vk::IndexType::eUint32);
		cmd.bindDescriptorSets(vk::PipelineBindPoint::eGraphics,
		                       *renderer->passes[0].pipeline.pipelineLayout,
		                       0,
		                       renderer->passes[0].descriptorSets[i],
		                       {});

		cmd.drawIndexedIndirect(assetNodes[0].indirectBuffer.buffer.buffer,
		                        0,
		                        assetNodes[0].indirectBuffer.buffer.size /
		                            sizeof(VkDrawIndexedIndirectCommand),
		                        sizeof(VkDrawIndexedIndirectCommand));
		cmd.endRenderPass();

		renderer->passes[1].beginRenderPass(cmd, i);
		cmd.bindVertexBuffers(
		    0,
		    {renderData.imagePlane.posBuffer.buffer.buffer,
		     renderData.imagePlane.coordBuffer.buffer.buffer},
		    renderer->passes[1].pipeline.vertexAttributes.offsets);
		cmd.bindIndexBuffer(renderData.imagePlane.indexBuffer.buffer.buffer,
		                    0,
		                    vk::IndexType::eUint32);
		cmd.bindDescriptorSets(vk::PipelineBindPoint::eGraphics,
		                       *renderer->passes[1].pipeline.pipelineLayout,
		                       0,
		                       renderer->passes[1].descriptorSets[i],
		                       {});

		cmd.drawIndexed(6, 1, 0, 0, 0);
		cmd.endRenderPass();

		renderer->endRecordCommandBuffer(cmd);
	}
}

void Graph::setupGBufferRenderPass(std::string scene, RenderPassNode &node)
{
	auto width  = renderer->ctx.swapchain.width;
	auto height = renderer->ctx.swapchain.height;

	node.addOutput(
	    renderer, "normal", width, height, vk::Format::eR16G16B16A16Sfloat);
	node.addOutput(
	    renderer, "albedo", width, height, vk::Format::eR8G8B8A8Snorm);
	node.addOutput(
	    renderer, "specular", width, height, vk::Format::eR8G8B8A8Snorm);

	node.createOutputTextures(this);

	auto shaderNodeIdx = shaderNodes.size();
	shaderNodes.emplace_back();
	shaderNodes.back().vertexShader = "shaders/gbuffer.vert.spv";
	shaderNodes.back().fragmentShader = "shaders/gbuffer.frag.spv";
	node.setShaderNode(this, shaderNodeIdx);

	uint32_t uboNodeIdx = 0;
	node.addUniformInput(this, uboNodeIdx);

	uint32_t assetNodeIdx = 0;
	auto &assetNode = assetNodes[assetNodeIdx];
	assetNode.initGeometry(this);
	assetNode.initTextures(this);

	node.addAsset(this, assetNodeIdx);
}

void Graph::setupOutputPass(std::vector<vk::ImageView> gbNormalViews,
                            std::vector<vk::ImageView> gbAlbedoViews,
                            std::vector<vk::ImageView> gbSpecularViews)
{
	renderPassNodes.emplace_back(renderer, "output");
	auto &node = renderPassNodes.back();

	auto width  = renderer->ctx.swapchain.width;
	auto height = renderer->ctx.swapchain.height;

	node.addOutput(renderer,
	               "output",
	               width,
	               height,
	               renderer->ctx.getSwapchainFormat().format,
	               true);

	auto shaderNodeIdx = shaderNodes.size();
	shaderNodes.emplace_back();
	shaderNodes.back().vertexShader = "shaders/deferred.vert.spv";
	shaderNodes.back().fragmentShader = "shaders/deferred.frag.spv";
	node.setShaderNode(this, shaderNodeIdx);

	uint32_t uboNodeIdx = 0;
	node.addUniformInput(this, uboNodeIdx);

	// normal
	renderer->passes[1].addTextureBinding(renderer->ctx, gbNormalViews);
	// albedo
	renderer->passes[1].addTextureBinding(renderer->ctx, gbAlbedoViews);
	// specular
	renderer->passes[1].addTextureBinding(renderer->ctx, gbSpecularViews);

	renderer->passes[1].clearSettings.color = glm::vec4(1, 1, 1, 1);

	geometryloader::Scene scene;
	scene.meshData.perVertex.positions = {
	    {-1, 1, 0},
	    {1, 1, 0},
	    {1, -1, 0},
	    {-1, -1, 0},
	};

	scene.meshData.perTriangle.indices = {0, 1, 2, 2, 3, 0};
	scene.meshData.perVertex.uvs       = {{0, 1}, {1, 1}, {1, 0}, {0, 0}};

	AssetNode::uploadGeometry(renderer, renderData.imagePlane, scene);

	renderer->passes[1].pipeline.addVertexAttribute(
	    sizeof(glm::vec3), vk::Format::eR32G32B32Sfloat);
	renderer->passes[1].pipeline.addVertexAttribute(sizeof(glm::vec2),
	                                                vk::Format::eR32G32Sfloat);
}
