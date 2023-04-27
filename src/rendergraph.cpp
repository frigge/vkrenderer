#include <fstream>
#include "vulkan_include.h"
#include "queue.h"
#include "rendergraph.h"

using namespace RenderGraph;

void RenderGraph::uploadTexture(Renderer *renderer,
                                Texture & tx,
                                Image &   img,
                                bool      compute_mipmaps)
{
	auto device    = renderer->ctx.dev;
	auto allocator = renderer->ctx.vma_allocator;

	Buffer stagingBuffer(VmaBufferAllocation{allocator},
	                     tx.size(),
	                     vk::BufferUsageFlagBits::eTransferSrc,
	                     HostVisible::flags);

	{
		BufferMapper mapper(stagingBuffer);
		std::memcpy(mapper.data, tx.data(), stagingBuffer.info.size);
	}

	OneShotCommandBuffer cmd{renderer->ctx.dev,
	                         renderer->ctx.commandPool,
	                         renderer->ctx.graphicsQueue};

	auto transition = defaultTransition();
	transition.newLayout = vk::ImageLayout::eTransferDstOptimal;
	img.setLayout(cmd.cmd, transition);

	Array<vk::BufferImageCopy> copyRegions;
	vk::DeviceSize             offset{0};
	for (int i = 0; i < tx.levels(); ++i) {
		copyRegions.add({});
		copyRegions.last()
		    .setBufferOffset(offset)
		    .setImageExtent({tx.width(i), tx.height(i), 1})
		    .imageSubresource.setAspectMask(vk::ImageAspectFlagBits::eColor)
		    .setMipLevel(i)
		    .setLayerCount(1);
		offset += tx.size(i);
	}

	cmd.cmd.copyBufferToImage(stagingBuffer.ref.vkbuffer,
	                          img.image,
	                          vk::ImageLayout::eTransferDstOptimal,
	                          copyRegions.size(),
	                          copyRegions.begin());

	if (img.levels > tx.levels() && compute_mipmaps) {
		img.createMipmaps(cmd.cmd, vk::Filter::eLinear, img.levels);
	}
	transition.newLayout = vk::ImageLayout::eGeneral;
	img.setLayout(cmd.cmd, transition);
}

void RenderGraph::downloadTexture(Renderer *renderer,
                                  Texture & tx,
                                  Image &   img)
{
	auto device    = renderer->ctx.dev;
	auto allocator = renderer->ctx.vma_allocator;
	
	Buffer stagingBuffer(VmaBufferAllocation{allocator},
	                     tx.size(),
	                     vk::BufferUsageFlagBits::eTransferDst,
	                     HostVisible::flags);

	{
		OneShotCommandBuffer cmd{renderer->ctx.dev,
		                         renderer->ctx.commandPool,
		                         renderer->ctx.graphicsQueue};

		auto prev_layout     = img.layout;
		auto transition      = defaultTransition();
		transition.newLayout = vk::ImageLayout::eTransferSrcOptimal;
		img.setLayout(cmd.cmd, transition);

		Array<vk::BufferImageCopy> copyRegions;
		vk::DeviceSize             offset{0};
		for (int i = 0; i < tx.levels(); ++i) {
			copyRegions.add({});
			copyRegions.last()
			    .setBufferOffset(offset)
			    .setImageExtent({tx.width(i), tx.height(i), 1})
			    .imageSubresource.setAspectMask(vk::ImageAspectFlagBits::eColor)
			    .setMipLevel(i)
			    .setLayerCount(1);
			offset += tx.size(i);
		}

		cmd.cmd.copyImageToBuffer(img.image,
		                          vk::ImageLayout::eTransferSrcOptimal,
		                          stagingBuffer.ref.vkbuffer,
		                          copyRegions.size(),
		                          copyRegions.begin());

		transition.newLayout = vk::ImageLayout::eGeneral;
		img.setLayout(cmd.cmd, transition);
	}
	{
		BufferMapper mapper(stagingBuffer);
		std::memcpy(tx.data(), mapper.data, stagingBuffer.info.size);
	}
}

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
	auto &rpNode      = graph.getRenderPassNode(name);
	bool  was_enabled = rpNode.enabled && renderer.passes[rpNode.idx].enabled;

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

	//TODO maybe store objectCount directly on the acceleration
	//structure?!  Better still: Move the acceleration structure
	//creation/building to the raytracing module.
	uint32_t objectCount = assetNode.objects.meshData.perMesh.firstIndex.size();
	bottomLevels.reserve(objectCount);
	geometry.resize(objectCount);
	for (uint32_t i = 0; i < objectCount; ++i) {
		bottomLevels.add(
		    AccelerationStructure(&renderer->ctx.simple_allocator));
		auto &bottomLevel = bottomLevels[i];
		geometry[i]
		    .setFlags(vk::GeometryFlagBitsNV::eOpaque)
		    .setGeometryType(vk::GeometryTypeNV::eTriangles)
		    .geometry.triangles.setVertexData(vertexBuffer.vkbuffer)
		    .setVertexFormat(vk::Format::eR32G32B32Sfloat)
		    .setVertexStride(sizeof(glm::vec3))
		    .setIndexData(indexBuffer.vkbuffer)
		    .setIndexType(vk::IndexType::eUint32)
		    .setVertexCount(
		        assetNode.objects.meshData.perVertex.positions.size())
		    .setIndexOffset(assetNode.objects.meshData.perMesh.firstIndex[i] *
		                    sizeof(uint32_t))
		    .setIndexCount(assetNode.objects.meshData.perMesh.triangleCnt[i] *
		                   3);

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
		topLevelRefs.add(topLevel.structure);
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
	    vk::AccessFlagBits::eAccelerationStructureWriteNV;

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
	Buffer stagingBuffer(VmaBufferAllocation{renderer->ctx.vma_allocator},
	                     instanceDataBuffer.buffers[0].ref.size,
	                     vk::BufferUsageFlagBits::eTransferSrc,
	                     HostVisible::flags);
	{
		BufferMapper mapper(stagingBuffer);
		auto *       instanceData = (VkGeometryInstanceNV *)mapper.data;

		BufferMapper mapper2(transformBuffer);
		auto *       transformData = (glm::mat4 *)mapper2.data;

		for (uint32_t i = 0; i < bottomLevels.size(); ++i) {
			totalScratchBufferSize = std::max(
			    totalScratchBufferSize, bottomLevels[i].getScratchMemorySize());

			uint64_t accelHandle{0};
			CHECK_VK_ERROR(renderer->ctx.dev.getAccelerationStructureHandleNV(
			    bottomLevels[i].structure,
			    sizeof(accelHandle),
			    &accelHandle,
			    renderer->ctx.dldi));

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
	scratchBuffer = Buffer(VmaBufferAllocation{renderer->ctx.vma_allocator},
	                       totalScratchBufferSize,
	                       vk::BufferUsageFlagBits::eRayTracingNV,
	                       GPUVisible::flags);
	{
		OneShotCommandBuffer cmd{renderer->ctx.dev,
		                         renderer->ctx.commandPool,
		                         renderer->ctx.graphicsQueue};

		cmd.cmd.copyBuffer(stagingBuffer.ref.vkbuffer,
		                   instanceDataBuffer.buffers[0].ref.vkbuffer,
		                   {{0, 0, stagingBuffer.ref.size}});

		buildAccelerationStructure(cmd.cmd, graph, renderer, false);
	}
}

void DescriptorSetNode::init(Graph *graph, Renderer *renderer)
{
	if (!usage_cnt && !name.contains("output")) {
		printf("DescriptorSet %s is not used, skipping\n", name.begin());
		return;
	}

	if (idx == ~0u) {
		idx = renderer->descriptorSets.size();
		renderer->descriptorSets.add(DescriptorSet(renderer->ctx));
	}
	uniqueViews.clear();

	auto &descriptorSet = renderer->descriptorSets[idx];
	descriptorSet.reset();

	for (auto desc : descriptors) {
		const char *nodeType;
		String      nodeName;
		bool        added = true;
		switch (desc.type) {
		case vk::DescriptorType::eUniformBuffer:
		case vk::DescriptorType::eStorageBuffer: {
			nodeType         = "BufferNode";
			auto &bufferNode = graph->bufferNodes[desc.idx];
			nodeName         = bufferNode.name;
			if (desc.type == vk::DescriptorType::eUniformBuffer) {
				added = descriptorSet.addUniformBufferBinding(
				    renderer->ctx, bufferNode.bufferRefs, desc.shaderStages);
			} else {
				added = descriptorSet.addStorageBufferBinding(
				    renderer->ctx, bufferNode.bufferRefs, desc.shaderStages);
			}
			break;
		}
		case vk::DescriptorType::eStorageImage: {
			auto &imageMeta = imageViewMeta[desc.idx];
			auto &imageNode = graph->imageNodes[imageMeta.imageIdx];
			nodeType        = "ImageNode";
			nodeName        = imageNode.name;
			Array<vk::ImageView> imageViews;
			{
				for (size_t i = 0; i < imageNode.idx.size(); i++) {
					auto &img = graph->imageStore[imageNode.idx[i]];
					for (uint32_t lvlOffset = 0;
					     lvlOffset < imageMeta.mipLevelCount;
					     lvlOffset++) {
						// If the requested level is one that exists, create
						// a view for it.
						if (imageMeta.baseMipLevel + lvlOffset < img.levels) {
							uniqueViews.add(img.createUniqueView(
							    {.mipRangeStart =
							         imageMeta.baseMipLevel + lvlOffset,
							     .mipRangeEnd =
							         imageMeta.baseMipLevel + lvlOffset + 1,
							     .layerRangeStart = 0,
							     .layerRangeEnd   = 1}));
						}
						// Bind the last created view, usually the one for the
						// requested level. If the requested level is out of
						// range, defaults to highest mip level.
						imageViews.add(uniqueViews.last().get());
					}
				}
			}

			added = descriptorSet.addStorageImageBinding(
			    renderer->ctx, imageViews, desc.shaderStages);
			break;
		}
		case vk::DescriptorType::eCombinedImageSampler: {
			auto &imageMeta = imageViewMeta[desc.idx];
			auto &imageNode = graph->imageNodes[imageMeta.imageIdx];
			nodeType         = "ImageNode";
			nodeName         = imageNode.name;

			Array<vk::ImageView> imageViews;
			bool                 is_depth = false;
			for (size_t i = 0; i < imageNode.idx.size(); i++) {
				auto &image = graph->imageStore[imageNode.idx[i]];
				is_depth    = image.format == vk::Format::eD32Sfloat;
				uniqueViews.add(image.createUniqueView(
				    {.mipRangeStart = imageMeta.baseMipLevel,
				     .mipRangeEnd =
				         imageMeta.baseMipLevel + imageMeta.mipLevelCount,
				     .layerRangeStart = 0,
				     .layerRangeEnd   = 1}));
				imageViews.add(uniqueViews.last().get());
			}
			added = descriptorSet.addTextureBinding(
			    renderer->ctx, imageViews, desc.shaderStages, is_depth);
			break;
		}
		case vk::DescriptorType::eAccelerationStructureNV: {
			auto &accelerationStructureNode =
			    graph->accelerationStructureNodes[desc.idx];

			nodeType         = "AccelerationStructureNode";
			nodeName         = accelerationStructureNode.name;

			added = descriptorSet.addAccelerationStructureBinding(
			    renderer->ctx,
			    accelerationStructureNode.topLevelRefs,
			    desc.shaderStages);
			break;
		}
		}
		if (!added) {
			printf(
			    "WARNING: %s \"%s\"'s buffers are not "
			    "initialized\n\tFailed trying to add it to "
			    "DescriptorSet "
			    "%s\n",
			    nodeType,
			    nodeName.begin(),
			    name.begin());
		}
	}
}

void DescriptorSetNode::create(Renderer *renderer)
{
	if (!usage_cnt && !name.contains("output")) {
		return;
	}

	auto &descriptorSet = renderer->descriptorSets[idx];
	descriptorSet.samplerFilter = samplerFilter;
	descriptorSet.init(renderer->ctx);

#ifdef DEBUG
	if (!descriptors.empty() && !descriptorSet.sets.empty()) {
		for (size_t i = 0; i < renderer->MAX_FRAMES_IN_FLIGHT; ++i) {
			vk::DebugUtilsObjectNameInfoEXT descNameInfo(
			    vk::ObjectType::eDescriptorSet,
			    (uint64_t)VkDescriptorSet(descriptorSet.sets[i]),
			    name.begin());
			CHECK_VK_ERROR(renderer->ctx.dev.setDebugUtilsObjectNameEXT(
			    descNameInfo, renderer->ctx.dldi));
			vk::DebugUtilsObjectNameInfoEXT descLayoutNameInfo(
			    vk::ObjectType::eDescriptorSetLayout,
			    (uint64_t)VkDescriptorSetLayout(*descriptorSet.layout),
			    name.begin());
			CHECK_VK_ERROR(renderer->ctx.dev.setDebugUtilsObjectNameEXT(
			    descLayoutNameInfo, renderer->ctx.dldi));
		}
	}
#endif
}

void DescriptorSetNode::update(RenderGraph::Graph *graph, Renderer *renderer)
{
	auto &descriptorSet = renderer->descriptorSets[idx];

	init(graph, renderer);
	create(renderer);
	descriptorSet.update(renderer->ctx);
}

void DescriptorSetNode::bind(vk::CommandBuffer cmd,
                             Graph *           graph,
                             Renderer *        renderer,
                             Pipeline *        pipeline,
                             uint32_t          setIdx)
{
	// TODO if this descriptorSetNode binds more textures than possible, we have
	// to iterate through them and bind them individually
	cmd.bindDescriptorSets(
	    pipeline->bindPoint,
	    pipeline->pipelineLayout,
	    setIdx,
	    renderer->descriptorSets[idx].sets[renderer->currentSwapchainImage % renderer->MAX_FRAMES_IN_FLIGHT],
	    {});
}

uint32_t max_mip_levels(uint32_t width, uint32_t height, uint32_t depth)
{
	return ceil(std::log2(std::max(std::max(width, height), depth)));
}

void ImageNode::create(Graph *   graph,
                       Renderer *renderer,
                       bool      setLayout)
{
	if (name == "swapchain") {
		format = renderer->ctx.swapchain.getFormat().format;
		usage  = (VkFlags)renderer->ctx.swapchain.usage;
		inherit_swapchain_resolution = SWAPCHAIN;
		per_swapchain_image          = true;
	}
	//TODO allow recreating image
	if (!idx.empty() ||
	    (width == 0 && !inherit_swapchain_resolution)) {
		printf("Info: ImageNode %s has a size of 0, skipping\n", name.begin());
		return;
	}
	if (!usage) {
		printf("Info: ImageNode %s is not used, skipping\n", name.begin());
		return;
	}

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
	case NONE:
		break;
	}

	vk::ImageAspectFlagBits imageAspect = vk::ImageAspectFlagBits::eColor;
	bool depthImage = false;
	if (format == vk::Format::eD32Sfloat) {
		imageAspect = vk::ImageAspectFlagBits::eDepth;
		depthImage = true;
	}

	// Adjust mip range
	if (levels != 1u) {
		levels = std::min(std::max(1u, levels),
		                  max_mip_levels(width, height, depth));
	}

	if (per_swapchain_image) {
		if (name != "swapchain") {
			fprintf(stderr, "Error: per_swapchain_image is deprecated\n");
			assert(false);
			return;
		} else {
			//only creates debug handles
			createImagePerSwapchain(graph, renderer);
		}
	}

	if (idx.empty()) {
		for (int i = 0; i < renderer->MAX_FRAMES_IN_FLIGHT; ++i) {
			for (int j = 0; j < array_size; ++j) {
				idx.add(graph->imageStore.size() + j);
			}
		}
		for (int j = 0; j < array_size; ++j) {
			graph->imageStore.add(Image());
		}
	}

	for (int i = 0; i < array_size; ++i) {
		createArrayElement(graph,
		                   renderer,
		                   width,
		                   height,
		                   depth,
		                   i,
		                   imageAspect,
		                   setLayout,
		                   depthImage);
	}
}

void ImageNode::createArrayElement(Graph *                 graph,
                                   Renderer *              renderer,
                                   uint32_t                width,
                                   uint32_t                height,
                                   uint32_t                depth,
                                   uint32_t                i,
                                   vk::ImageAspectFlagBits imageAspect,
                                   bool                    setLayout,
                                   bool                    depthImage)
{
	graph->imageStore[idx[i]] = Image(renderer->ctx.vma_allocator,
	                                  renderer->ctx.dev,
	                                  width,
	                                  height,
	                                  depth,
	                                  levels,
	                                  layers,
	                                  vk::Format(format),
	                                  vk::ImageUsageFlags(usage),
	                                  imageAspect);

#ifdef DEBUG
		String objName = name;
		if (array_size > 1) {
			objName = String().format("%s[%i]", name.begin(), i);
		}
		vk::DebugUtilsObjectNameInfoEXT objectNameInfo(
		    vk::ObjectType::eImage,
		    (uint64_t)VkImage(graph->imageStore[idx[i]].image),
		    objName.begin());
	    CHECK_VK_ERROR(renderer->ctx.dev.setDebugUtilsObjectNameEXT(
	        objectNameInfo, renderer->ctx.dldi));
#endif

	    if (setLayout) {
			OneShotCommandBuffer cmd{renderer->ctx.dev,
			                         renderer->ctx.commandPool,
			                         renderer->ctx.graphicsQueue};

			vk::ImageLayout newLayout = vk::ImageLayout::eGeneral;
			if (!(usage & VK_IMAGE_USAGE_SAMPLED_BIT) &&
			    (usage & VK_IMAGE_USAGE_STORAGE_BIT)) {
				newLayout = vk::ImageLayout::eGeneral;
			}

			if (initialLayout != vk::ImageLayout::eUndefined)
				newLayout = initialLayout;

			if (depthImage) {
				graph->imageStore[idx[i]].setDepthLayout(
				    cmd.cmd, vk::ImageLayout::eGeneral);
			} else {
				graph->imageStore[idx[i]].setLayout(cmd.cmd, newLayout);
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

	if (idx.empty()) {
		for (int i = 0; i < renderer->MAX_FRAMES_IN_FLIGHT; ++i) {
			for (int j = 0; j < array_size; ++j) {
				if (name != "swapchain") {
					idx.add(graph->imageStore.size());
					graph->imageStore.add(Image());
				}
			}
		}
	}
	
	for (int i = 0; i < renderer->MAX_FRAMES_IN_FLIGHT; ++i) {
		for (int j = 0; j < array_size; ++j) {
			uint64_t dbgImageHandle;
			if (name == "swapchain") {
				format = renderer->ctx.swapchain.getFormat().format;
				dbgImageHandle =
				    (uint64_t)VkImage(renderer->ctx.swapchain.images[i]);
			} else {
				uint32_t imageIdx = idx[i * array_size + j];
				//TODO switch this to createArrayElement as well
				graph->imageStore[imageIdx] =
				    Image(
				        renderer->ctx.vma_allocator,
				        renderer->ctx.dev,
				        width,
				        height,
				        depth,
				        layers,
				        std::min(levels, max_mip_levels(width, height, depth)),
				        vk::Format(format),
				        vk::ImageUsageFlags(usage),
				        imageAspect);

#ifdef DEBUG
				vk::DebugUtilsObjectNameInfoEXT objectNameInfo(
				    vk::ObjectType::eImage,
				    (uint64_t)VkImage(graph->imageStore[imageIdx].image),
				    name.begin());
				CHECK_VK_ERROR(renderer->ctx.dev.setDebugUtilsObjectNameEXT(
				    objectNameInfo, renderer->ctx.dldi));
#endif
				vk::ImageLayout newLayout =
				    vk::ImageLayout::eGeneral;
				if (!(usage & VK_IMAGE_USAGE_SAMPLED_BIT) &&
				    (usage & VK_IMAGE_USAGE_STORAGE_BIT)) {
					newLayout = vk::ImageLayout::eGeneral;
				}

				if (initialLayout != vk::ImageLayout::eUndefined)
					newLayout = initialLayout;

				if (depthImage) {
					graph->imageStore[imageIdx].setDepthLayout(
					    cmd.cmd,
					    vk::ImageLayout::eGeneral);
				} else {
					graph->imageStore[imageIdx].setLayout(cmd.cmd, newLayout);
				}
			}
		}
	}
}

Image &ImageNode::getImage(uint32_t array_idx)
{
	return graph->imageStore[idx[renderer->currentSwapchainImage % idx.size()]];
}

const Image &ImageNode::getImage(uint32_t array_idx) const
{
	return graph->imageStore[idx[renderer->currentSwapchainImage % idx.size()]];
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

	if (indexBufferIdx < ~0u) {
		auto &indexBufferNode = graph->bufferNodes[indexBufferIdx];
		if (indexBufferNode.size > 0 && indexBufferNode.buffers.empty())
			indexBufferNode.create(graph, renderer);
	}
	
}

void AssetNode::bindAttributes(Graph *           graph,
                               Renderer *        renderer,
                               vk::CommandBuffer cmd)
{
	Array<vk::Buffer>     buffers;
	Array<vk::DeviceSize> offsets;
	for (auto &attribIdx : vertexAttributes) {
		auto &attrib = graph->vertexAttributeNodes.sub(attribIdx);
		auto &bufferNode = graph->bufferNodes[attrib.bufferIdx];
		if (!bufferNode.getBuffer().ref.size) continue;

		buffers.add(bufferNode.getBuffer().ref.vkbuffer);
		offsets.add(0);
	}

	if (!buffers.empty()) {
		cmd.bindVertexBuffers(0,
		                      buffers.size(),
		                      buffers.begin(),
		                      offsets.begin());
		if (indexBufferIdx < ~0u) {
			auto &idxBuffer =
			    graph->bufferNodes[indexBufferIdx].getBuffer().ref;
			cmd.bindIndexBuffer(idxBuffer.vkbuffer, 0, indexType);
		}
		
	}
}

size_t BufferNode::total_size = 0;

float human_readable_bytes(size_t size)
{
	float ret = size;
	while (ret > 1024.f) {
		ret /= 1024;
	}
	return ret;
}

const char* human_readable_byte_unit(size_t size)
{
	int unit = int(log10(size)) / 3;
	switch(unit) {
	case 0: return "B";
	case 1: return "KB";
	case 2: return "MB";
	case 3: return "GB";
	default: assert(false);
	}
}

void BufferNode::createBufferPerSwapchainImage(Renderer *renderer)
{
	if (!usage || !buffers.empty()) return;

	size_t total_size_  = size * renderer->MAX_FRAMES_IN_FLIGHT;
	total_size += total_size_;
	printf("Allocating %i Buffers \"%s\" with size %.2f %s; TOTAL SIZE: %.2f %s\n",
	       renderer->MAX_FRAMES_IN_FLIGHT,
	       name.begin(),
	       human_readable_bytes(total_size_),
		   human_readable_byte_unit(total_size_),
	       human_readable_bytes(total_size),
		   human_readable_byte_unit(total_size));
	for (size_t i = 0; i < renderer->MAX_FRAMES_IN_FLIGHT; ++i) {
		VkFlags memoryProperties = GPUVisible::flags;
		if (usage & VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT || host_visible)
			memoryProperties = HostVisible::flags;
		if (cuda_visible) {
			buffers.add(Buffer(
			    CudaAccessibleBufferAllocation{&renderer->ctx.cuda_accessible_allocator},
			    size,
			    vk::BufferUsageFlags(usage),
			    memoryProperties,
			    true));
		} else {
			buffers.add(Buffer(VmaBufferAllocation{renderer->ctx.vma_allocator},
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
		CHECK_VK_ERROR(renderer->ctx.dev.setDebugUtilsObjectNameEXT(
		    objectNameInfo, renderer->ctx.dldi));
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

	total_size += size;

	printf("Allocating Buffer \"%s\" with size %.2f %s; TOTAL SIZE: %.2f %s\n",
	       name.begin(),
	       human_readable_bytes(size),
		   human_readable_byte_unit(size),
	       human_readable_bytes(total_size),
		   human_readable_byte_unit(total_size));
	VkFlags memoryProperties = GPUVisible::flags;
	if (host_visible)
		memoryProperties = HostVisible::flags;
	if (cuda_visible) {
		buffers.add(
		    Buffer(CudaAccessibleBufferAllocation{&renderer->ctx.cuda_accessible_allocator},
		           size,
		           vk::BufferUsageFlags(usage),
		           memoryProperties,
		           true));
	} else {
		buffers.add(Buffer(VmaBufferAllocation{renderer->ctx.vma_allocator},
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
	CHECK_VK_ERROR(renderer->ctx.dev.setDebugUtilsObjectNameEXT(
	    objectNameInfo, renderer->ctx.dldi));
#endif

	for (size_t i = 0; i < renderer->MAX_FRAMES_IN_FLIGHT; ++i) {
		bufferRefs.add(buffers.last().ref);
	}
}

void BufferNode::recreate(Graph &graph, Renderer &renderer)
{
	buffers.clear();
	bufferRefs.clear();
	total_size -= size;
	create(&graph, &renderer);
	// TODO descriptorset is not updated. This crashes

	uint32_t this_idx = graph.bufferNodeMap[name];

	for (auto &descNode : graph.descriptorSetNodes) {
		bool is_using_buffer = false;
		for (const auto &desc : descNode.descriptors) {
			if (desc.idx == this_idx) {
				is_using_buffer = true;
				break;
			}
		}
		if (is_using_buffer) {
			// auto &descSet = renderer.descriptorSets[descNode.idx];
			descNode.update(&graph, &renderer);
			// descSet.reset();
			// descSet.init(renderer.ctx);
		}
	}

	for (const auto &usage : graph.bufferUsages[this_idx]) {
		for (uint32_t i = 0; i < Renderer::MAX_FRAMES_IN_FLIGHT; ++i) {
			renderer.passes[graph.renderPassNodes[usage.renderPassNodeIdx].idx]
			    .commandBuffers[i]
			    .reset();
		}
	}
}

Buffer &BufferNode::getBuffer(uint32_t i)
{
	if (i == ~0u) i = renderer->currentSwapchainImage;
	return buffers[i % buffers.size()];
}

void ShaderNode::init(Renderer *renderer)
{
	if (byteCodeFileName.empty()) return;

	printf("Init Shader Module: %s\n", name.begin());

	if (idx < ~0u) {
		renderer->shaderModules[idx] = ShaderModule(renderer->ctx.dev);
	} else {
		idx = renderer->shaderModules.size();
		renderer->shaderModules.add(ShaderModule(renderer->ctx.dev));
	}
	
	auto &module = renderer->shaderModules[idx];
	module.create(readShader(byteCodeFileName.begin()));
}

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
					size_t size{0};
					if (format == vk::Format::eR8G8B8A8Unorm) {
						size = sizeof(uint32_t);
					} else if (format == vk::Format::eR32G32B32Sfloat) {
						size = sizeof(float) * 3;
					} else if (format == vk::Format::eR32G32B32A32Sfloat) {
						size = sizeof(float) * 4;
					} else if (format == vk::Format::eR32G32Sfloat) {
						size = sizeof(float) * 2;
					} else if (format == vk::Format::eR16G16Sfloat) {
						size = sizeof(uint16_t) * 2;
					}
					pipeline.addVertexAttribute(binding, format, stride);
					stride += size;
				}
				pipeline.addVertexBinding(stride);
			}
		}
	}

	pipeline.inputAssembly.setTopology(topology);
	pipeline.rasterizer.setPolygonMode(polygonMode);
	pipeline.rasterizer.setLineWidth(lineWidth);
	pipeline.rasterizer.setCullMode(cullMode);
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
	if (!renderer->ctx.supportedDeviceExtensions.contains("VK_NV_ray_tracing")) {
		fprintf(stderr, "ERROR: This device does not support the Raytracing extension\n");
		assert(false);
		exit(EXIT_FAILURE);
		return false;
	}
		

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
			pipeline.colorBlendAttachments.add({});
			auto format =
			    (VkFormat)renderPass.attachments[attachmentRef.attachment]
			        .format;
			bool blending = bool(
			    !renderer->ctx.formatProperties.contains(format) ||
			    (renderer->ctx.formatProperties[format].optimalTilingFeatures &
			     vk::FormatFeatureFlagBits::eColorAttachmentBlend));
			pipeline.colorBlendAttachments.last()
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

		p->shaders.add({module.module,
		                shaderInfo.stage,
		                shaderInfo.entry.begin(),
		                shaderInfo.specializationInfo,
		                shaderInfo.specializationMap});
	}

	for (auto pc : pushConstants)
		p->addPushConstant(pc.size, pc.shaderStages);
}

void PipelineNode::create(Graph *graph, Renderer *renderer)
{
	if (renderPassIdx == ~0u || type == PipelineType::None) {
		return;
	}
								
	printf("Init Pipeline: %s\n", name.begin());
	init(graph, renderer);
	auto &pass = renderer->passes[renderPassIdx];
	Array<vk::DescriptorSetLayout> descriptorSetLayouts;
	for (auto descriptorSetIdx : descriptorSets) {
		auto &descriptorSetNode = graph->descriptorSetNodes[descriptorSetIdx];
		auto &descriptorSet = renderer->descriptorSets[descriptorSetNode.idx];
		if (descriptorSet.layout)
			descriptorSetLayouts.add(*descriptorSet.layout);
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
			// size_t handleSize =
			//     std::ceil(
			//         float(raytracingProperties.shaderGroupHandleSize) /
			//         float(raytracingProperties.shaderGroupBaseAlignment)) *
			//     raytracingProperties.shaderGroupBaseAlignment;
			size_t handleSize = raytracingProperties.shaderGroupHandleSize;

			shaderBindingTable = Buffer(
			    VmaBufferAllocation{renderer->ctx.vma_allocator},
			    shaders.size() * handleSize,
			    vk::BufferUsageFlagBits::eRayTracingNV,
			    HostVisible::flags);

			BufferMapper mapper(shaderBindingTable);
			CHECK_VK_ERROR(renderer->ctx.dev.getRayTracingShaderGroupHandlesNV(
			    pipeline->pipeline,
			    0,
			    shaders.size(),
			    shaderBindingTable.ref.size,
			    mapper.data,
			    renderer->ctx.dldi));

			for (uint32_t i = 0; i < shaders.size(); ++i) {
				if (vk::ShaderStageFlags(shaders[i].stage) &
				    vk::ShaderStageFlagBits::eClosestHitNV) {
					hitShaderOffset = i * handleSize;
				}
				if (vk::ShaderStageFlags(shaders[i].stage) &
				    vk::ShaderStageFlagBits::eAnyHitNV) {
					hitShaderOffset = i * handleSize;
				}
				if (vk::ShaderStageFlags(shaders[i].stage) &
				    vk::ShaderStageFlagBits::eMissNV) {
					missShaderOffset = i * handleSize;
				}
				if (vk::ShaderStageFlags(shaders[i].stage) &
				    vk::ShaderStageFlagBits::eRaygenNV) {
					raygenShaderOffset = i * handleSize;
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
	CHECK_VK_ERROR(renderer->ctx.dev.setDebugUtilsObjectNameEXT(
	    pipeNameInfo, renderer->ctx.dldi));
	vk::DebugUtilsObjectNameInfoEXT layoutNameInfo(
	    vk::ObjectType::ePipelineLayout,
	    (uint64_t)VkPipelineLayout(pipeline->pipelineLayout),
	    name.begin());
	CHECK_VK_ERROR(renderer->ctx.dev.setDebugUtilsObjectNameEXT(
	    layoutNameInfo, renderer->ctx.dldi));
#endif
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
                                      vk::CommandBuffer  cmd)
{
	auto *pipeline = getPipeline(renderer);
	for (size_t j = 0; j < descriptorSets.size(); ++j) {
		graph->descriptorSetNodes[descriptorSets[j]].bind(
		    cmd, graph, renderer, pipeline, j);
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
		width  = renderer->ctx.swapchain.width;
		height = renderer->ctx.swapchain.height;
	}

	bool isGraphicsPass = false;
	for (auto &pipelineIdx : pipelines) {
		auto &pipelineNode = graph->pipelineNodes[pipelineIdx];
		if (pipelineNode.type == PipelineType::Graphics)
			isGraphicsPass = true;
	}
	if (idx == ~0u) {
		idx = renderer->addPass(name.begin(), isGraphicsPass);
	} else {
		renderer->passes[idx] =
		    RenderPass(name.begin(), isGraphicsPass, renderer);
	}

	auto &pass = renderer->passes[idx];
	pass.enabled = enabled;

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
		renderer->passes[idx].addOutput(
		    vk::Format(outputImageNode.format),
		    outputIdx == 0 ? vk::ImageLayout::ePresentSrcKHR
		                   : layout);  // idx 0 is swapchain image
	}

	uint32_t layers = ~0u;
	Array<vk::ImageView> views;
	// uint32_t maxFrames = renderer->MAX_FRAMES_IN_FLIGHT;
	uint32_t maxFrames = 1;
	if (!outputs.empty() && graph->imageNodes[outputs[0]].name == "swapchain") {
		maxFrames = renderer->ctx.swapchain.images.size();
		pass.isSwapchainPass = true;
	}
	
	for (int i = 0; i < maxFrames; ++i) {
		for (size_t j = 0; j < outputs.size(); ++j) {
			auto &outputImageNode = graph->imageNodes[outputs[j]];
			if (layers == ~0u) {
				layers = outputImageNode.layers;
			} else if (layers != outputImageNode.layers) {
				fprintf(stderr,
				        "ERROR: All output images must agree on the number of "
				        "layers (%s differs from the previous ones)\n",
				        outputImageNode.name.begin());
				assert(false);
				exit(EXIT_FAILURE);
			}
			if (outputImageNode.name == "swapchain") {
				views.add(renderer->ctx.swapchain.views[i].get());
			} else {
				uniqueViews.add(
				    graph->imageStore[outputImageNode.idx[i]].createUniqueView(
				        {.mipRangeStart   = outputMipLevels[j],
				         .mipRangeEnd     = outputMipLevels[j] + outputImageNode.levels,
				         .layerRangeStart = 0,
				         .layerRangeEnd   = layers}));
				views.add(uniqueViews.last().get());
			}
		}
	}

	Array<vk::ImageView> depthImages;
	if (depthImageIdx < ~0u) {
		vk::ImageLayout layout =
		    vk::ImageLayout::eDepthStencilAttachmentOptimal;
		auto &depthImageNode = graph->imageNodes[depthImageIdx];
		if (depthImageNode.initialLayout != vk::ImageLayout::eUndefined) {
			layout = depthImageNode.initialLayout;
		} else {
			layout = graph->imageStore[depthImageNode.idx[0]].layout;
		}
		auto &imageNode = graph->imageNodes[depthImageIdx];
		if (layers == ~0u) {
			layers = imageNode.layers;
		} else if (layers != imageNode.layers) {
			fprintf(stderr,
			        "ERROR: All output images must agree on the number of "
			        "layers (%s differs from the previous ones)\n",
			        imageNode.name.begin());
			assert(false);
			exit(EXIT_FAILURE);
		}
		for (uint32_t idx : imageNode.idx) {
			uniqueViews.add(
			    graph->imageStore[idx].createUniqueView(ImageViewDesc()));
			depthImages.add(uniqueViews.last().get());
		}
		pass.setDepthAttachment(layout);
	} 

	if (layers == ~0u)
		layers = 1;

	pass.layers = layers;
	pass.init(renderer->ctx, width, height, views, depthImages);

#ifdef DEBUG
	if (isGraphicsPass) {
		vk::DebugUtilsObjectNameInfoEXT rpNameInfo(
		    vk::ObjectType::eRenderPass,
		    (uint64_t)VkRenderPass(*renderer->passes[idx].renderPass),
		    name.begin());
		CHECK_VK_ERROR(renderer->ctx.dev.setDebugUtilsObjectNameEXT(
		    rpNameInfo, renderer->ctx.dldi));
	}
	for (int i = 0; i < renderer->MAX_FRAMES_IN_FLIGHT; ++i) {
		vk::DebugUtilsObjectNameInfoEXT cmdNameInfo(
		    vk::ObjectType::eCommandBuffer,
		    (uint64_t)VkCommandBuffer(
		        renderer->passes[idx].commandBuffers[i].cmd),
		    name.begin());
		CHECK_VK_ERROR(renderer->ctx.dev.setDebugUtilsObjectNameEXT(
		    cmdNameInfo, renderer->ctx.dldi));
	}
#endif
}

void RenderPassNode::addOutput(Graph &  graph,
                               uint32_t imageNodeIdx,
                               uint32_t mipLevel)
{
	auto &imageNode = graph.imageNodes[imageNodeIdx];
	imageNode.usage |= VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT;
	imageNode.inherit_swapchain_resolution = ImageNode::RENDERPASS;

	// Assume that at least level 0 needs to always be set as a
	// renderPass output and only inherit resolution from that pass.
	if (mipLevel == 0)
		//TODO this is kinda ugly ... but "idx" refers to the actual
		//RenderPass stored on the Renderer, not this object. And the
		//actual RenderPass is not yet created, even though the idx will
		//most likely eventually be the same. Maybe we should give in and
		//start to assume a 1 to 1 mapping everywhere.
		imageNode.renderPassIdx = graph.renderPassNodeMap[name];
	outputs.add(imageNodeIdx);
	outputMipLevels.add(mipLevel);
}

void RenderPassNode::enable(Graph &graph, Renderer &renderer, bool enable)
{
	enabled = enable;
	renderer.passes[idx].enabled = enable;
}

void RenderPassNode::preTransitions(Graph *graph, Renderer *renderer)
{
	auto              &pass = renderer->passes[idx];
	vk::CommandBuffer &cmd  = pass.getCommandBuffer().cmd;

	for (const auto &transitionInfo : pre_transitions) {
		auto &imageNode = graph->imageNodes[transitionInfo.imageIdx];
		auto &      transition = transitionInfo.transition;
		for (int j = 0; j < imageNode.array_size; ++j) {
			if (imageNode.format != vk::Format::eD32Sfloat) {
				if (transitionInfo.imageIdx == 0) {
					//TODO fix transitions for swapchain images as well
					// Image::setLayout(
					//     cmd, renderer->ctx.swapchain.images[i], transition);
				} else {
					auto &image = imageNode.getImage(j);
					image.setLayout(cmd, transition);
				}
			} else {
				//TODO fix transitions for depth images as well
				auto &image = imageNode.getImage(j);
				image.setDepthLayout(cmd, transition.newLayout);
			}
		}
	}
}

void RenderPassNode::postTransitions(Graph *   graph,
                                     Renderer *renderer)
{
	auto &             pass = renderer->passes[idx];
	vk::CommandBuffer &cmd  = pass.getCommandBuffer().cmd;

	for (const auto &transitionInfo : post_transitions) {
		auto &imageNode = graph->imageNodes[transitionInfo.imageIdx];
		for (int j = 0; j < imageNode.array_size; ++j) {
			auto &transition = transitionInfo.transition;
			if (imageNode.format != vk::Format::eD32Sfloat) {
				if (transitionInfo.imageIdx == 0) {
					//TODO fix transitions for swapchain images as well
					// Image::setLayout(
					//     cmd, renderer->ctx.swapchain.images[i], transition);
				} else {
					auto &image = imageNode.getImage(j);
					image.setLayout(cmd, transition);
				}
			} else {
				auto &image = imageNode.getImage(j);
				image.setDepthLayout(cmd, transition.newLayout);
			}
		}
	}
}


VertexAttributeNode& Graph::getVertexAttributeNode(const String &name)
{
	if (!vertexAttributeNodes.contains(name)) {
		printf("ERROR: No VertexAttributeNode named %s found\n", name.begin());
		assert(false);
		exit(EXIT_FAILURE);
	}
	return vertexAttributeNodes.get(name);
}

AssetNode& Graph::getAssetNode(const String &name)
{
	if (!assetNodeMap.contains(name)) {
		printf("ERROR: No AssetNode named %s found\n", name.begin());
		assert(false);
		exit(EXIT_FAILURE);
	}
	return assetNodes[assetNodeMap[name]];
}

RenderPassNode& Graph::getRenderPassNode(const String &name)
{
	if (!renderPassNodeMap.contains(name)) {
		printf("ERROR: No RenderPassNode named %s found\n", name.begin());
		assert(false);
		exit(EXIT_FAILURE);
	}
	return renderPassNodes[renderPassNodeMap[name]];
}

BufferNode& Graph::getBufferNode(const String &name)
{
	if (!bufferNodeMap.contains(name)) {
		printf("ERROR: No BufferNode named %s found\n", name.begin());
		assert(false);
		exit(EXIT_FAILURE);
	}
	return bufferNodes[bufferNodeMap[name]];
}

ShaderNode& Graph::getShaderNode(const String &name)
{
	if (!shaderNodeMap.contains(name)) {
		printf("ERROR: No ShaderNode named %s found\n", name.begin());
		assert(false);
		exit(EXIT_FAILURE);
	}
	return shaderNodes[shaderNodeMap[name]];
}

ImageNode& Graph::getImageNode(const String &name)
{
	if (!imageNodeMap.contains(name)) {
		printf("ERROR: No ImageNode named %s found\n", name.begin());
		assert(false);
		exit(EXIT_FAILURE);
	}
	return imageNodes[imageNodeMap[name]];
}

PipelineNode &Graph::getPipelineNode(const String &name)
{
	if (!pipelineNodeMap.contains(name)) {
		printf("ERROR: No PipelineNode named %s found\n", name.begin());
		assert(false);
		exit(EXIT_FAILURE);
	}
	return pipelineNodes[pipelineNodeMap[name]];
}

DescriptorSetNode& Graph::getDescriptorSetNode(const String &name)
{
	if (!descriptorSetNodeMap.contains(name)) {
		printf("ERROR: No DescriptorSetNode named %s found\n", name.begin());
		assert(false);
		exit(EXIT_FAILURE);
	}
	return descriptorSetNodes[descriptorSetNodeMap[name]];
}

AccelerationStructureNode& Graph::getAccelerationStructureNode(const String &name)
{
	if (!accelerationStructureNodeMap.contains(name)) {
		printf("ERROR: No AccelerationStructureNode named %s found\n", name.begin());
		assert(false);
		exit(EXIT_FAILURE);
	}
	return accelerationStructureNodes[accelerationStructureNodeMap[name]];
}

Graph::Graph(cfg::Parser parser) : parser(parser)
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

	for (uint32_t rpIdx = 0; rpIdx < graph.renderPassNodes.size(); ++rpIdx) {
		const auto &rpNode = graph.renderPassNodes[rpIdx];
		for (uint32_t pIdx : rpNode.pipelines) {
			const auto &pNode = graph.pipelineNodes[pIdx];
			for (uint32_t dIdx : pNode.descriptorSets) {
				const auto &dNode = graph.descriptorSetNodes[dIdx];
				for (const auto &desc : dNode.descriptors) {
					switch (desc.type) {
					case vk::DescriptorType::eStorageBuffer:
					case vk::DescriptorType::eUniformBuffer: {
						graph.bufferUsages[desc.idx].add(
						    {.renderPassNodeIdx    = rpIdx,
						     .pipelineNodeIdx      = pIdx,
						     .descriptorSetNodeIdx = dIdx,
						     .usage                = desc.type});
						break;
					}
					default: break;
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

		if (rp.depthImageIdx != ~0u) {
			auto &imageNode = graph.imageNodes[rp.depthImageIdx];
			graph.imageUsages[rp.depthImageIdx].add(
			    {idx, ~0u, vk::ImageLayout::eDepthStencilAttachmentOptimal});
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
						          vk::ImageLayout::eGeneral});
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
	if (!lastPass.pipelines.empty() && lastPass.name == "imgui/imgui") {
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
				          vk::ImageLayout::eGeneral});
			}
		}
	}

	for (uint32_t i = 0; i < graph.imageUsages.size(); ++i) {
		for (uint32_t j = 0; j < graph.imageUsages[i].size(); ++j) {
			auto       currentUsage = graph.imageUsages[i][j];
			ImageUsage lastUsage = {~0u, ~0u};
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
						// fprintf(stderr,
						//     "cannot have layout trainsitions between two "
						//     "graphics passes as of now\n");
						// assert(false);
						// exit(EXIT_FAILURE);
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
	Queue<uint32_t> renderPassQueue;

	//find output node and map images of renderpass outputs to the
	//renderpasses in which they're written to

	auto entryIdx = renderPassNodeMap[entry];

	uint32_t ret = queues.size();
	queues.add(RenderQueueElement());
	auto &e = queues.last();

	renderPassQueue.push(entryIdx);

	Array<uint32_t> renderQueue;
	//fill remaining queue recursively
	while (!renderPassQueue.empty()) {
		auto idx = renderPassQueue.pop();
		renderQueue.add(idx);
		for (uint32_t depIdx : renderPassNodes[idx].dependencies) {
			renderPassQueue.push(depIdx);
		}
	}

	hashset<uint32_t> added;
	for (uint32_t j = 0; j < renderQueue.size(); ++j) {
		uint32_t idx = renderQueue[renderQueue.size() - j - 1];
		if (added.contains(idx)) continue;
		added.insert(idx);
		e.queue.add(idx);
	}
	create_layout_transitions(*this, e);

	return ret;
}

void Graph::configureRenderer(Renderer *renderer)
{
	auto & swpExtent = renderer->ctx.swapchain.details.capabilities.currentExtent;
	for (auto &node : bufferNodes) { node.create(this, renderer); }
	for (auto &node : imageNodes) { node.create(this, renderer); }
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

	cache_buffer_usages(*this);
}
