#include "rendergraph.h"

using namespace RenderGraph;

Graph::Graph(Renderer *renderer, std::string scene) :
	renderer(renderer)
{
	setupRenderer(scene);
}

void Graph::setupRenderer(std::string scene)
{
	renderer->passes.reserve(2);
	renderer->passes.emplace_back(&renderer->ctx, "gbuffer");
	renderer->passes.emplace_back(&renderer->ctx, "output");

	renderer->init();
	auto w = renderer->ctx.swapchain.width;
	auto h = renderer->ctx.swapchain.height;

	std::vector<vk::ImageView> swapchainImageViews;
	for (auto &view : renderer->ctx.swapchain.views) {
		swapchainImageViews.push_back(*view);
	}

	auto gbufferViews = setupGBufferRenderPass(scene);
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
	renderer->passes[1].init(renderer->ctx, w, h, swapchainImageViews, false);
	fillCommandBuffers();
}

void Graph::uploadTexture(Texture &tx, Image &img)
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

vk::ImageView Graph::loadTexture(const std::string & filepath,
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

	uploadTexture(tx, texture_storage.back());

	return texture_storage.back().view;
}

void Graph::initTextures(geometryloader::Scene &objects)
{
	std::vector<vk::ImageView> albedoViews;
	std::vector<vk::ImageView> specularViews;
	uint32_t                   i = 0;
	for (const auto &tx : objects.textures) {
		auto objIdx = material_to_object_mapping[i];
		if (!tx.albedo.empty()) {
			auto albedo = loadTexture(tx.albedo, imageStore);
			albedoViews.push_back(albedo);
			textureIndices.albedo[objIdx] = i;
		}
		if (!tx.specular.empty()) {
			auto specular = loadTexture(tx.specular, imageStore);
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

	renderer->passes[0].addTextureBinding(renderer->ctx, albedoViews);
	renderer->passes[0].addTextureBinding(renderer->ctx, specularViews);
}

void Graph::uploadGeometry(VkMesh &              mesh,
                           geometryloader::Scene objects)
{
	mesh.posBuffer = VertexBuffer(
	    renderer->ctx.allocator,
	    objects.meshData.perVertex.positions.size() * sizeof(glm::vec3));
	uploadData(objects.meshData.perVertex.positions, mesh.posBuffer);

	mesh.indexBuffer = IndexBuffer(
	    renderer->ctx.allocator,
	    objects.meshData.perTriangle.indices.size() * sizeof(uint32_t));

	uploadData(objects.meshData.perTriangle.indices, mesh.indexBuffer);

	if (!objects.meshData.perVertex.normals.empty()) {
		mesh.normalBuffer = VertexBuffer(
		    renderer->ctx.allocator,
		    objects.meshData.perVertex.normals.size() * sizeof(glm::vec3));
		uploadData(objects.meshData.perVertex.normals, mesh.normalBuffer);
	}
	if (!objects.meshData.perVertex.uvs.empty()) {
		mesh.coordBuffer = VertexBuffer(
		    renderer->ctx.allocator,
		    objects.meshData.perVertex.uvs.size() * sizeof(glm::vec2));
		uploadData(objects.meshData.perVertex.uvs, mesh.coordBuffer);
	}
}

void Graph::initGeometry(std::string scene)
{
	auto objects = geometryloader::load(scene);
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
	renderData.indirectBuffer =
	    GPUBuffer<HostVisible>(renderer->ctx.allocator,
	                           indirectBufferSize,
	                           vk::BufferUsageFlagBits::eIndirectBuffer);

	{
		auto device = *renderer->ctx.dev;

		BufferMapper<VkDrawIndexedIndirectCommand> mapper(
		    device, renderData.indirectBuffer);
		std::memcpy(mapper.data, hostIndirectBuffer.data(), indirectBufferSize);
	}

	uploadGeometry(renderData.mesh, objects);
	initTextures(objects);
	renderer->passes[0].pipeline.addVertexAttribute(
	    sizeof(glm::vec3), vk::Format::eR32G32B32Sfloat);
	renderer->passes[0].pipeline.addVertexAttribute(
	    sizeof(glm::vec3), vk::Format::eR32G32B32Sfloat);
	renderer->passes[0].pipeline.addVertexAttribute(sizeof(glm::vec2),
	                                               vk::Format::eR32G32Sfloat);
}

void Graph::initImagePlane()
{
	geometryloader::Scene scene;
	scene.meshData.perVertex.positions = {
	    {-1, 1, 0},
	    {1, 1, 0},
	    {1, -1, 0},
	    {-1, -1, 0},
	};

	scene.meshData.perTriangle.indices = {0, 1, 2, 2, 3, 0};
	scene.meshData.perVertex.uvs       = {{0, 1}, {1, 1}, {1, 0}, {0, 0}};

	uploadGeometry(renderData.imagePlane, scene);
	renderer->passes[1].pipeline.addVertexAttribute(
	    sizeof(glm::vec3), vk::Format::eR32G32B32Sfloat);
	renderer->passes[1].pipeline.addVertexAttribute(sizeof(glm::vec2),
	                                               vk::Format::eR32G32Sfloat);
}

void Graph::fillCommandBuffers()
{
	renderer->setupCommandBuffers();
	for (int i = 0; i < renderer->ctx.swapchain.images.size(); ++i) {
		auto cmd = renderer->beginRecordCommandBuffer(i);
		renderer->passes[0].beginRenderPass(cmd, i);
		cmd.bindVertexBuffers(
		    0,
		    {renderData.mesh.posBuffer.buffer.buffer,
		     renderData.mesh.normalBuffer.buffer.buffer,
		     renderData.mesh.coordBuffer.buffer.buffer},
		    renderer->passes[0].pipeline.vertexAttributes.offsets);
		cmd.bindIndexBuffer(renderData.mesh.indexBuffer.buffer.buffer,
		                    0,
		                    vk::IndexType::eUint32);
		cmd.bindDescriptorSets(vk::PipelineBindPoint::eGraphics,
		                       *renderer->passes[0].pipeline.pipelineLayout,
		                       0,
		                       renderer->passes[0].descriptorSets[i],
		                       {});

		cmd.drawIndexedIndirect(renderData.indirectBuffer.buffer.buffer,
		                        0,
		                        renderData.indirectBuffer.buffer.size /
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

std::tuple<std::vector<vk::ImageView>,
           std::vector<vk::ImageView>,
           std::vector<vk::ImageView>>
Graph::setupGBufferRenderPass(std::string scene)
{
	std::vector<vk::ImageView> gbNormalViews;
	std::vector<vk::ImageView> gbAlbedoViews;
	std::vector<vk::ImageView> gbSpecularViews;

	auto width  = renderer->ctx.swapchain.width;
	auto height = renderer->ctx.swapchain.height;

	vk::Format posNormalFormat = vk::Format::eR16G16B16A16Sfloat;
	auto       offset          = imageStore.size();

	for (int i = 0; i < renderer->ctx.swapchain.images.size(); ++i) {
		// normal
		imageStore.emplace_back(renderer->ctx.allocator,
		                        *renderer->ctx.dev,
		                        width,
		                        height,
		                        1,
		                        vk::Format::eR16G16B16A16Sfloat,
		                        vk::ImageUsageFlagBits::eColorAttachment |
		                            vk::ImageUsageFlagBits::eSampled,
		                        vk::ImageAspectFlagBits::eColor);

		renderer->ctx.setColorImageLayoutTransition(
		    imageStore.back().image,
		    1,
		    vk::ImageLayout::eUndefined,
		    vk::ImageLayout::eShaderReadOnlyOptimal);

		gbNormalViews.push_back(imageStore.back().view);

		// albedo
		imageStore.emplace_back(renderer->ctx.allocator,
		                        *renderer->ctx.dev,
		                        width,
		                        height,
		                        1,
		                        vk::Format::eR8G8B8A8Snorm,
		                        vk::ImageUsageFlagBits::eColorAttachment |
		                            vk::ImageUsageFlagBits::eSampled,
		                        vk::ImageAspectFlagBits::eColor);

		renderer->ctx.setColorImageLayoutTransition(
		    imageStore.back().image,
		    1,
		    vk::ImageLayout::eUndefined,
		    vk::ImageLayout::eShaderReadOnlyOptimal);

		gbAlbedoViews.push_back(imageStore.back().view);

		// specular
		imageStore.emplace_back(renderer->ctx.allocator,
		                        *renderer->ctx.dev,
		                        width,
		                        height,
		                        1,
		                        vk::Format::eR8G8B8A8Snorm,
		                        vk::ImageUsageFlagBits::eColorAttachment |
		                            vk::ImageUsageFlagBits::eSampled,
		                        vk::ImageAspectFlagBits::eColor);

		renderer->ctx.setColorImageLayoutTransition(
		    imageStore.back().image,
		    1,
		    vk::ImageLayout::eUndefined,
		    vk::ImageLayout::eShaderReadOnlyOptimal);

		gbSpecularViews.push_back(imageStore.back().view);
	}

	renderer->passes[0].addShader(vk::ShaderStageFlagBits::eVertex,
	                             "shaders/gbuffer.vert.spv");
	renderer->passes[0].addShader(vk::ShaderStageFlagBits::eFragment,
	                             "shaders/gbuffer.frag.spv");
	initGeometry(scene);
	renderer->passes[0].addOutput(vk::Format::eR16G16B16A16Sfloat, false);
	renderer->passes[0].addOutput(vk::Format::eR8G8B8A8Snorm, false);
	renderer->passes[0].addOutput(vk::Format::eR8G8B8A8Snorm, false);

	renderData.txIndicesBuffer =
	    UniformBuffer(renderer->ctx.allocator, sizeof(textureIndices));

	// mvp matrices
	std::vector<BufferRef> mvpBufferRefs;
	std::vector<BufferRef> txIndicesBufferRefs;
	for (size_t i = 0; i < renderer->ctx.swapchain.images.size(); ++i) {
		renderData.mvpBuffer.push_back(
		    UniformBuffer(renderer->ctx.allocator, sizeof(UniformBufferObject)));
		mvpBufferRefs.push_back(renderData.mvpBuffer.back().buffer);
		txIndicesBufferRefs.push_back(renderData.txIndicesBuffer.buffer);
	}
	renderer->passes[0].addUniformBufferBinding(renderer->ctx, mvpBufferRefs);

	renderer->passes[0].addUniformBufferBinding(renderer->ctx,
	                                           txIndicesBufferRefs);

	// albedo
	{
		auto                              device = *renderer->ctx.dev;
		BufferMapper<UniformBufferObject> mapper(device,
		                                         renderData.txIndicesBuffer);
		std::memcpy(mapper.data, &textureIndices, sizeof(TextureIndices));
	}

	return {gbNormalViews, gbAlbedoViews, gbSpecularViews};
}

void Graph::setupOutputPass(std::vector<vk::ImageView> gbNormalViews,
                            std::vector<vk::ImageView> gbAlbedoViews,
                            std::vector<vk::ImageView> gbSpecularViews)
{
	renderer->passes[1].addOutput(renderer->ctx.getSwapchainFormat().format,
	                             true);

	auto width  = renderer->ctx.swapchain.width;
	auto height = renderer->ctx.swapchain.height;

	renderer->passes[1].addShader(vk::ShaderStageFlagBits::eVertex,
	                             "shaders/deferred.vert.spv");
	renderer->passes[1].addShader(vk::ShaderStageFlagBits::eFragment,
	                             "shaders/deferred.frag.spv");

	// mvp matrices
	std::vector<BufferRef> mvpBufferRefs;
	for (size_t i = 0; i < renderer->ctx.swapchain.images.size(); ++i) {
		mvpBufferRefs.push_back(renderData.mvpBuffer[i].buffer);
	}
	renderer->passes[1].addUniformBufferBinding(renderer->ctx, mvpBufferRefs);
	// normal
	renderer->passes[1].addTextureBinding(renderer->ctx, gbNormalViews);
	// albedo
	renderer->passes[1].addTextureBinding(renderer->ctx, gbAlbedoViews);
	// specular
	renderer->passes[1].addTextureBinding(renderer->ctx, gbSpecularViews);

	renderer->passes[1].clearSettings.color = glm::vec4(1, 1, 1, 1);
	initImagePlane();
}
