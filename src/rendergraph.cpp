#include <fstream>
#include "rendergraph.h"

using namespace RenderGraph;

//@EXERCISE_METHOD 06 CommandBuffer / textures Texture memory is not
//directly accessible from host memory. Thus we need to create a
//separate staging buffer to upload the texture data to. From here we
//can then copy the memory over to the image
void RenderGraph::uploadTexture(Renderer *renderer,
                                Texture & tx,
                                Image &   img,
                                bool      compute_mipmaps)
{
	auto device    = renderer->ctx.dev;
	auto allocator = renderer->ctx.vma_allocator;

	StagingBuffer stagingBuffer(VmaVulkanAllocation{allocator}, tx.size());

	{
		BufferMapper mapper(stagingBuffer);
		std::memcpy(mapper.data, tx.data(), stagingBuffer.info.size);
	}

	//TODO create a OneShotCommandBuffer and call it cmd. The
	//necessary parameters are found in 'renderer->ctx'. The
	//OneShotCommandBuffer will automatically execute the recorded
	//commands at the end of the scope
	//@EXERCISE
	OneShotCommandBuffer cmd{renderer->ctx.dev,
	                         renderer->ctx.commandPool,
	                         renderer->ctx.graphicsQueue};
	//<==

	//Layout transitions. One of the more ugly aspects of vulkan. I'll spare you this.
	auto transition = defaultTransition();
	transition.newLayout = vk::ImageLayout::eTransferDstOptimal;
	img.setLayout(cmd.cmd, transition);

	//We need to copy each mip map level individually
	Array<vk::BufferImageCopy> copyRegions;
	vk::DeviceSize                   offset{0};
	for (int i = 0; i < tx.levels(); ++i) {
		copyRegions.add({});
	//TODO fill BufferImageCopy. The 'tx' stores width, height and
	//size for each level individually and can be queried with their
	//respective methods. Make sure to update the offset apropriately.
	//@EXERCISE
		copyRegions.last()
		    .setBufferOffset(offset)
		    .setImageExtent({tx.width(i), tx.height(i), 1})
		    .imageSubresource.setAspectMask(vk::ImageAspectFlagBits::eColor)
		    .setMipLevel(i)
		    .setLayerCount(1);
		offset += tx.size(i);
	//<==
	}

	//TODO record the command to copy the buffer to the image (correct
	//imagelayout can be found above).
	//@EXERCISE
	cmd.cmd.copyBufferToImage(stagingBuffer.ref.vkbuffer,
	                          img.image,
	                          vk::ImageLayout::eTransferDstOptimal,
	                          copyRegions.size(),
	                          copyRegions.begin());
	//<==

	if (img.levels > tx.levels() && compute_mipmaps) {
		img.createMipmaps(cmd.cmd, vk::Filter::eNearest, img.levels);
	}
	transition.newLayout = vk::ImageLayout::eShaderReadOnlyOptimal;
	img.setLayout(cmd.cmd, transition);
}

//@EXERCISE_FN 05 Pipeline Generation
Array<uint32_t> readShader(const char *filepath)
{
	std::ifstream file(filepath, std::ios::binary | std::ios::ate);
	if (!file.is_open()) {
		printf("ERROR: could not open shader file %s\n", filepath);
		assert(false);
		exit(EXIT_FAILURE);
	}

	Array<uint32_t> byteCode;
	uint32_t size = file.tellg();
	file.seekg(0);
	byteCode.resize(size / sizeof(uint32_t));
	file.read((char*)byteCode.begin(), size);
	return byteCode;
}

uint32_t RenderGraph::get_node_idx(const hashmap<String, uint32_t> &map,
                                   const char *                     map_name,
                                   StringView                       key,
                                   StringView error_message)
{
	String key_(key);
	if (!map.contains(key_)) {
		printf("%s No %s Node named \"%s\" found\n",
		       error_message.begin(),
		       map_name,
		       key.begin());
		assert(false);
		exit(EXIT_FAILURE);
	}
	return map[key_];
}

bool RenderGraph::enable_renderpass(RenderGraph::Graph &graph,
                                    Renderer &          renderer,
                                    const char *        name,
                                    bool                enable)
{
	auto &   rpNode = graph.getRenderPassNode(name);
	uint32_t rpIdx  = graph.renderPassNodeMap[name];

	bool was_enabled = rpNode.enabled && renderer.passes[rpIdx].enabled;

	if (enable == was_enabled) return false;

	rpNode.enable(graph, renderer, enable);
	return true;
}

void AccelerationStructureNode::createBottomLevel(Graph *   graph,
                                                  Renderer *renderer)
{
	auto &assetNode = graph->assetNodes[asset];

	//hardcode first vertex attribute of asset for position for now
	//TODO find nicer way to map vertex position buffer
	auto &vertexAttributeNode =
	    graph->vertexAttributeNodes.sub(assetNode.vertexAttributes[0]);

	auto &bufferNode = graph->bufferNodes[vertexAttributeNode.bufferIdx];
	BufferRef vertexBuffer = bufferNode.buffers[0].ref;
	BufferRef indexBuffer =
	    graph->bufferNodes[assetNode.indexBufferIdx].buffers[0].ref;

	assert(vertexBuffer.size);
	assert(indexBuffer.size);

	bottomLevels.reserve(assetNode.objectCount);
	geometry.resize(assetNode.objectCount);
	for (uint32_t i = 0; i < assetNode.objectCount; ++i) {
		bottomLevels.add(AccelerationStructure(&renderer->ctx.simple_allocator));
		auto &bottomLevel = bottomLevels[i];
		geometry[i]
		    .setFlags(vk::GeometryFlagBitsNV::eOpaque)
			.setGeometryType(vk::GeometryTypeNV::eTriangles)
		    .geometry.triangles.setVertexData(vertexBuffer.vkbuffer)
		    .setVertexFormat(vk::Format::eR32G32B32Sfloat)
		    .setVertexCount(
		        assetNode.objects.meshData.perVertex.positions.size())
		    .setVertexStride(sizeof(glm::vec3))
		    .setIndexOffset(assetNode.objects.meshData.perMesh.firstIndex[i] *
		                    sizeof(uint32_t))
		    .setIndexCount(assetNode.objects.meshData.perMesh.triangleCnt[i] *
		                   3)
		    .setIndexData(indexBuffer.vkbuffer)
		    .setIndexType(vk::IndexType::eUint32);

		bottomLevel.info.setGeometryCount(1)
		    .setPGeometries(&geometry[i])
		    .setType(vk::AccelerationStructureTypeNV::eBottomLevel)
		    .setFlags(
		        vk::BuildAccelerationStructureFlagBitsNV::ePreferFastTrace |
		        vk::BuildAccelerationStructureFlagBitsNV::eAllowUpdate);

		bottomLevel.create();
	}
}

void AccelerationStructureNode::createTopLevel(Graph *graph, Renderer *renderer)
{
	auto &assetNode = graph->assetNodes[asset];
	topLevel = AccelerationStructure(&renderer->ctx.simple_allocator);

	topLevel.info
	    .setFlags(vk::BuildAccelerationStructureFlagBitsNV::ePreferFastBuild |
	              vk::BuildAccelerationStructureFlagBitsNV::eAllowUpdate)
	    .setType(vk::AccelerationStructureTypeNV::eTopLevel)
	    .setInstanceCount(bottomLevels.size());

	topLevel.create();

	for (uint32_t i = 0; i < renderer->MAX_FRAMES_IN_FLIGHT; ++i) {
		topLevelRefs.push_back(topLevel.structure);
	}
}

void AccelerationStructureNode::buildAccelerationStructure(
    vk::CommandBuffer cmd, Graph *graph, Renderer *renderer, bool update, bool tl_only)
{
	if (!renderer->ctx.supportedDeviceExtensions.contains("VK_NV_ray_tracing"))
		return;
	vk::MemoryBarrier memoryBarrier;
	memoryBarrier.srcAccessMask =
	    vk::AccessFlagBits::eAccelerationStructureWriteNV;
	memoryBarrier.dstAccessMask =
	    vk::AccessFlagBits::eAccelerationStructureReadNV;

	if (!tl_only) {
		for (uint32_t i = 0; i < bottomLevels.size(); ++i) {
			auto &bl = bottomLevels[i];
			cmd.buildAccelerationStructureNV(
			    bl.info,
			    nullptr,
			    0,
			    update ? VK_TRUE : VK_FALSE,
			    bl.structure,
			    update ? bl.structure : nullptr,
			    scratchBuffer.ref.vkbuffer,
			    0,
			    renderer->ctx.dldi);

			cmd.pipelineBarrier(
			    vk::PipelineStageFlagBits::eAccelerationStructureBuildNV,
			    vk::PipelineStageFlagBits::eAccelerationStructureBuildNV,
			    {},
			    {memoryBarrier},
			    {},
			    {});
		}
	}

	auto &instanceDataBuffer = graph->bufferNodes[instanceDataIdx];
	cmd.buildAccelerationStructureNV(topLevel.info,
	                                 instanceDataBuffer.buffers[0].ref.vkbuffer,
	                                 0,
	                                 update ? VK_TRUE : VK_FALSE,
	                                 topLevel.structure,
	                                 update ? topLevel.structure : nullptr,
	                                 scratchBuffer.ref.vkbuffer,
	                                 0,
	                                 renderer->ctx.dldi);

	cmd.pipelineBarrier(
		vk::PipelineStageFlagBits::eAccelerationStructureBuildNV,
		vk::PipelineStageFlagBits::eAccelerationStructureBuildNV,
		{},
		{memoryBarrier},
		{},
		{});
}

void AccelerationStructureNode::init(Graph *graph, Renderer *renderer)
{
	if (asset == ~0u) return;
	if (!renderer->ctx.supportedDeviceExtensions.contains("VK_NV_ray_tracing"))
		return;
	createBottomLevel(graph, renderer);
	createTopLevel(graph, renderer);
	
	auto &instanceDataBuffer = graph->bufferNodes[instanceDataIdx];
	if (instanceDataBuffer.buffers.empty()) {
		instanceDataBuffer.size = sizeof(VkGeometryInstanceNV) * bottomLevels.size();
		instanceDataBuffer.create(graph, renderer);
	}

	size_t totalScratchBufferSize = topLevel.getScratchMemorySize();
	auto &assetNode = graph->assetNodes[asset];
	auto & transformBuffer =
	    graph->bufferNodes[transformationsIdx].buffers[0];
	StagingBuffer stagingBuffer(VmaVulkanAllocation{renderer->ctx.vma_allocator},
	                            instanceDataBuffer.buffers[0].ref.size);
	{
		BufferMapper mapper(stagingBuffer);
		auto *       instanceData = (VkGeometryInstanceNV *)mapper.data;

		BufferMapper mapper2(transformBuffer);
		auto *       transformData = (glm::mat4 *)mapper2.data;

		for (uint32_t i = 0; i < bottomLevels.size(); ++i) {
			totalScratchBufferSize = std::max(
			    totalScratchBufferSize, bottomLevels[i].getScratchMemorySize());

			uint64_t accelHandle{0};
			renderer->ctx.dev.getAccelerationStructureHandleNV(
			    bottomLevels[i].structure,
			    sizeof(accelHandle),
			    &accelHandle,
			    renderer->ctx.dldi);

			// instanceData[i].transform =
			// 	glm::mat3x4{1, 0, 0, 0,
			// 				0, 1, 0, 0,
			// 				0, 0, 1, 0};
			auto t = transformData[i];
			auto x = t[0];
			auto y = t[1];
			auto z = t[2];
			instanceData[i].transform  = glm::mat3x4{x.x, y.x, z.x, t[3].x,
                                                    x.y, y.y, z.y, t[3].y,
                                                    x.z, y.z, z.z, t[3].z};
			instanceData[i].instanceCustomIndex = assetNode.objects.meshData.perMesh.firstIndex[i];
			instanceData[i].mask       = 0xff;
			instanceData[i].hitGroupId = 0;
			instanceData[i].flags =
			    VK_GEOMETRY_INSTANCE_TRIANGLE_CULL_DISABLE_BIT_NV;
			instanceData[i].accelerationStructureHandle = accelHandle;
		}
	}
	scratchBuffer = Buffer(VmaVulkanAllocation{renderer->ctx.vma_allocator},
	                       totalScratchBufferSize,
	                       vk::BufferUsageFlagBits::eRayTracingNV,
	                       GPUVisible::flags);
	{
		OneShotCommandBuffer cmd{renderer->ctx.dev,
		                         renderer->ctx.commandPool,
		                         renderer->ctx.graphicsQueue};

		copyBuffer(
		    cmd.cmd, stagingBuffer.ref, instanceDataBuffer.buffers[0].ref);

		buildAccelerationStructure(cmd.cmd, graph, renderer, false);
	}
}

//@EXERCISE_METHOD 07
void DescriptorSetNode::init(Graph *graph, Renderer *renderer)
{
	if (idx == ~0u) {
		idx = renderer->descriptorSets.size();
		renderer->descriptorSets.add(DescriptorSet(renderer->ctx));
	}

	auto &descriptorSet = renderer->descriptorSets[idx];
	for (auto desc : descriptors) {
		switch (desc.type) {
		case vk::DescriptorType::eUniformBuffer: {
			auto &bufferNode = graph->bufferNodes[desc.idx];
			if (bufferNode.bufferRefs.empty()) {
				printf(
				    "WARNING: BufferNode \"%s\"'s buffers are not "
				    "initialized\n\tFailed trying to add it to DescriptorSet "
				    "%s\n",
				    bufferNode.name.begin(),
				    name.begin());
			}
			else {
				descriptorSet.addUniformBufferBinding(
					renderer->ctx, bufferNode.bufferRefs, desc.shaderStages);
			}
			break;
		}
		case vk::DescriptorType::eStorageBuffer: {
			auto &bufferNode = graph->bufferNodes[desc.idx];
			if (bufferNode.bufferRefs.empty()) {
				printf(
				    "WARNING: BufferNode \"%s\"'s buffers are not "
				    "initialized\n\tFailed trying to add it to DescriptorSet "
				    "%s\n",
				    bufferNode.name.begin(),
				    name.begin());
			}
			else {
				descriptorSet.addStorageBufferBinding(
					renderer->ctx, bufferNode.bufferRefs, desc.shaderStages);
			}
			break;
		}
		case vk::DescriptorType::eStorageImage: {
			auto &imageMeta = imageViewMeta[desc.idx];
			auto &imageNode = graph->imageNodes[imageMeta.imageIdx];
			if (imageNode.idx.empty()) {
				printf(
				    "WARNING: ImageNode \"%s\"'s images are not "
				    "initialized\n\tFailed trying to add it to DescriptorSet "
				    "\"%s\"\n",
				    imageNode.name.begin(),
				    name.begin());
			} else {

				Array<vk::ImageView> imageViews;
				{
					for (size_t i = 0; i < imageNode.idx.size(); i++) {
						auto &mtImage = graph->imageStore[imageNode.idx[i]];
						for (uint32_t lvlOffset = 0;
							    lvlOffset < imageMeta.mipLevelCount;
							    lvlOffset++) {
							// If the requested level is one that exists, create a view for it.
							if (imageMeta.baseMipLevel + lvlOffset <
								  mtImage.levels) {
								uniqueViews.add(mtImage.createUniqueView(
									  imageMeta.baseMipLevel + lvlOffset, 1));
							}
							// Bind the last created view, usually the one for the requested level.
							// If the requested level is out of range, defaults to highest mip level.
							imageViews.add(uniqueViews.last().get());
						}
					}
				}

				descriptorSet.addStorageImageBinding(
				    renderer->ctx, imageViews, desc.shaderStages);
			}
			break;
		}
		case vk::DescriptorType::eCombinedImageSampler: {
			auto &imageMeta = imageViewMeta[desc.idx];
			auto &imageNode = graph->imageNodes[imageMeta.imageIdx];
			if (imageNode.idx.empty()) {
				printf(
				    "WARNING: ImageNode \"%s\"'s images are not "
				    "initialized\n\tFailed trying to add it to DescriptorSet "
				    "\"%s\"\n",
				    imageNode.name.begin(),
				    name.begin());
			} else {

				Array<vk::ImageView> imageViews;
				{
					for (size_t i = 0; i < imageNode.idx.size(); i++) {
						auto &mtImage = graph->imageStore[imageNode.idx[i]];
						uniqueViews.add(
						    mtImage.createUniqueView(imageMeta.baseMipLevel, imageMeta.mipLevelCount));
						imageViews.add(uniqueViews.last().get());
					}
				}
				descriptorSet.addTextureBinding(
				    renderer->ctx, imageViews, desc.shaderStages);
			}
			break;
		}
		case vk::DescriptorType::eAccelerationStructureNV: {
			auto &accelerationStructureNode =
			    graph->accelerationStructureNodes[desc.idx];
			if (accelerationStructureNode.topLevelRefs.empty()) {
				printf(
				    "WARNING: AccelerationStructureNode \"%s\"'s toplevel "
				    "acceleration structures are not "
				    "initialized\n\tFailed trying to add it to DescriptorSet "
				    "%s\n",
				    accelerationStructureNode.name.begin(),
				    name.begin());
			} else {
				descriptorSet.addAccelerationStructureBinding(
				    renderer->ctx,
				    accelerationStructureNode.topLevelRefs,
				    desc.shaderStages);
			}
			break;
		}
		}
	}
}

//@EXERCISE_METHOD 07
void DescriptorSetNode::create(Renderer *renderer)
{
	auto &descriptorSet = renderer->descriptorSets[idx];
	descriptorSet.init(renderer->ctx);

#ifdef DEBUG
	if (!descriptors.empty() && !descriptorSet.sets.empty()) {
		for (size_t i = 0; i < renderer->MAX_FRAMES_IN_FLIGHT; ++i) {
			vk::DebugUtilsObjectNameInfoEXT descNameInfo(
			    vk::ObjectType::eDescriptorSet,
			    (uint64_t)VkDescriptorSet(descriptorSet.sets[i]),
			    name.begin());
			renderer->ctx.dev.setDebugUtilsObjectNameEXT(descNameInfo,
			                                              renderer->ctx.dldi);
			vk::DebugUtilsObjectNameInfoEXT descLayoutNameInfo(
			    vk::ObjectType::eDescriptorSetLayout,
			    (uint64_t)VkDescriptorSetLayout(*descriptorSet.layout),
			    name.begin());
			renderer->ctx.dev.setDebugUtilsObjectNameEXT(descLayoutNameInfo,
			                                              renderer->ctx.dldi);
		}
	}
#endif
}

//@EXERCISE_METHOD 07
void DescriptorSetNode::bind(vk::CommandBuffer cmd,
                             Graph *           graph,
                             Renderer *        renderer,
                             Pipeline *        pipeline,
                             uint32_t          setIdx,
                             uint32_t          i)
{
	cmd.bindDescriptorSets(pipeline->bindPoint,
	                       *pipeline->pipelineLayout,
	                       setIdx,
	                       renderer->descriptorSets[idx].sets[i],
	                       {});
}


uint32_t max_mip_levels(uint32_t width, uint32_t height, uint32_t depth)
{
	return std::log2(std::max(std::max(width, height), depth));
}

void ImageNode::create(Graph *graph, Renderer *renderer, bool setLayout)
{
	if (name == "swapchain") {
		format = renderer->ctx.swapchain.getFormat().format;
		usage  = (VkFlags)renderer->ctx.swapchain.usage;
		inherit_swapchain_resolution = SWAPCHAIN;
		per_swapchain_image          = true;
	}
	//TODO allow recreating image
	if (!idx.empty() ||
	    (width == 0 && !inherit_swapchain_resolution))
		return;

	switch (inherit_swapchain_resolution) {
	case SWAPCHAIN:
		width  = renderer->ctx.swapchain.width;
		height = renderer->ctx.swapchain.height;
		break;
	case RENDERPASS:
		if (renderPassIdx < ~0u) {
			auto &renderPassNode = graph->renderPassNodes[renderPassIdx];
			if (renderPassNode.inherit_swapchain_resolution) {
				width  = renderer->ctx.swapchain.width;
				height = renderer->ctx.swapchain.height;
			} else {
				width  = renderPassNode.width;
				height = renderPassNode.height;
			}
		}
	}

	vk::ImageAspectFlagBits imageAspect = vk::ImageAspectFlagBits::eColor;
	bool depthImage = false;
	if (format == vk::Format::eD32Sfloat) {
		imageAspect = vk::ImageAspectFlagBits::eDepth;
		depthImage = true;
	}

	if (per_swapchain_image) {
		createImagePerSwapchain(graph, renderer);
		return;
	}

	// Adjust mip range
	if (levels != 1u) {
		levels = std::min(std::max(1u, levels),
		                  max_mip_levels(width, height, depth));
	}

	for (int i = 0; i < array_size; ++i) {
		graph->imageStore.add(Image(renderer->ctx.vma_allocator,
		                            renderer->ctx.dev,
		                            width,
		                            height,
		                            depth,
		                            levels,
		                            vk::Format(format),
		                            vk::ImageUsageFlags(usage),
		                            imageAspect));

#ifdef DEBUG
		String objName = name;
		if (array_size > 1) {
			objName = String().format("%s[%i]", name.begin(), i);
		}
		vk::DebugUtilsObjectNameInfoEXT objectNameInfo(
		    vk::ObjectType::eImage,
		    (uint64_t)VkImage(graph->imageStore.last().image),
		    objName.begin());
		renderer->ctx.dev.setDebugUtilsObjectNameEXT(objectNameInfo,
		                                             renderer->ctx.dldi);
#endif

		if (setLayout) {
			OneShotCommandBuffer cmd{renderer->ctx.dev,
			                         renderer->ctx.commandPool,
			                         renderer->ctx.graphicsQueue};

			vk::ImageLayout newLayout = vk::ImageLayout::eShaderReadOnlyOptimal;
			if (!(usage & VK_IMAGE_USAGE_SAMPLED_BIT) &&
			    (usage & VK_IMAGE_USAGE_STORAGE_BIT)) {
				newLayout = vk::ImageLayout::eGeneral;
			}

			if (initialLayout != vk::ImageLayout::eUndefined)
				newLayout = initialLayout;

			if (depthImage) {
				graph->imageStore.last().setDepthLayout(
				    cmd.cmd, vk::ImageLayout::eDepthStencilAttachmentOptimal);
			} else {
				graph->imageStore.last().setLayout(cmd.cmd, newLayout);
			}
		}
	}

	for (int i = 0; i < renderer->MAX_FRAMES_IN_FLIGHT; ++i) {
		for (int j = 0; j < array_size; ++j) {
			idx.add(graph->imageStore.size() - array_size + j);
		}
	}
}

void ImageNode::createImagePerSwapchain(Graph *graph, Renderer *renderer)
{
	OneShotCommandBuffer cmd{renderer->ctx.dev,
	                         renderer->ctx.commandPool,
	                         renderer->ctx.graphicsQueue};

	vk::ImageAspectFlagBits imageAspect = vk::ImageAspectFlagBits::eColor;
	bool depthImage = false;
	if (format == vk::Format::eD32Sfloat) {
		imageAspect = vk::ImageAspectFlagBits::eDepth;
		depthImage = true;
	}

	for (int i = 0; i < renderer->MAX_FRAMES_IN_FLIGHT; ++i) {
		uint64_t dbgImageHandle;
		if (name == "swapchain") {
			format = renderer->ctx.swapchain.getFormat().format;
			dbgImageHandle = (uint64_t)VkImage(renderer->ctx.swapchain.images[i]);
		} else {
			idx.add(graph->imageStore.size());
			graph->imageStore.add(
			    Image(renderer->ctx.vma_allocator,
			          renderer->ctx.dev,
			          width,
			          height,
			          depth,
			          std::min(levels, max_mip_levels(width, height, depth)),
			          vk::Format(format),
			          vk::ImageUsageFlags(usage),
			          imageAspect));

#ifdef DEBUG
			vk::DebugUtilsObjectNameInfoEXT objectNameInfo(
			    vk::ObjectType::eImage,
			    (uint64_t)VkImage(graph->imageStore.last().image),
			    name.begin());
			renderer->ctx.dev.setDebugUtilsObjectNameEXT(objectNameInfo,
			                                              renderer->ctx.dldi);
#endif
			vk::ImageLayout newLayout = vk::ImageLayout::eShaderReadOnlyOptimal;
			if (!(usage & VK_IMAGE_USAGE_SAMPLED_BIT) &&
			    (usage & VK_IMAGE_USAGE_STORAGE_BIT)) {
				newLayout = vk::ImageLayout::eGeneral;
			}

			if (initialLayout != vk::ImageLayout::eUndefined)
				newLayout = initialLayout;

			if (depthImage) {
				graph->imageStore.last().setDepthLayout(
				    cmd.cmd, vk::ImageLayout::eDepthStencilAttachmentOptimal);
			} else {
				graph->imageStore.last().setLayout(cmd.cmd, newLayout);
			}
		}
	}
}

void AssetNode::createGeometryBuffers(Graph *graph, Renderer *renderer)
{
	for (const auto &attribIdx : vertexAttributes) {
		auto &attribNode = graph->vertexAttributeNodes.sub(attribIdx);
		auto &bufferNode = graph->bufferNodes[attribNode.bufferIdx];
		if (bufferNode.size > 0 && bufferNode.buffers.empty()) {
			bufferNode.create(graph, renderer);
		}
	}

	auto &indexBufferNode = graph->bufferNodes[indexBufferIdx];
	if (indexBufferNode.size > 0 && indexBufferNode.buffers.empty())
		indexBufferNode.create(graph, renderer);
}

void AssetNode::bindAttributes(Graph *           graph,
                               Renderer *        renderer,
                               uint32_t          i,
                               vk::CommandBuffer cmd)
{
	Array<vk::Buffer>     buffers;
	Array<vk::DeviceSize> offsets;
	for (auto &attribIdx : vertexAttributes) {
		auto &attrib = graph->vertexAttributeNodes.sub(attribIdx);
		auto &bufferNode = graph->bufferNodes[attrib.bufferIdx];
		assert(i < bufferNode.bufferRefs.size());
		if (!bufferNode.bufferRefs[i].size) continue;

		buffers.add(bufferNode.bufferRefs[i].vkbuffer);
		offsets.add(0);
	}

	if (!buffers.empty()) {
		cmd.bindVertexBuffers(0,
		                      buffers.size(),
		                      buffers.begin(),
		                      offsets.begin());
		auto &idxBuffer = graph->bufferNodes[indexBufferIdx].bufferRefs[i];
		cmd.bindIndexBuffer(idxBuffer.vkbuffer, 0, indexType);
	}
}

void AssetNode::initGeometry(Graph *graph, Renderer *renderer)
{
	if (objects.meshData.perMesh.firstIndex.size() <= 1) return;
	objectCount = objects.meshData.perMesh.firstIndex.size();

	size_t indirectBufferSize =
	    objectCount * sizeof(VkDrawIndexedIndirectCommand);
	indirectBuffer = Buffer(VmaVulkanAllocation{renderer->ctx.vma_allocator},
	                        indirectBufferSize,
	                        vk::BufferUsageFlagBits::eIndirectBuffer,
	                        HostVisible::flags);

	{
		BufferMapper mapper(indirectBuffer);
		auto *data = (VkDrawIndexedIndirectCommand*) mapper.data;
		for (int i = 0; i < objectCount; ++i) {
			data[i].indexCount = objects.meshData.perMesh.triangleCnt[i] * 3;
			data[i].firstIndex    = objects.meshData.perMesh.firstIndex[i];

			data[i].instanceCount = 1;
			data[i].vertexOffset  = 0;
			data[i].firstInstance = 0;
		}
	}
}

void AssetNode::init(Graph *graph, Renderer *renderer)
{
	initGeometry(graph, renderer);
}

void BufferNode::createBufferPerSwapchainImage(Renderer *renderer)
{
	if (!usage || !buffers.empty()) return;
	for (size_t i = 0; i < renderer->MAX_FRAMES_IN_FLIGHT; ++i) {
		VkFlags memoryProperties = GPUVisible::flags;
		if (usage & VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT || host_visible)
			memoryProperties = HostVisible::flags;
		if (cuda_visible) {
			buffers.add(Buffer(
			    CudaAccessibleAllocation{&renderer->ctx.simple_allocator},
			    size,
			    vk::BufferUsageFlags(usage),
			    memoryProperties,
			    true));
		} else {
			buffers.add(Buffer(VmaVulkanAllocation{renderer->ctx.vma_allocator},
			                   size,
			                   vk::BufferUsageFlags(usage),
			                   memoryProperties,
			                   true));
		}
#ifdef DEBUG
		vk::DebugUtilsObjectNameInfoEXT objectNameInfo(
		    vk::ObjectType::eBuffer,
		    (uint64_t)VkBuffer(buffers.last().ref.vkbuffer),
		    name.begin());
		renderer->ctx.dev.setDebugUtilsObjectNameEXT(objectNameInfo,
		                                             renderer->ctx.dldi);
#endif

		bufferRefs.add(buffers.last().ref);
	}
}

void BufferNode::create(Graph *graph, Renderer *renderer)
{
	if (!usage || !buffers.empty() || size == 0) return;

	if (per_swapchain_image) {
		createBufferPerSwapchainImage(renderer);
		return;
	}

	VkFlags memoryProperties = GPUVisible::flags;
	if (host_visible)
		memoryProperties = HostVisible::flags;
	if (cuda_visible) {
		buffers.add(
		    Buffer(CudaAccessibleAllocation{&renderer->ctx.simple_allocator},
		           size,
		           vk::BufferUsageFlags(usage),
		           memoryProperties,
		           true));
	} else {
		buffers.add(Buffer(VmaVulkanAllocation{renderer->ctx.vma_allocator},
		                   size,
		                   vk::BufferUsageFlags(usage),
		                   memoryProperties,
		                   true));
	}

#ifdef DEBUG
	vk::DebugUtilsObjectNameInfoEXT objectNameInfo(
	    vk::ObjectType::eBuffer,
	    (uint64_t)VkBuffer(buffers.last().ref.vkbuffer),
	    name.begin());
	renderer->ctx.dev.setDebugUtilsObjectNameEXT(objectNameInfo,
	                                              renderer->ctx.dldi);
#endif

	for (size_t i = 0; i < renderer->MAX_FRAMES_IN_FLIGHT; ++i) {
		bufferRefs.add(buffers.last().ref);
	}
}

void BufferNode::recreate(Graph &graph, Renderer &renderer)
{
	buffers.clear();
	bufferRefs.clear();
	create(&graph, &renderer);

	for (const auto &usage :
	     graph.bufferUsages[graph.bufferNodeMap[name.begin()]]) {
		if (usage.usage == vk::DescriptorType::eStorageBuffer) {
			auto &d = renderer.descriptorSets[usage.descriptorSetNodeIdx];
			d.buffers[0] = buffers[0].ref;
			d.buffers[1] = buffers[0].ref;
			d.updateDescriptorSets(renderer.ctx);

			for (uint32_t i = 0; i < Renderer::MAX_FRAMES_IN_FLIGHT; ++i) {
				graph.renderPassNodes[usage.renderPassNodeIdx]
					.fillCommandBuffer(&graph, &renderer, i);
			}
		}
	}
}

void ShaderNode::init(Renderer *renderer)
{
	if (byteCodeFileName.empty()) return;

	if (idx < ~0u) {
		renderer->shaderModules[idx] = ShaderModule();
	} else {
		idx = renderer->shaderModules.size();
		renderer->shaderModules.add(ShaderModule());
	}
	
	auto &module = renderer->shaderModules[idx];
	module.create(renderer->ctx.dev, readShader(byteCodeFileName.begin()));
}

//@EXERCISE_METHOD 05
void PipelineNode::initAsGraphicsPipeline(Graph *graph, Renderer *renderer)
{
	if (idx < ~0u) {
		renderer->graphicsPipelines[idx] = GraphicsPipeline(renderer->ctx.dev);
	}
	else {
		idx = renderer->graphicsPipelines.size();
		renderer->graphicsPipelines.add(GraphicsPipeline(renderer->ctx.dev));
	}

	auto &pipeline = renderer->graphicsPipelines[idx];

	hashset<String> addedAttributes;
	for (auto assetNodeIdx : assets) {
		auto &asset = graph->assetNodes[assetNodeIdx];
		for (const auto &attribIdx : asset.vertexAttributes) {
			auto &attrib = graph->vertexAttributeNodes.sub(attribIdx);
			if (!addedAttributes.contains(attrib.name)) {
				addedAttributes.insert(attrib.name);
				size_t stride{0};
				uint32_t binding =
				    pipeline.vertexBindingDescriptions.size();
				for (auto format : attrib.formats) {
					//TODO add a vertexattribute to the pipeline
					//(using the 'addVertexAttribute' method) compute
					//the size in bytes depending on the given format
					//and add it to the stride
					//@EXERCISE
					size_t size{0};
					if (format == vk::Format::eR8G8B8A8Unorm) {
						size = sizeof(uint32_t);
					} else if (format == vk::Format::eR32G32B32Sfloat) {
						size = sizeof(float) * 3;
					} else if (format == vk::Format::eR32G32Sfloat) {
						size = sizeof(float) * 2;
					}
					pipeline.addVertexAttribute(binding, format, stride);
					stride += size;
					//<==
				}
				//TODO add vertex binding to the pipeline (using the
				//'addVertexBinding' method) and pass in the stride
				//@EXERCISE
				pipeline.addVertexBinding(stride);
				//<==
			}
		}
	}

	pipeline.rasterizer.setPolygonMode(polygonMode);
	pipeline.rasterizer.setLineWidth(lineWidth);
}

void PipelineNode::initAsComputePipeline(Graph *graph, Renderer *renderer)
{
	if (idx < ~0u) {
		renderer->computePipelines[idx] = ComputePipeline(renderer->ctx.dev);
	} else {
		idx = renderer->computePipelines.size();
		renderer->computePipelines.add(ComputePipeline(renderer->ctx.dev));
	}
}

bool PipelineNode::initAsRaytracingPipeline(Graph *graph, Renderer *renderer)
{
	if (!renderer->ctx.supportedDeviceExtensions.contains("VK_NV_ray_tracing"))
		return false;

	if (idx < ~0u) {
		renderer->raytracingPipelines[idx] =
		    RaytracingPipeline(renderer->ctx.dev);
	} else {
		idx = renderer->raytracingPipelines.size();
		renderer->raytracingPipelines.add(
		    RaytracingPipeline(renderer->ctx.dev));
	}
	auto &pipeline = renderer->raytracingPipelines[idx];

	pipeline.maxRecursionDepth = maxRecursionDepth;
	return true;
}

void PipelineNode::init(Graph *   graph,
                        Renderer *renderer)
{
	if (renderPassIdx == ~0u) {
		printf("Pipeline %s is not connected to any renderpass. Skipping it.\n", name.begin());
		return;
	}

	Pipeline *p = nullptr;
	switch (type) {
	case PipelineType::None:
		return;
	case PipelineType::Graphics:
	{
		initAsGraphicsPipeline(graph, renderer);
		auto &pipeline = renderer->graphicsPipelines[idx];
		p = &pipeline;

		auto &renderPass = renderer->passes[renderPassIdx];
		for (auto &attachmentRef : renderPass.attachmentRefs) {
			pipeline.colorBlendAttachments.emplace_back();
			auto format =
			    (VkFormat)renderPass.attachments[attachmentRef.attachment]
			        .format;
			bool blending = bool(
			    !renderer->ctx.formatProperties.contains(format) ||
			    (renderer->ctx.formatProperties[format].optimalTilingFeatures &
			     vk::FormatFeatureFlagBits::eColorAttachmentBlend));
			pipeline.colorBlendAttachments.back()
			    .setBlendEnable(blending)
			    .setColorWriteMask(vk::ColorComponentFlagBits::eR |
			                       vk::ColorComponentFlagBits::eG |
			                       vk::ColorComponentFlagBits::eB |
			                       vk::ColorComponentFlagBits::eA)
			    .setSrcColorBlendFactor(colorBlendFactors.src)
			    .setDstColorBlendFactor(colorBlendFactors.dst)
			    .setSrcAlphaBlendFactor(alphaBlendFactors.src)
			    .setDstAlphaBlendFactor(alphaBlendFactors.dst);
		}

		break;
	}
	case PipelineType::Compute:
	{
		initAsComputePipeline(graph, renderer);
		p = &renderer->computePipelines[idx];
		break;
	}
	case PipelineType::Raytracing:
	{
		if (!initAsRaytracingPipeline(graph, renderer)) break;
		p = &renderer->raytracingPipelines[idx];
		break;
	}
	}
	for (auto &shaderInfo : shaders) {
		auto &shaderNode = graph->shaderNodes[shaderInfo.idx];
		auto &module = renderer->shaderModules[shaderNode.idx];

		p->shaders.add({*module.module, shaderInfo.stage, shaderInfo.entry.begin()});
	}

	for (auto pc : pushConstants)
		p->addConstant(pc.size, pc.shaderStages);
}

void PipelineNode::create(Graph *graph, Renderer *renderer)
{
	if (renderPassIdx == ~0u || type == PipelineType::None) {
		return;
	}
								
	printf("Init Pipeline: %s\n", name.begin());
	init(graph, renderer);
	auto &pass = renderer->passes[renderPassIdx];
	std::vector<vk::DescriptorSetLayout> descriptorSetLayouts;
	for (auto descriptorSetIdx : descriptorSets) {
		auto &descriptorSetNode = graph->descriptorSetNodes[descriptorSetIdx];
		auto &descriptorSet = renderer->descriptorSets[descriptorSetNode.idx];
		if (descriptorSet.layout)
			descriptorSetLayouts.push_back(*descriptorSet.layout);
	}

	Pipeline *pipeline;
	switch(type) {
	case PipelineType::Graphics:
	{
		auto *p = &renderer->graphicsPipelines[idx];
		p->init(renderer->ctx,
		        *pass.renderPass,
		        descriptorSetLayouts,
		        pass.width,
		        pass.height,
		        pass.depthImages.size());
		pipeline = p;
		break;
	}
	case PipelineType::Compute:
	{
		auto *p = &renderer->computePipelines[idx];
		p->init(renderer->ctx, descriptorSetLayouts);
		pipeline = p;
		break;
	}
	case PipelineType::Raytracing:
	{
		if (!renderer->ctx.supportedDeviceExtensions.contains(
		        "VK_NV_ray_tracing"))
			return;
		auto *p = &renderer->raytracingPipelines[idx];
		p->init(renderer->ctx, descriptorSetLayouts);
		pipeline = p;

		vk::PhysicalDeviceRayTracingPropertiesNV raytracingProperties;
		vk::PhysicalDeviceProperties2            deviceProperties;

		deviceProperties.pNext = &raytracingProperties;
		renderer->ctx.physicalDevice.getProperties2(&deviceProperties,
		                                            renderer->ctx.dldi);

		{
			shaderBindingTable = Buffer(VmaVulkanAllocation{renderer->ctx.vma_allocator},
			                            shaders.size() * raytracingProperties.shaderGroupHandleSize,
			                            vk::BufferUsageFlagBits::eRayTracingNV,
			                            HostVisible::flags);

			BufferMapper mapper(shaderBindingTable);
			renderer->ctx.dev.getRayTracingShaderGroupHandlesNV(
			    pipeline->pipeline,
			    0,
			    shaders.size(),
			    shaderBindingTable.ref.size,
			    mapper.data,
			    renderer->ctx.dldi);

			for (uint32_t i = 0; i < shaders.size(); ++i) {
				if (vk::ShaderStageFlags(shaders[i].stage) &
				    vk::ShaderStageFlagBits::eClosestHitNV) {
					hitShaderOffset =
					    i * raytracingProperties.shaderGroupHandleSize;
				}
				if (vk::ShaderStageFlags(shaders[i].stage) &
				    vk::ShaderStageFlagBits::eAnyHitNV) {
					hitShaderOffset =
					    i * raytracingProperties.shaderGroupHandleSize;
				}
				if (vk::ShaderStageFlags(shaders[i].stage) &
				    vk::ShaderStageFlagBits::eMissNV) {
					missShaderOffset =
					    i * raytracingProperties.shaderGroupHandleSize;
				}
				if (vk::ShaderStageFlags(shaders[i].stage) &
				    vk::ShaderStageFlagBits::eRaygenNV) {
					raygenShaderOffset =
					    i * raytracingProperties.shaderGroupHandleSize;
				}
			}

		}
		break;
	}
	}

#ifdef DEBUG
	vk::DebugUtilsObjectNameInfoEXT pipeNameInfo(
		vk::ObjectType::ePipeline,
		(uint64_t)VkPipeline(pipeline->pipeline),
		name.begin());
	renderer->ctx.dev.setDebugUtilsObjectNameEXT(pipeNameInfo,
												renderer->ctx.dldi);
	vk::DebugUtilsObjectNameInfoEXT layoutNameInfo(
		vk::ObjectType::ePipelineLayout,
		(uint64_t)VkPipelineLayout(*pipeline->pipelineLayout),
		name.begin());
	renderer->ctx.dev.setDebugUtilsObjectNameEXT(layoutNameInfo,
												renderer->ctx.dldi);
#endif
}

void PipelineNode::bindData(Graph *           graph,
                            Renderer *        renderer,
                            AssetNode &       assetNode,
                            uint32_t          i,
                            vk::CommandBuffer cmd)
{
	assetNode.bindAttributes(graph, renderer, i, cmd);
}

Pipeline* PipelineNode::getPipeline(Renderer *renderer)
{
	switch (type) {
	case PipelineType::Graphics: return &renderer->graphicsPipelines[idx];
	case PipelineType::Compute: return &renderer->computePipelines[idx];
	case PipelineType::Raytracing: return &renderer->raytracingPipelines[idx];
	}
	return nullptr;
}

void PipelineNode::bindDescriptorSets(Graph *            graph,
                                      Renderer *         renderer,
                                      uint32_t           i,
                                      vk::CommandBuffer  cmd)
{
	for (size_t j = 0; j < descriptorSets.size(); ++j) {
		graph->descriptorSetNodes[descriptorSets[j]].bind(
		    cmd, graph, renderer, getPipeline(renderer), j, i);
	}
}

void PipelineNode::executeGraphics(Graph *           graph,
                                   Renderer *        renderer,
                                   uint32_t          i,
                                   vk::CommandBuffer cmd)
{
	bindDescriptorSets(graph, renderer, i, cmd);
	for (auto assetIdx : assets) {
		auto &assetNode = graph->assetNodes[assetIdx];
		bindData(graph, renderer, assetNode, i, cmd);

		auto & indexBufferNode = graph->bufferNodes[assetNode.indexBufferIdx];
		auto &indexBuffer = indexBufferNode.buffers[0];

		if (assetNode.indirectBuffer.ref.vkbuffer) {
			cmd.drawIndexedIndirect(assetNode.indirectBuffer.ref.vkbuffer,
			                        0,
			                        assetNode.objectCount,
			                        sizeof(VkDrawIndexedIndirectCommand));
		} else if (indexBuffer.ref.vkbuffer) {
			cmd.drawIndexed(
			    indexBuffer.ref.size / sizeof(uint32_t), 1, 0, 0, 0);
		}
	}
}

void PipelineNode::executeCompute(Graph *           graph,
                                  Renderer *        renderer,
                                  uint32_t          i,
                                  vk::CommandBuffer cmd)
{
	bindDescriptorSets(graph, renderer, i, cmd);

	auto width  = renderer->ctx.swapchain.width;
	auto height = renderer->ctx.swapchain.height;

	uint32_t threadCnt = width * height + 64;
	if (compute_threads > 0)
		threadCnt = compute_threads;

	cmd.dispatch(threadCnt / 64, 1, 1);
}

void PipelineNode::executeRaytracing(Graph *           graph,
                                     Renderer *        renderer,
                                     uint32_t          i,
                                     vk::CommandBuffer cmd)
{
	if (!renderer->ctx.supportedDeviceExtensions.contains("VK_NV_ray_tracing"))
		return;
	bindDescriptorSets(graph, renderer, i, cmd);

	auto width  = renderer->ctx.swapchain.width;
	auto height = renderer->ctx.swapchain.height;

	size_t stride = shaderBindingTable.ref.size / shaders.size();
	vk::Buffer missShader;
	vk::Buffer hitShader;

	if (missShaderOffset) {
		missShader = shaderBindingTable.ref.vkbuffer;
	}
	if (hitShaderOffset) {
		hitShader = shaderBindingTable.ref.vkbuffer;
	}

	cmd.traceRaysNV(shaderBindingTable.ref.vkbuffer,
	                raygenShaderOffset,
	                missShader,
	                missShaderOffset,
	                stride,
	                hitShader,
	                hitShaderOffset,
	                stride,
	                nullptr, //intersection shader stuff
	                0,
	                0,
	                width,
	                height,
	                1,
	                renderer->ctx.dldi);
}

void PipelineNode::execute(Graph *           graph,
                           Renderer *        renderer,
                           uint32_t          i,
                           vk::CommandBuffer cmd,
                           uint32_t          width,
                           uint32_t          height)
{
	if (!enabled) return;
	switch (type) {
	case PipelineType::Graphics:
	{
		auto &pipeline = renderer->graphicsPipelines[idx];
		pipeline.bind(cmd, width, height);
		executeGraphics(graph, renderer, i, cmd);
		break;
	}
	case PipelineType::Compute:
	{
		auto &pipeline = renderer->computePipelines[idx];
		pipeline.bind(cmd);
		executeCompute(graph, renderer, i, cmd);
		break;
	}
	case PipelineType::Raytracing:
	{
		if (!renderer->ctx.supportedDeviceExtensions.contains(
		        "VK_NV_ray_tracing"))
			return;
		auto &pipeline = renderer->raytracingPipelines[idx];
		pipeline.bind(cmd);
		executeRaytracing(graph, renderer, i, cmd);
		break;
	}
	}

	for (uint32_t idx : descriptorSets) {
		auto &descNode = graph->descriptorSetNodes[idx];
		for (const auto &descriptor : descNode.descriptors) {
			if (descriptor.type == vk::DescriptorType::eStorageBuffer) {
				auto &bufferNode = graph->bufferNodes[descriptor.idx];
				assert(!bufferNode.buffers.empty());
				cmd.pipelineBarrier(
				    vk::PipelineStageFlagBits::eBottomOfPipe,
				    vk::PipelineStageFlagBits::eTopOfPipe,
				    {},
				    {vk::MemoryBarrier(vk::AccessFlagBits::eMemoryWrite,
				                       vk::AccessFlagBits::eMemoryRead |
				                           vk::AccessFlagBits::eMemoryWrite)},
				    {},
				    {});
				// bufferNode
				//     .buffers[std::min(size_t(i), bufferNode.buffers.size() - 1)]
				//     .memoryBarrier(cmd);
			}
		}
	}
}

RenderPassNode::RenderPassNode()
{
}

void RenderPassNode::buildDependencyList(
    Graph *graph, const hashmap<uint32_t, uint32_t, 16> &renderPassOutputImages)
{
	uint32_t renderPassIdx = graph->renderPassNodeMap[name];
	for (auto pipelineIdx : pipelines) {
		for (auto &descriptorSetIdx : graph->pipelineNodes[pipelineIdx].descriptorSets) {
			for (auto desc : graph->descriptorSetNodes[descriptorSetIdx].descriptors) {
				if (desc.type == vk::DescriptorType::eCombinedImageSampler &&
				    renderPassOutputImages.contains(desc.idx)) {
					auto renderPassIdx = renderPassOutputImages[desc.idx];
					dependencies.add(renderPassIdx);
				}
			}
		}
	}
}

void RenderPassNode::init(Graph *graph, Renderer *renderer)
{
	if (inherit_swapchain_resolution) {
		auto &extent =
		    renderer->ctx.swapchain.details.capabilities.currentExtent;
		width  = extent.width;
		height = extent.height;
	}

	uint32_t renderPassIdx = graph->renderPassNodeMap[name];
	renderer->passes.add(RenderPass(name.begin()));
	auto &pass = renderer->passes.last();
	pass.enabled = enabled;

	for (auto &pipelineIdx : pipelines) {
		auto &pipelineNode = graph->pipelineNodes[pipelineIdx];
		if (pipelineNode.type == PipelineType::Graphics)
			pass.isGraphicsPass = true;
		pipelineNode.renderPassIdx =  renderPassIdx;
	}
	pass.clearSettings = clearSettings;

	for (auto &outputIdx : outputs) {
		auto &outputImageNode  = graph->imageNodes[outputIdx];
		vk::ImageLayout layout = vk::ImageLayout::ePresentSrcKHR;
		if (outputIdx > 0) {
			if (outputImageNode.initialLayout != vk::ImageLayout::eUndefined) {
				layout = outputImageNode.initialLayout;
			} else {
				layout = graph->imageStore[outputImageNode.idx[0]].layout;
			}
		}
		renderer->passes[renderPassIdx].addOutput(
		    vk::Format(outputImageNode.format),
		    outputIdx == 0 ? vk::ImageLayout::ePresentSrcKHR
		                   : layout);  // idx 0 is swapchain image
	}

	std::vector<vk::ImageView> views;
	for (int i = 0; i < renderer->MAX_FRAMES_IN_FLIGHT; ++i) {
		for (size_t j = 0; j < outputs.size(); ++j) {
			auto &outputImageNode = graph->imageNodes[outputs[j]];
			if (outputImageNode.name == "swapchain") {
				views.push_back(renderer->ctx.swapchain.views[i].get());
			} else {
				uniqueViews.add(
				    graph->imageStore[outputImageNode.idx[i]].createUniqueView());
				views.push_back(uniqueViews.last().get());
			}
		}
	}

	Array<vk::ImageView> depthImages;
	if (depth && depthImageIdx == ~0u) {
		OneShotCommandBuffer cmd{renderer->ctx.dev,
		                         renderer->ctx.commandPool,
		                         renderer->ctx.graphicsQueue};
		for (int i = 0; i < renderer->MAX_FRAMES_IN_FLIGHT; ++i) {
			graph->imageStore.add(
			    Image(renderer->ctx.vma_allocator,
			          renderer->ctx.dev,
			          width,
			          height,
			          1,
			          1,
			          vk::Format::eD32Sfloat,
			          vk::ImageUsageFlagBits::eDepthStencilAttachment,
			          vk::ImageAspectFlagBits::eDepth));
			uniqueViews.add(graph->imageStore.last().createUniqueView());
			depthImages.add(uniqueViews.last().get());
			graph->imageStore.last().setDepthLayout(
			    cmd.cmd, vk::ImageLayout::eDepthStencilAttachmentOptimal);
		}
	} else if (depthImageIdx != ~0u) {
		auto &imageNode = graph->imageNodes[depthImageIdx];
		for (uint32_t idx : imageNode.idx) {
			uniqueViews.add(graph->imageStore[idx].createUniqueView());
			depthImages.add(uniqueViews.last().get());
		}
	}

	renderer->passes[renderPassIdx].init(
	    renderer->ctx, width, height, views, depthImages);

#ifdef DEBUG
	vk::DebugUtilsObjectNameInfoEXT rpNameInfo(
	    vk::ObjectType::eRenderPass,
	    (uint64_t)VkRenderPass(*renderer->passes[renderPassIdx].renderPass),
	    name.begin());
	renderer->ctx.dev.setDebugUtilsObjectNameEXT(rpNameInfo,
	                                              renderer->ctx.dldi);
	for (int i = 0; i < renderer->MAX_FRAMES_IN_FLIGHT; ++i) {
		vk::DebugUtilsObjectNameInfoEXT cmdNameInfo(
		    vk::ObjectType::eCommandBuffer,
		    (uint64_t)VkCommandBuffer(
		        renderer->passes[renderPassIdx].commandBuffers[i].cmd),
		    name.begin());
		renderer->ctx.dev.setDebugUtilsObjectNameEXT(cmdNameInfo,
		                                             renderer->ctx.dldi);
	}
#endif
}

void RenderPassNode::enable(Graph &graph, Renderer &renderer, bool enable)
{
	enabled = enable;
	renderer.passes[graph.renderPassNodeMap[name]].enabled = enable;
}

void RenderPassNode::fillCommandBuffer(Graph *   graph,
                                       Renderer *renderer,
                                       uint32_t  i)
{
	if (!customDraw) defaultDraw(graph, renderer, i);
}

void RenderPassNode::preTransitions(Graph *   graph,
                                    Renderer *renderer,
                                    uint32_t  i)
{
	uint32_t           renderPassIdx = graph->renderPassNodeMap[name];
	auto &             pass          = renderer->passes[renderPassIdx];
	vk::CommandBuffer &cmd           = pass.commandBuffers[i].cmd;

	for (const auto &transitionInfo : pre_transitions) {
		const auto &imageNode = graph->imageNodes[transitionInfo.imageIdx];
		auto &      transition = transitionInfo.transition;
		for (int j = 0; j < imageNode.array_size; ++j) {
			if (imageNode.format != vk::Format::eD32Sfloat) {
				if (transitionInfo.imageIdx == 0) {
					Image::setLayout(
					    cmd, renderer->ctx.swapchain.images[i], transition);
				} else {
					auto &image = graph->imageStore[imageNode.idx[i] + j];
					image.setLayout(cmd, transition);
				}
			} else {
				//TODO fix transitions for depth images as well
				auto &image = graph->imageStore[imageNode.idx[i] + j];
				image.setDepthLayout(cmd, transition.newLayout);
			}
		}
	}
}

void RenderPassNode::postTransitions(Graph *   graph,
                                     Renderer *renderer,
                                     uint32_t  i)
{
	uint32_t           renderPassIdx = graph->renderPassNodeMap[name];
	auto &             pass          = renderer->passes[renderPassIdx];
	vk::CommandBuffer &cmd           = pass.commandBuffers[i].cmd;

	for (const auto &transitionInfo : post_transitions) {
		const auto &imageNode = graph->imageNodes[transitionInfo.imageIdx];
		for (int j = 0; j < imageNode.array_size; ++j) {
			auto &transition = transitionInfo.transition;
			if (imageNode.format != vk::Format::eD32Sfloat) {
				if (transitionInfo.imageIdx == 0) {
					Image::setLayout(
					    cmd, renderer->ctx.swapchain.images[i], transition);
				} else {
					auto &image = graph->imageStore[imageNode.idx[i] + j];
					image.setLayout(cmd, transition);
				}
			} else {
				auto &image = graph->imageStore[imageNode.idx[i] + j];
				image.setDepthLayout(cmd, transition.newLayout);
			}
		}
	}
}

void RenderPassNode::defaultDraw(Graph *graph, Renderer *renderer, uint32_t i)
{
	uint32_t renderPassIdx = graph->renderPassNodeMap[name];
	auto &pass = renderer->passes[renderPassIdx];
	auto cmd = pass.beginSubCommandBuffer(i);
	preTransitions(graph, renderer, i);
	for (uint32_t pipelineIdx : pipelines) {
		auto &pipelineNode = graph->pipelineNodes[pipelineIdx];
		pipelineNode.execute(graph, renderer, i, cmd, width, height);
	}
	postTransitions(graph, renderer, i);
	cmd.end();
}

VertexAttributeNode& Graph::getVertexAttributeNode(const char *name)
{
	if (!vertexAttributeNodes.contains(name)) {
		printf("ERROR: No VertexAttributeNode named %s found\n", name);
		assert(false);
		exit(EXIT_FAILURE);
	}
	return vertexAttributeNodes.get(name);
}

AssetNode& Graph::getAssetNode(const char *name)
{
	if (!assetNodeMap.contains(name)) {
		printf("ERROR: No AssetNode named %s found\n", name);
		assert(false);
		exit(EXIT_FAILURE);
	}
	return assetNodes[assetNodeMap[name]];
}

RenderPassNode& Graph::getRenderPassNode(const char *name)
{
	if (!renderPassNodeMap.contains(name)) {
		printf("ERROR: No RenderPassNode named %s found\n", name);
		assert(false);
		exit(EXIT_FAILURE);
	}
	return renderPassNodes[renderPassNodeMap[name]];
}

BufferNode& Graph::getBufferNode(const char *name)
{
	if (!bufferNodeMap.contains(name)) {
		printf("ERROR: No BufferNode named %s found\n", name);
		assert(false);
		exit(EXIT_FAILURE);
	}
	return bufferNodes[bufferNodeMap[name]];
}

ShaderNode& Graph::getShaderNode(const char *name)
{
	if (!shaderNodeMap.contains(name)) {
		printf("ERROR: No ShaderNode named %s found\n", name);
		assert(false);
		exit(EXIT_FAILURE);
	}
	return shaderNodes[shaderNodeMap[name]];
}

ImageNode& Graph::getImageNode(const char *name)
{
	if (!imageNodeMap.contains(name)) {
		printf("ERROR: No ImageNode named %s found\n", name);
		assert(false);
		exit(EXIT_FAILURE);
	}
	return imageNodes[imageNodeMap[name]];
}

PipelineNode &Graph::getPipelineNode(const char *name)
{
	if (!pipelineNodeMap.contains(name)) {
		printf("ERROR: No PipelineNode named %s found\n", name);
		assert(false);
		exit(EXIT_FAILURE);
	}
	return pipelineNodes[pipelineNodeMap[name]];
}

DescriptorSetNode& Graph::getDescriptorSetNode(const char *name)
{
	if (!descriptorSetNodeMap.contains(name)) {
		printf("ERROR: No DescriptorSetNode named %s found\n", name);
		assert(false);
		exit(EXIT_FAILURE);
	}
	return descriptorSetNodes[descriptorSetNodeMap[name]];
}

AccelerationStructureNode& Graph::getAccelerationStructureNode(const char *name)
{
	if (!accelerationStructureNodeMap.contains(name)) {
		printf("ERROR: No AccelerationStructureNode named %s found\n", name);
		assert(false);
		exit(EXIT_FAILURE);
	}
	return accelerationStructureNodes[accelerationStructureNodeMap[name]];
}

Graph::Graph()
{
	//hardcode swapchain image
	imageNodes.add(ImageNode());
	imageNodes[0].name = "swapchain";
	imageNodeMap.insert("swapchain", 0);
}

void Graph::buildDependencyList()
{
	hashmap<uint32_t, uint32_t, 16> renderPassOutputImages;
	for (uint32_t i = 0; i < renderPassNodes.size(); ++i) {
		auto &node = renderPassNodes[i];
		for (uint32_t outputIdx : node.outputs) {
			renderPassOutputImages.insert(outputIdx, i);
		}
	}

	for (auto &passNode : renderPassNodes) {
		passNode.buildDependencyList(this, renderPassOutputImages);
	}
}

bool is_graphics_pass(Graph &graph, uint32_t renderPassNodeIdx)
{
	if (renderPassNodeIdx == ~0u) return false;
	for (auto &pIdx : graph.renderPassNodes[renderPassNodeIdx].pipelines) {
		if (graph.pipelineNodes[pIdx].type == PipelineType::Graphics)
			return true;
	}
	return false;
}

vk::PipelineStageFlags old_pipeline_stage_from_pipeline_type(PipelineType type)
{
	switch (type) {
	case PipelineType::Graphics:
		return vk::PipelineStageFlagBits::eBottomOfPipe;
	case PipelineType::Compute:
		return vk::PipelineStageFlagBits::eBottomOfPipe;
	case PipelineType::Raytracing:
		return vk::PipelineStageFlagBits::eBottomOfPipe;
	case PipelineType::None:
		return {};
	}
	return vk::PipelineStageFlagBits::eBottomOfPipe;
}

vk::PipelineStageFlags new_pipeline_stage_from_pipeline_type(PipelineType type)
{
	switch (type) {
	case PipelineType::Graphics:
		return vk::PipelineStageFlagBits::eAllGraphics;
	case PipelineType::Compute:
		return vk::PipelineStageFlagBits::eComputeShader;
	case PipelineType::Raytracing:
		return vk::PipelineStageFlagBits::eRayTracingShaderNV;
	case PipelineType::None:
		return {};
	}
	return vk::PipelineStageFlagBits::eTopOfPipe;
}

ImageTransition get_transition(PipelineType    currentPipeline,
                               vk::ImageLayout currentLayout,
                               PipelineType    lastPipeline,
                               vk::ImageLayout lastLayout)
{
	ImageTransition transition = defaultTransition();
	transition.newLayout       = currentLayout;
	transition.oldLayout       = lastLayout;
	transition.oldStage = old_pipeline_stage_from_pipeline_type(lastPipeline);
	transition.newStage =
	    new_pipeline_stage_from_pipeline_type(currentPipeline);
	transition.srcAccess = vk::AccessFlagBits::eMemoryWrite;
	transition.dstAccess =
	    vk::AccessFlagBits::eMemoryRead | vk::AccessFlagBits::eMemoryWrite;
	return transition;
}

void cache_buffer_usages(RenderGraph::Graph &graph)
{
	graph.bufferUsages.resize(graph.bufferNodes.size());

	for (uint32_t bIdx = 0; bIdx < graph.bufferNodes.size(); ++bIdx) {
		for (uint32_t rpIdx = 0; rpIdx < graph.renderPassNodes.size();
		     ++rpIdx) {
			const auto &rpNode = graph.renderPassNodes[rpIdx];
			for (uint32_t pIdx : rpNode.pipelines) {
				const auto &pNode = graph.pipelineNodes[pIdx];
				for (uint32_t dIdx : pNode.descriptorSets) {
					const auto &dNode = graph.descriptorSetNodes[dIdx];
					for (const auto &desc : dNode.descriptors) {
						switch(desc.type) {
						case vk::DescriptorType::eStorageBuffer:
						case vk::DescriptorType::eUniformBuffer:
							graph.bufferUsages[0].add({rpIdx, pIdx, dIdx, desc.type});
							break;
						}
					}
				}
			}
		}
	}
}

void RenderGraph::create_layout_transitions(Graph &graph, RenderQueueElement &e)
{
	graph.imageUsages.clear();
	graph.imageUsages.resize(graph.imageNodes.size());

	hashset<uint32_t> descNodeReferenced;
	// first track where the image is used and for what
	for (uint32_t idx : e.queue) {
		auto &rp = graph.renderPassNodes[idx];
		if (!rp.enabled) continue;
		rp.pre_transitions.clear();
		rp.post_transitions.clear();
		for (uint32_t outIdx : rp.outputs) {
			auto &imageNode = graph.imageNodes[outIdx];
			graph.imageUsages[outIdx].add(
			    {idx, ~0u, vk::ImageLayout::eColorAttachmentOptimal});
		}
		for (uint32_t pIdx : rp.pipelines) {
			auto &pipelineNode = graph.pipelineNodes[pIdx];
			if (pipelineNode.type == PipelineType::None) continue;
			for (uint32_t dIdx : pipelineNode.descriptorSets) {
				descNodeReferenced.insert(dIdx);
				auto &descNode = graph.descriptorSetNodes[dIdx];
				for (auto &descriptor : descNode.descriptors) {
					if (descriptor.type ==
					    vk::DescriptorType::eCombinedImageSampler) {
						graph
						    .imageUsages[descNode
						                     .imageViewMeta[descriptor.idx]
						                     .imageIdx]
						    .add({idx,
						          pIdx,
						          vk::ImageLayout::eShaderReadOnlyOptimal});
					} else if (descriptor.type ==
					           vk::DescriptorType::eStorageImage) {
						graph
						    .imageUsages[descNode
						                     .imageViewMeta[descriptor.idx]
						                     .imageIdx]
						    .add(
						    {idx, pIdx, vk::ImageLayout::eGeneral});
					}
				}
			}
		}
	}

	graph.imageUsages[0].add({~0u, ~0u, vk::ImageLayout::ePresentSrcKHR});

	// lets assume that all descriptorsetNodes that just float around
	// e.g. aren't referenced in a pipelineNode are used for GUI output
	// so they're usually referenced in the output pipeline and used at
	// the end of a frame.
	auto &lastPass = graph.renderPassNodes[e.queue.last()];
	if (!lastPass.pipelines.empty()) {
		auto  outputPipelineIdx  = lastPass.pipelines[0];
		auto &outputPipelineNode = graph.pipelineNodes[outputPipelineIdx];
		for (uint32_t i = 0; i < graph.descriptorSetNodes.size(); ++i) {
			auto &descNode = graph.descriptorSetNodes[i];
			if (!descNodeReferenced.contains(i) &&
			    descNode.descriptors.size() == 1 &&
			    descNode.descriptors[0].type ==
			        vk::DescriptorType::eCombinedImageSampler) {
				graph
				    .imageUsages[descNode
				                     .imageViewMeta[descNode.descriptors[0].idx]
				                     .imageIdx]
				    .add({e.queue.last(),
				          outputPipelineIdx,
				          vk::ImageLayout::eShaderReadOnlyOptimal});
			}
		}
	}

	for (uint32_t i = 0; i < graph.imageUsages.size(); ++i) {
		for (uint32_t j = 0; j < graph.imageUsages[i].size(); ++j) {
			auto       currentUsage = graph.imageUsages[i][j];
			ImageUsage lastUsage;
			if (j == 0) {
				lastUsage                         = graph.imageUsages[i].last();
				graph.imageNodes[i].initialLayout = lastUsage.neededLayout;
			} else {
				lastUsage = graph.imageUsages[i][j - 1];
			}
			if (currentUsage.pipelineNodeIdx == ~0u &&
				currentUsage.renderPassNodeIdx < ~0u) {
				// RenderPass output image; previous data is
				// overwritten here, so previous layout doesn't
				// matter;
				continue;
			}
			if (lastUsage.pipelineNodeIdx == ~0u &&
				lastUsage.renderPassNodeIdx < ~0u) {
				graph.imageNodes[i].initialLayout =
					currentUsage.neededLayout;
				// RenderPass output image; correct post layout is passed to
				// addOutput in RenderPassNode::init
				continue;
			}
			PipelineType currentType{PipelineType::None};
			PipelineType lastType{PipelineType::None};
			if (currentUsage.pipelineNodeIdx < ~0u)
				currentType =
					graph.pipelineNodes[currentUsage.pipelineNodeIdx].type;
			if (lastUsage.pipelineNodeIdx < ~0u)
				lastType =
					graph.pipelineNodes[lastUsage.pipelineNodeIdx].type;

			//if last layout was general, we might have written to the
			//image, so we need a memory barrier here as well.
			if (currentUsage.neededLayout != lastUsage.neededLayout ||
			    lastUsage.neededLayout == vk::ImageLayout::eGeneral) {
				ImageTransition transition =
				    get_transition(currentType,
				                   currentUsage.neededLayout,
				                   lastType,
				                   lastUsage.neededLayout);

				if (i == 0) {
					if (currentUsage.renderPassNodeIdx == ~0u) {
						graph.renderPassNodes[lastUsage.renderPassNodeIdx]
						    .post_transitions.add({transition, i});
						continue;
					}
				}
				if (is_graphics_pass(graph, currentUsage.renderPassNodeIdx)) {
					// cant put the transition in here, must put it in the
					// previous pass
					if (is_graphics_pass(graph, lastUsage.renderPassNodeIdx)) {
						// cant put in the last one either? need to add a new
						// pass
						// TODO
						throw std::runtime_error(
						    "cannot have layout trainsitions between two "
						    "graphics passes as of now");
					} else {
						graph.renderPassNodes[lastUsage.renderPassNodeIdx]
						    .post_transitions.add({transition, i});
					}
				} else {
					graph.renderPassNodes[currentUsage.renderPassNodeIdx]
					    .pre_transitions.add({transition, i});
				}
			}
		}
	}
}

uint32_t Graph::createRenderQueue(const String &entry)
{
	Stack<uint32_t, 16> renderPassStack;

	//find output node and map images of renderpass outputs to the
	//renderpasses in which they're written to

	auto entryIdx = renderPassNodeMap[entry];

	uint32_t ret = queues.size();
	queues.add(RenderQueueElement());
	auto &e = queues.last();

	renderPassStack.push(entryIdx);

	Array<uint32_t> renderQueue;
	//fill remaining queue recursively
	while (!renderPassStack.empty()) {
		auto idx = renderPassStack.pop();
		renderQueue.add(idx);
		for (uint32_t depIdx : renderPassNodes[idx].dependencies) {
			renderPassStack.push(depIdx);
		}
	}

	hashset<uint32_t, 16> added;
	for (uint32_t j = 0; j < renderQueue.size(); ++j) {
		uint32_t idx = renderQueue[renderQueue.size() - j - 1];
		if (added.contains(idx)) continue;
		added.insert(idx);
		e.queue.add(idx);
	}
	create_layout_transitions(*this, e);
	cache_buffer_usages(*this);

	return ret;
}

void Graph::fillCommandBuffers(Renderer *renderer)
{
	for (int i = 0; i < renderer->MAX_FRAMES_IN_FLIGHT; ++i) {
		for (auto &node : renderPassNodes) {
			node.fillCommandBuffer(this, renderer, i);
		}
	}
}

void Graph::configureRenderer(Renderer *renderer)
{
	auto & swpExtent = renderer->ctx.swapchain.details.capabilities.currentExtent;
	for (auto &node : bufferNodes) { node.create(this, renderer); }
	for (auto &node : imageNodes) { node.create(this, renderer); }
	for (auto &node : assetNodes) { node.init(this, renderer); }
	for (auto &node : accelerationStructureNodes) { node.init(this, renderer); }
	for (auto &node : shaderNodes) { node.init(renderer); }
	for (auto &node : renderPassNodes) { node.init(this, renderer); }

	for (auto &node : descriptorSetNodes) { node.init(this, renderer); }

	// the pool can allocate exactly as many descriptorsets as
	// necessary. Hence the need to init descriptorsets and pipelines
	// before creating the pool
	renderer->ctx.setupDescriptorPool();
	for (auto &node : descriptorSetNodes) { node.create(renderer); }
	// Also, pipelines need a discriptorsetlayout during creation
	for (auto &node : pipelineNodes) { node.create(this, renderer); }

	fillCommandBuffers(renderer);
}
