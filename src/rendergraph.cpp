#include <fstream>
#include "rendergraph.h"

using namespace RenderGraph;

void AssetNode::uploadGeometry(Renderer *            renderer,
                               VkMesh &              mesh,
                               geometryloader::Scene objects)
{
	if (objects.meshData.perVertex.positions.empty()) return;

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

void AssetNode::initGeometry(Renderer *renderer)
{
	if (!filepath.empty())
		objects = geometryloader::load(filepath);

	uploadGeometry(renderer, mesh, objects);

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
	indirectBuffer =
	    GPUBuffer<HostVisible>(renderer->ctx.allocator,
	                           indirectBufferSize,
	                           vk::BufferUsageFlagBits::eIndirectBuffer);

	{
		auto device = *renderer->ctx.dev;

		BufferMapper mapper(device, indirectBuffer);
		std::memcpy(mapper.data, hostIndirectBuffer.data(), indirectBufferSize);
	}
}

void AssetNode::init(Graph *graph, Renderer *renderer)
{
	std::memset(&textureIndices, ~0, sizeof(TextureIndices));

	initGeometry(renderer);
	loadTextures(graph, renderer);
}

UniformBufferNode::UniformBufferNode(size_t size) :
	byteSize(size)
{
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
		    tfm::format("could not open shader file %s", filepath));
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

void RenderPassOutput::createOutputTextures(Graph *graph, Renderer *renderer)
{
	if (format == OutputFormat::Present) return;

	for (int i = 0; i < renderer->ctx.swapchain.images.size(); ++i) {
		graph->imageStore.emplace_back(
		    renderer->ctx.allocator,
		    *renderer->ctx.dev,
		    width,
		    height,
		    1,
		    vk::Format(format),
		    vk::ImageUsageFlagBits::eColorAttachment |
		        vk::ImageUsageFlagBits::eSampled,
		    vk::ImageAspectFlagBits::eColor);

		renderer->ctx.setColorImageLayoutTransition(
		    graph->imageStore.back().image,
		    1,
		    vk::ImageLayout::eUndefined,
		    vk::ImageLayout::eShaderReadOnlyOptimal);

		views.push_back(graph->imageStore.back().view);
	}
}

RenderPassNode::RenderPassNode(std::string name) :
	name(name)
{
}

void RenderPassNode::initPostDescriptorSets(Renderer *renderer)
{
	uint32_t width  = 0;
	uint32_t height = 0;

	for (auto &output : outputs) {
		if (output.format == OutputFormat::Present) {
			for (auto &view : renderer->ctx.swapchain.views) {
				output.views.push_back(*view);
			}
			auto format = renderer->ctx.getSwapchainFormat().format;
			renderer->passes[renderPassIdx].addOutput(format, true);
		} else {
			renderer->passes[renderPassIdx].addOutput(vk::Format(output.format),
			                                          false);
		}
	}

	std::vector<vk::ImageView> views;
	for (int i = 0; i < renderer->ctx.swapchain.images.size(); ++i) {
		for (size_t j = 0; j < outputs.size(); ++j) {
			width  = std::max(outputs[j].width, width);
			height = std::max(outputs[j].height, height);
			views.push_back(outputs[j].views[i]);
		}
	}
	renderer->passes[renderPassIdx].init(renderer->ctx, width, height, views, depth);
}

void RenderPassNode::fillCommandBuffer(Graph *            graph,
                                       Renderer *         renderer,
                                       vk::CommandBuffer &cmd,
                                       uint32_t           i)
{
	renderer->passes[renderPassIdx].beginRenderPass(cmd, clearSettings, i);
	for (auto assetIdx : assets) {
		auto &assetNode = graph->assetNodes[assetIdx];

		std::vector<vk::Buffer> buffers = {
		    assetNode.mesh.posBuffer.buffer.buffer};
		if (assetNode.mesh.normalBuffer.buffer.buffer)
			buffers.push_back(assetNode.mesh.normalBuffer.buffer.buffer);
		if (assetNode.mesh.coordBuffer.buffer.buffer)
			buffers.push_back(assetNode.mesh.coordBuffer.buffer.buffer);

		cmd.bindVertexBuffers(
		    0,
		    buffers,
		    renderer->passes[renderPassIdx].pipeline.vertexAttributes.offsets);

		cmd.bindIndexBuffer(assetNode.mesh.indexBuffer.buffer.buffer,
		                    0,
		                    vk::IndexType::eUint32);
		cmd.bindDescriptorSets(
		    vk::PipelineBindPoint::eGraphics,
		    *renderer->passes[renderPassIdx].pipeline.pipelineLayout,
		    0,
		    renderer->passes[renderPassIdx].descriptorSets[i],
		    {});

		if (assetNode.indirectBuffer.buffer.buffer) {
			cmd.drawIndexedIndirect(assetNode.indirectBuffer.buffer.buffer,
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

void RenderPassNode::connectTexture(RenderPassConnection connection)
{
	connections.push_back(connection);
}

void RenderPassNode::initPreDescriptorSets(Graph *graph, Renderer *renderer)
{
	createOutputTextures(graph, renderer);

	renderPassIdx = renderer->passes.size();
	renderer->passes.emplace_back(&renderer->ctx, name);

	auto &shaderNode = graph->shaderNodes[shaderNodeIdx];
	renderer->passes[renderPassIdx].addShaderByteCode(
	    vk::ShaderStageFlagBits::eVertex, shaderNode.getVertexShaderByteCode());
	renderer->passes[renderPassIdx].addShaderByteCode(
	    vk::ShaderStageFlagBits::eFragment,
	    shaderNode.getFragmentShaderByteCode());

	for (auto uboNodeIdx : uniformBuffers) {
		auto &ubo = graph->uniformBufferNodes[uboNodeIdx];
		renderer->passes[renderPassIdx].addUniformBufferBinding(renderer->ctx,
		                                                        ubo.bufferRefs);
	}

	bool has_vertices = false;
	bool has_normals  = false;
	bool has_uvs      = false;
	for (auto assetNodeIdx : assets) {
		auto &asset = graph->assetNodes[assetNodeIdx];
		asset.init(graph, renderer);

		if (!asset.albedoViews.empty())
			renderer->passes[renderPassIdx].addTextureBinding(
			    renderer->ctx, asset.albedoViews);

		if (!asset.specularViews.empty())
			renderer->passes[renderPassIdx].addTextureBinding(
			    renderer->ctx, asset.specularViews);

		if (!asset.txIndicesBufferRefs.empty())
			renderer->passes[renderPassIdx].addUniformBufferBinding(
			    renderer->ctx, asset.txIndicesBufferRefs);

		if (!has_vertices) {
			renderer->passes[renderPassIdx].pipeline.addVertexAttribute(
			    sizeof(glm::vec3), vk::Format::eR32G32B32Sfloat);
			has_vertices = true;
		}

		if (!has_normals && asset.mesh.normalBuffer.buffer.size > 0) {
			renderer->passes[renderPassIdx].pipeline.addVertexAttribute(
			    sizeof(glm::vec3), vk::Format::eR32G32B32Sfloat);
			has_normals = true;
		}

		if (!has_uvs && asset.mesh.coordBuffer.buffer.size > 0) {
			renderer->passes[renderPassIdx].pipeline.addVertexAttribute(
			    sizeof(glm::vec2), vk::Format::eR32G32Sfloat);
			has_uvs = true;
		}
	}

	for (auto connection : connections) {
		auto &node   = graph->renderPassNodes[connection.node];
		auto &output = node.outputs[connection.output];
		renderer->passes[renderPassIdx].addTextureBinding(renderer->ctx,
		                                                  output.views);
	}
}

void RenderPassNode::createOutputTextures(Graph *graph, Renderer *renderer)
{
	auto offset = graph->imageStore.size();
	for (size_t j = 0; j < outputs.size(); ++j) {
		outputs[j].createOutputTextures(graph, renderer);
	}
}

AssetNode& Graph::getAssetNode(std::string_view name)
{
	return assetNodes[assetNodeMap[name]];
}

ShaderNode& Graph::getShaderNode(std::string_view name)
{
	return shaderNodes[shaderNodeMap[name]];
}

void Graph::configureRenderer(Renderer *renderer)
{
	for (auto &ubo : uniformBufferNodes) { ubo.createBuffer(renderer); }
	for (auto &pass : renderPassNodes) { pass.initPreDescriptorSets(this, renderer); }
	renderer->ctx.setupDescriptorPool();

	for (auto &pass : renderPassNodes) { pass.initPostDescriptorSets(renderer); }
	renderer->setupCommandBuffers();
	auto &mesh = assetNodes[0].mesh;
	for (int i = 0; i < renderer->ctx.swapchain.images.size(); ++i) {
		auto cmd = renderer->beginRecordCommandBuffer(i);
		for (auto &node : renderPassNodes) {
			node.fillCommandBuffer(this, renderer, cmd, i);
		}
		renderer->endRecordCommandBuffer(cmd);
	}
}
