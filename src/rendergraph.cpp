#include <fstream>
#include "rendergraph.h"

using namespace RenderGraph;

void RenderGraph::uploadTexture(Renderer *renderer, Texture &tx, Image &img)
{
	auto device    = *renderer->ctx.dev;
	auto allocator = renderer->ctx.vma_allocator;

	StagingBuffer stagingBuffer(VmaVulkanAllocator{allocator}, tx.size());

	{
		BufferMapper mapper(device, stagingBuffer);
		std::memcpy(mapper.data, tx.data(), stagingBuffer.info.size);
	}

	OneShotCommandBuffer cmd{*renderer->ctx.dev,
	                         *renderer->ctx.commandPool,
	                         renderer->ctx.graphicsQueue};
	auto transition = defaultTransition();
	transition.newLayout = vk::ImageLayout::eTransferDstOptimal;
	img.setLayout(cmd.cmd, transition);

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

	cmd.cmd.copyBufferToImage(stagingBuffer.ref.vkbuffer,
	                          img.image,
	                          vk::ImageLayout::eTransferDstOptimal,
	                          copyRegions.size(),
	                          copyRegions.data());

	transition.newLayout = vk::ImageLayout::eShaderReadOnlyOptimal;
	img.setLayout(cmd.cmd, transition);
}

uint32_t RenderGraph::get_node_idx(const hashmap<std::string, uint32_t> &map,
                                   const char *     map_name,
                                   std::string_view key,
                                   std::string      error_message)
{
	std::string k(key);
	if (!map.contains(k)) {
		std::string msg = fmt::format(
		    error_message + "No {} Node named \"{}\" found", map_name, k);
		throw std::runtime_error(msg);
	}
	return map[k];
}

void AccelerationStructureNode::createBottomLevel(Graph *   graph,
                                                  Renderer *renderer)
{
	auto &assetNode = graph->assetNodes[asset];

	//hardcode first vertex attribute of asset for position for now
	//TODO find nicer way to map vertex position buffer
	auto &vertexAttributeNode =
	    graph->vertexAttributeNodes[assetNode.vertexAttributes[0]];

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
		    .setIndexOffset(assetNode.objects.meshData.perObject.firstIndex[i] *
		                    sizeof(uint32_t))
		    .setIndexCount(assetNode.objects.meshData.perObject.triangleCnt[i] *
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

	for (uint32_t i = 0; i < renderer->ctx.swapchain.images.size(); ++i) {
		topLevelRefs.push_back(topLevel.structure);
	}
}

void AccelerationStructureNode::buildAccelerationStructure(
    vk::CommandBuffer cmd, Graph *graph, Renderer *renderer, bool update, bool tl_only)
{
	if (!renderer->ctx.deviceExtensions.contains("VK_NV_ray_tracing")) return;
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
	if (!renderer->ctx.deviceExtensions.contains("VK_NV_ray_tracing")) return;
	createBottomLevel(graph, renderer);
	createTopLevel(graph, renderer);
	
	auto &instanceDataBuffer = graph->bufferNodes[instanceDataIdx];
	if (instanceDataBuffer.buffers.empty()) {
		instanceDataBuffer.size = sizeof(VkGeometryInstanceNV) * bottomLevels.size();
		instanceDataBuffer.create(renderer);
	}

	size_t totalScratchBufferSize = topLevel.getScratchMemorySize();
	auto &assetNode = graph->assetNodes[asset];
	auto & transformBuffer =
	    graph->bufferNodes[assetNode.transformationBufferIdx].buffers[0];
	StagingBuffer stagingBuffer(VmaVulkanAllocator{renderer->ctx.vma_allocator},
	                            instanceDataBuffer.buffers[0].ref.size);
	{
		BufferMapper mapper(*renderer->ctx.dev, stagingBuffer);
		auto *       instanceData = (VkGeometryInstanceNV *)mapper.data;

		BufferMapper mapper2(*renderer->ctx.dev, transformBuffer);
		auto *       transformData = (glm::mat4 *)mapper2.data;

		for (uint32_t i = 0; i < bottomLevels.size(); ++i) {
			totalScratchBufferSize = std::max(
			    totalScratchBufferSize, bottomLevels[i].getScratchMemorySize());

			uint64_t accelHandle{0};
			renderer->ctx.dev->getAccelerationStructureHandleNV(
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
			instanceData[i].instanceId = i;
			instanceData[i].mask       = 0xff;
			instanceData[i].hitGroupId = 0;
			instanceData[i].flags =
			    VK_GEOMETRY_INSTANCE_TRIANGLE_CULL_DISABLE_BIT_NV;
			instanceData[i].accelerationStructureHandle = accelHandle;
		}
	}
	scratchBuffer = Buffer(VmaVulkanAllocator{renderer->ctx.vma_allocator},
	                       totalScratchBufferSize,
	                       vk::BufferUsageFlagBits::eRayTracingNV,
	                       GPUVisible::flags);
	{
		OneShotCommandBuffer cmd{*renderer->ctx.dev,
		                         *renderer->ctx.commandPool,
		                         renderer->ctx.graphicsQueue};

		renderer->ctx.copyBuffer(
		    cmd.cmd, stagingBuffer.ref, instanceDataBuffer.buffers[0].ref);

		buildAccelerationStructure(cmd.cmd, graph, renderer, false);
	}
}

void DescriptorSetNode::init(Graph *graph, Renderer *renderer)
{
	//TODO fragile design, if we initialize manually, bindings may or
	//may not succeed to be set since we don't know whether their data
	//is yet initialized. So binds a added twice potentially
	if (idx == ~0u) {
		idx = renderer->descriptorSets.size();
		renderer->descriptorSets.emplace_back(renderer->ctx);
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
				    bufferNode.name.c_str(),
				    name.c_str());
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
				    bufferNode.name.c_str(),
				    name.c_str());
			}
			else {
				descriptorSet.addStorageBufferBinding(
					renderer->ctx, bufferNode.bufferRefs, desc.shaderStages);
			}
			break;
		}
		case vk::DescriptorType::eStorageImage: {
			auto &imageNode = graph->imageNodes[desc.idx];
			if (imageNode.views.empty()) {
				printf(
				    "WARNING: ImageNode \"%s\"'s images are not "
				    "initialized\n\tFailed trying to add it to DescriptorSet "
				    "\"%s\"\n",
				    imageNode.name.c_str(),
				    name.c_str());
			} else {
				descriptorSet.addStorageImageBinding(
				    renderer->ctx, imageNode.views, desc.shaderStages);
			}
			break;
		}
		case vk::DescriptorType::eCombinedImageSampler: {
			auto &imageNode = graph->imageNodes[desc.idx];
			if (imageNode.views.empty()) {
				printf(
				    "WARNING: ImageNode \"%s\"'s images are not "
				    "initialized\n\tFailed trying to add it to DescriptorSet "
				    "\"%s\"\n",
				    imageNode.name.c_str(),
				    name.c_str());
			} else {
				descriptorSet.addTextureBinding(
				    renderer->ctx, imageNode.views, desc.shaderStages);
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
				    accelerationStructureNode.name.c_str(),
				    name.c_str());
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

void DescriptorSetNode::create(Renderer *renderer)
{
	auto &descriptorSet = renderer->descriptorSets[idx];
	descriptorSet.init(renderer->ctx);

#ifdef DEBUG
	if (!descriptors.empty() && !descriptorSet.descriptorSets.empty()) {
		for (size_t i = 0; i < renderer->ctx.swapchain.images.size(); ++i) {
			vk::DebugUtilsObjectNameInfoEXT objectNameInfo(
			    vk::ObjectType::eDescriptorSet,
			    (uint64_t)VkDescriptorSet(descriptorSet.descriptorSets[i]),
			    name.c_str());
			renderer->ctx.dev->setDebugUtilsObjectNameEXT(objectNameInfo,
			                                              renderer->ctx.dldi);
		}
	}
#endif
}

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
	                       renderer->descriptorSets[idx].descriptorSets[i],
	                       {});
}

vk::PipelineStageFlags old_pipeline_stage_from_pipeline_type(PipelineType type) {
	switch (type) {
	case PipelineType::Graphics:
		return vk::PipelineStageFlagBits::eTopOfPipe;
	case PipelineType::Compute:
		return vk::PipelineStageFlagBits::eComputeShader;
	case PipelineType::Raytracing:
		return vk::PipelineStageFlagBits::eRayTracingShaderNV;
	}
}

vk::PipelineStageFlags new_pipeline_stage_from_pipeline_type(PipelineType type) {
	switch (type) {
	case PipelineType::Graphics:
		return vk::PipelineStageFlagBits::eFragmentShader;
	case PipelineType::Compute:
		return vk::PipelineStageFlagBits::eComputeShader;
	case PipelineType::Raytracing:
		return vk::PipelineStageFlagBits::eRayTracingShaderNV;
	}
}

void add_transition(DescriptorSetNode &                  descNode,
                    const DescriptorSetNode::Descriptor &desc,
                    PotentialTransition &                pTransition,
                    PipelineType                         pipelineType,
                    Array<TransitionChainLink> &         transitionChain,
                    uint32_t                             renderPassIdx)
{
	pTransition.newStage = new_pipeline_stage_from_pipeline_type(pipelineType);
	pTransition.dstAccess =
	    vk::AccessFlagBits::eShaderRead | vk::AccessFlagBits::eShaderWrite;
	descNode.preTransitions.add({desc.idx, transitionChain.size()});
	transitionChain.add({pTransition, renderPassIdx, true});
}

void DescriptorSetNode::configureTransitions(
    Graph &                     graph,
    Array<PotentialTransition> &potentialTransitions,
    uint32_t                    renderPassIdx,
    PipelineType                pipelineType)
{
	preTransitions.clear();
	for (auto &desc : descriptors) {
		if (desc.type != vk::DescriptorType::eStorageImage &&
		    desc.type != vk::DescriptorType::eCombinedImageSampler)
			continue;

		auto &          imageNode       = graph.imageNodes[desc.idx];
		auto &          transitionChain = imageNode.transitionChain;
		vk::ImageLayout lastKnownLayout = vk::ImageLayout::eGeneral;
		if (imageNode.usage & VK_IMAGE_USAGE_SAMPLED_BIT) {
		    lastKnownLayout = vk::ImageLayout::eShaderReadOnlyOptimal;
		}
		if (!transitionChain.empty()) {
			lastKnownLayout = transitionChain.last().transition.newLayout;
		}

		auto &pTransition = potentialTransitions[desc.idx];

		if (pTransition.oldLayout == vk::ImageLayout::eUndefined)
			pTransition.oldLayout = lastKnownLayout;

		if (desc.type == vk::DescriptorType::eStorageImage) {
			pTransition.newLayout = vk::ImageLayout::eGeneral;
			switch (pTransition.oldLayout) {
			case vk::ImageLayout::eGeneral:
				// no transition necessary, but we need to track the last known
				// access
				pTransition.oldStage =
				    old_pipeline_stage_from_pipeline_type(pipelineType);
				pTransition.lastRenderPassIdx = renderPassIdx;
				break;
			case vk::ImageLayout::eShaderReadOnlyOptimal:
				pTransition.oldLayout = pTransition.newLayout;
				add_transition(*this,
				               desc,
				               pTransition,
				               pipelineType,
				               transitionChain,
				               renderPassIdx);
				break;
			}
		} else if (desc.type == vk::DescriptorType::eCombinedImageSampler) {
			pTransition.newLayout = vk::ImageLayout::eShaderReadOnlyOptimal;
			switch (pTransition.oldLayout) {
			case vk::ImageLayout::eGeneral:
				pTransition.newStage =
				    new_pipeline_stage_from_pipeline_type(pipelineType);
				pTransition.dstAccess = vk::AccessFlagBits::eShaderRead |
				                        vk::AccessFlagBits::eShaderWrite;
				preTransitions.add({desc.idx, transitionChain.size()});
				transitionChain.add({pTransition, renderPassIdx, true});
				pTransition.oldLayout = pTransition.newLayout;
				break;
			case vk::ImageLayout::eShaderReadOnlyOptimal:
				// no transition necessary, but we need to track the last known
				// access
				pTransition.oldStage =
				    old_pipeline_stage_from_pipeline_type(pipelineType);
				pTransition.lastRenderPassIdx = renderPassIdx;
				break;
			}
		}
	}
}

void DescriptorSetNode::executePreTransitions(vk::CommandBuffer cmd,
                                              Graph *           graph,
                                              Renderer *        renderer,
                                              uint32_t          i)
{
	for (const auto &transitionInfo : preTransitions) {
		const auto &imageNode = graph->imageNodes[transitionInfo.imageIdx];
		auto &      transition =
		    imageNode.transitionChain[transitionInfo.transitionChainLinkIdx]
		        .transition;
		for (int j = 0; j < imageNode.array_size; ++j) {
			auto &image = graph->imageStore[imageNode.idx[i] + j];
			if (imageNode.format != vk::Format::eD32Sfloat) {
				image.setLayout(cmd, transition);
			} else {
				//TODO fix transitions for depth images as well
				image.setDepthLayout(cmd, transition.newLayout);
			}
		}
	}
}

void ImageNode::create(Graph *graph, Renderer *renderer, bool setLayout)
{
	if (!views.empty() || (width == 0 && !inherit_swapchain_resolution)) return;

	if (name == "swapchain") {
		inherit_swapchain_resolution = true;
		per_swapchain_image          = true;
	}
	if (inherit_swapchain_resolution) {
		width  = renderer->ctx.swapchain.width;
		height = renderer->ctx.swapchain.height;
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

	for (int i = 0; i < renderer->ctx.swapchain.images.size(); ++i) {
		idx.push_back(graph->imageStore.size());
	}
	for (int i = 0; i < array_size; ++i) {
		graph->imageStore.emplace_back(renderer->ctx.vma_allocator,
		                               *renderer->ctx.dev,
		                               width,
		                               height,
		                               depth,
		                               1,
		                               vk::Format(format),
		                               vk::ImageUsageFlags(usage),
		                               imageAspect);

#ifdef DEBUG
		vk::DebugUtilsObjectNameInfoEXT objectNameInfo(
		    vk::ObjectType::eImage,
		    (uint64_t)VkImage(graph->imageStore.back().image),
		    name.c_str());
		renderer->ctx.dev->setDebugUtilsObjectNameEXT(objectNameInfo,
		                                              renderer->ctx.dldi);
#endif

		if (setLayout) {
			OneShotCommandBuffer cmd{*renderer->ctx.dev,
			                         *renderer->ctx.commandPool,
			                         renderer->ctx.graphicsQueue};

			vk::ImageLayout newLayout = vk::ImageLayout::eShaderReadOnlyOptimal;
			if (!(usage & VK_IMAGE_USAGE_SAMPLED_BIT) &&
			    (usage & VK_IMAGE_USAGE_STORAGE_BIT)) {
				newLayout = vk::ImageLayout::eGeneral;
			}

			if (depthImage) {
				graph->imageStore.back().setDepthLayout(
				    cmd.cmd, vk::ImageLayout::eDepthStencilAttachmentOptimal);
			} else {
				graph->imageStore.back().setLayout(cmd.cmd, newLayout);
			}
		}
	}

	for (int i = 0; i < renderer->ctx.swapchain.images.size(); ++i) {
		for (int i = 0; i < array_size; ++i) {
			views.push_back(
			    graph->imageStore[graph->imageStore.size() - array_size + i]
			        .view);
		}
	}
}

void ImageNode::createImagePerSwapchain(Graph *             graph,
                                        Renderer *          renderer)
{
	OneShotCommandBuffer cmd{*renderer->ctx.dev,
	                         *renderer->ctx.commandPool,
	                         renderer->ctx.graphicsQueue};

	vk::ImageAspectFlagBits imageAspect = vk::ImageAspectFlagBits::eColor;
	bool depthImage = false;
	if (format == vk::Format::eD32Sfloat) {
		imageAspect = vk::ImageAspectFlagBits::eDepth;
		depthImage = true;
	}
	for (int i = 0; i < renderer->ctx.swapchain.images.size(); ++i) {
		if (name == "swapchain") {
			format = renderer->ctx.swapchain.getFormat().format;
			views.push_back(*renderer->ctx.swapchain.views[i]);
		} else {
			idx.push_back(graph->imageStore.size());
			graph->imageStore.emplace_back(
			    renderer->ctx.vma_allocator,
			    *renderer->ctx.dev,
			    width,
			    height,
				depth,
			    1,
			    vk::Format(format),
				vk::ImageUsageFlags(usage),
			    imageAspect);

#ifdef DEBUG
			vk::DebugUtilsObjectNameInfoEXT objectNameInfo(
			    vk::ObjectType::eImage,
			    (uint64_t)VkImage(graph->imageStore.back().image),
			    name.c_str());
			renderer->ctx.dev->setDebugUtilsObjectNameEXT(objectNameInfo,
			                                              renderer->ctx.dldi);
#endif
			vk::ImageLayout newLayout = vk::ImageLayout::eShaderReadOnlyOptimal;
			if (!(usage & VK_IMAGE_USAGE_SAMPLED_BIT) &&
			    (usage & VK_IMAGE_USAGE_STORAGE_BIT)) {
				newLayout = vk::ImageLayout::eGeneral;
			}

			if (depthImage) {
				graph->imageStore.back().setDepthLayout(
				    cmd.cmd, vk::ImageLayout::eDepthStencilAttachmentOptimal);
			} else {
				graph->imageStore.back().setLayout(cmd.cmd, newLayout);
			}

			views.push_back(graph->imageStore.back().view);
		}
	}
}

void AssetNode::createGeometryBuffers(Graph *graph, Renderer *renderer)
{
	for (const auto &attribIdx : vertexAttributes) {
		auto &attribNode = graph->vertexAttributeNodes[attribIdx];
		auto &bufferNode = graph->bufferNodes[attribNode.bufferIdx];
		if (bufferNode.size > 0 && bufferNode.buffers.empty()) {
			bufferNode.create(renderer);
		}
	}

	auto &indexBufferNode = graph->bufferNodes[indexBufferIdx];
	if (indexBufferNode.size > 0 && indexBufferNode.buffers.empty())
		indexBufferNode.create(renderer);
}

void AssetNode::bindAttributes(Graph *           graph,
                               Renderer *        renderer,
                               vk::CommandBuffer cmd)
{
	std::vector<vk::Buffer>     buffers;
	std::vector<vk::DeviceSize> offsets;
	buffers.reserve((vertexAttributes.size()));
	for (auto &attribIdx : vertexAttributes) {
		auto &attrib = graph->vertexAttributeNodes[attribIdx];
		auto &bufferNode = graph->bufferNodes[attrib.bufferIdx];
		if (!bufferNode.buffers[0].ref.size) continue;

		buffers.push_back(bufferNode.buffers[0].ref.vkbuffer);
		offsets.push_back(0);
	}

	if (!buffers.empty()) {
		cmd.bindVertexBuffers(0, buffers, offsets);
		auto &idxBuffer = graph->bufferNodes[indexBufferIdx].buffers[0];
		cmd.bindIndexBuffer(idxBuffer.ref.vkbuffer, 0, indexType);
	}
}

void AssetNode::initGeometry(Graph *graph, Renderer *renderer)
{
	if (objects.meshData.perObject.firstIndex.size() <= 1) return;

	std::vector<VkDrawIndexedIndirectCommand> hostIndirectBuffer(
	    objects.meshData.perObject.firstIndex.size());

	material_to_object_mapping.resize(objects.meshData.perObject.names.size());
	std::memset(material_to_object_mapping.data(),
	            0,
	            sizeof(uint32_t) * material_to_object_mapping.size());

	objectCount = objects.meshData.perObject.firstIndex.size();
	for (int i = 0; i < objectCount; ++i) {
        hostIndirectBuffer[i].indexCount    = objects.meshData.perObject.triangleCnt[i] * 3;
        hostIndirectBuffer[i].instanceCount = 1;
        hostIndirectBuffer[i].firstIndex    = objects.meshData.perObject.firstIndex[i];
        hostIndirectBuffer[i].vertexOffset  = 0;
        hostIndirectBuffer[i].firstInstance = 0;

		// associate materials / textures
		auto matIdx =
		    objects.meshData.perTriangle
		        .materials[objects.meshData.perObject.firstIndex[i] / 3];

		if (matIdx < material_to_object_mapping.size())
			material_to_object_mapping[matIdx] = i;
	}

	size_t indirectBufferSize =
	    objectCount * sizeof(VkDrawIndexedIndirectCommand);
	indirectBuffer = Buffer(VmaVulkanAllocator{renderer->ctx.vma_allocator},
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
}

void BufferNode::createBufferPerSwapchainImage(Renderer *renderer)
{
	if (!usage || !buffers.empty()) return;
	for (size_t i = 0; i < renderer->ctx.swapchain.images.size(); ++i) {
		VkFlags memoryProperties = GPUVisible::flags;
		if (usage & VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT || host_visible)
			memoryProperties = HostVisible::flags;
		buffers.push_back(Buffer(VmaVulkanAllocator{renderer->ctx.vma_allocator},
		                         size,
		                         vk::BufferUsageFlags(usage),
		                         memoryProperties,
		                         true));
#ifdef DEBUG
	vk::DebugUtilsObjectNameInfoEXT objectNameInfo(
	    vk::ObjectType::eBuffer,
	    (uint64_t)VkBuffer(buffers.back().ref.vkbuffer),
	    name.c_str());
	renderer->ctx.dev->setDebugUtilsObjectNameEXT(objectNameInfo,
	                                              renderer->ctx.dldi);
#endif

		bufferRefs.push_back(buffers.back().ref);
	}
}

void BufferNode::create(Renderer *renderer)
{
	if (!usage || !buffers.empty() || size == 0) return;

	if (per_swapchain_image) {
		createBufferPerSwapchainImage(renderer);
		return;
	}

	VkFlags memoryProperties = GPUVisible::flags;
	if (host_visible)
		memoryProperties = HostVisible::flags;
	buffers.push_back(Buffer(VmaVulkanAllocator{renderer->ctx.vma_allocator},
								size,
								vk::BufferUsageFlags(usage),
								memoryProperties,
								true));

#ifdef DEBUG
	vk::DebugUtilsObjectNameInfoEXT objectNameInfo(
	    vk::ObjectType::eBuffer,
	    (uint64_t)VkBuffer(buffers.back().ref.vkbuffer),
	    name.c_str());
	renderer->ctx.dev->setDebugUtilsObjectNameEXT(objectNameInfo,
	                                              renderer->ctx.dldi);
#endif

	for (size_t i = 0; i < renderer->ctx.swapchain.images.size(); ++i) {
		bufferRefs.push_back(buffers.back().ref);
	}
}

void ShaderNode::init(Renderer *renderer)
{
	readShader(byteCodeFileName);

	idx = renderer->shaderModules.size();
	renderer->shaderModules.emplace_back();
	auto &module = renderer->shaderModules.back();

	module.byteCode = byteCode;
	module.create(*renderer->ctx.dev);
}

void ShaderNode::readShader(std::string filepath)
{
	std::ifstream file(filepath, std::ios::binary | std::ios::ate);
	if (!file.is_open()) {
		throw std::runtime_error(
		    fmt::format("could not open shader file {}", filepath));
	}

	uint32_t size = file.tellg();
	file.seekg(0);
	byteCode.resize(size / sizeof(uint32_t));
	file.read((char*)byteCode.data(), size);
}

void PipelineNode::initAsGraphicsPipeline(Graph *graph, Renderer *renderer)
{
	idx = renderer->graphicsPipelines.size();
	renderer->graphicsPipelines.emplace_back(*renderer->ctx.dev);

	auto &pipeline = renderer->graphicsPipelines.back();

	for (auto &shaderInfo : shaders) {
		auto &shaderNode = graph->shaderNodes[shaderInfo.idx];
		auto &module = renderer->shaderModules[shaderNode.idx];

		pipeline.addShader({*module.module, shaderInfo.stage, shaderInfo.entry});
	}

	hashmap<std::string, bool> addedAttributes;
	for (auto assetNodeIdx : assets) {
		auto &asset = graph->assetNodes[assetNodeIdx];
		for (const auto &attribIdx : asset.vertexAttributes) {
			auto &attrib = graph->vertexAttributeNodes[attribIdx];
			if (!addedAttributes.contains(attrib.name)) {
				addedAttributes.insert(attrib.name, true);
				size_t stride{0};
				uint32_t binding =
				    pipeline.vertexAttributes.bindingDescriptions.size();
				for (auto format : attrib.formats) {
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
				}
				pipeline.addVertexBinding(stride);
			}
		}
	}

	pipeline.colorBlendFactors = colorBlendFactors;
	pipeline.alphaBlendFactors = alphaBlendFactors;
	pipeline.rasterizer.setPolygonMode(polygonMode);
	pipeline.rasterizer.setLineWidth(lineWidth);
}

void PipelineNode::initAsComputePipeline(Graph *graph, Renderer *renderer)
{
	idx = renderer->computePipelines.size();
	renderer->computePipelines.emplace_back(*renderer->ctx.dev);

	auto &pipeline = renderer->computePipelines.back();
	for (auto &shaderInfo : shaders) {
		auto &shaderNode = graph->shaderNodes[shaderInfo.idx];
		auto &module = renderer->shaderModules[shaderNode.idx];

		pipeline.addShader(
		    {*module.module, shaderInfo.stage, shaderInfo.entry});
	}

}

void PipelineNode::initAsRaytracingPipeline(Graph *graph, Renderer *renderer)
{
	if (!renderer->ctx.deviceExtensions.contains("VK_NV_ray_tracing")) return;
	idx = renderer->raytracingPipelines.size();
	renderer->raytracingPipelines.emplace_back(*renderer->ctx.dev);
	auto &pipeline = renderer->raytracingPipelines.back();

	for (auto &shaderInfo : shaders) {
		auto &shaderNode = graph->shaderNodes[shaderInfo.idx];
		auto &module = renderer->shaderModules[shaderNode.idx];

		pipeline.addShader({*module.module, shaderInfo.stage, shaderInfo.entry});
	}

	pipeline.maxRecursionDepth = maxRecursionDepth;
}

void PipelineNode::init(Graph *   graph,
                        Renderer *renderer)
{
	Pipeline *p = nullptr;
	switch (type) {
	case PipelineType::Graphics:
	{
		initAsGraphicsPipeline(graph, renderer);
		p = &renderer->graphicsPipelines[idx];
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
		initAsRaytracingPipeline(graph, renderer);
		p = &renderer->raytracingPipelines[idx];
		break;
	}
	}
	for (uint32_t pc : pushConstants)
		p->addConstant(pc);
}

void PipelineNode::create(Graph *graph, Renderer *renderer)
{
	init(graph, renderer);
	auto &pass = renderer->passes[renderPassIdx];
	std::vector<vk::DescriptorSetLayout> descriptorSetLayouts;
	for (auto descriptorSetIdx : descriptorSets) {
		auto &descriptorSetNode = graph->descriptorSetNodes[descriptorSetIdx];
		auto &descriptorSet = renderer->descriptorSets[descriptorSetNode.idx];
		if (descriptorSet.descriptorSetLayout)
			descriptorSetLayouts.push_back(*descriptorSet.descriptorSetLayout);
	}

	Pipeline *pipeline;
	switch(type) {
	case PipelineType::Graphics:
	{
		auto *p = &renderer->graphicsPipelines[idx];
		p->init(renderer->ctx,
		        *pass.renderPass,
		        descriptorSetLayouts,
		        pass.attachmentRefs.size(),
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
		if (!renderer->ctx.deviceExtensions.contains("VK_NV_ray_tracing")) return;
		auto *p = &renderer->raytracingPipelines[idx];
		p->init(renderer->ctx, descriptorSetLayouts);
		pipeline = p;

		vk::PhysicalDeviceRayTracingPropertiesNV raytracingProperties;
		vk::PhysicalDeviceProperties2            deviceProperties;

		deviceProperties.pNext = &raytracingProperties;
		renderer->ctx.physicalDevice.getProperties2(&deviceProperties,
		                                            renderer->ctx.dldi);

		{
			shaderBindingTable = Buffer(VmaVulkanAllocator{renderer->ctx.vma_allocator},
			                            shaders.size() * raytracingProperties.shaderGroupHandleSize,
			                            vk::BufferUsageFlagBits::eRayTracingNV,
			                            HostVisible::flags);

			BufferMapper mapper(*renderer->ctx.dev, shaderBindingTable);
			renderer->ctx.dev->getRayTracingShaderGroupHandlesNV(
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
	vk::DebugUtilsObjectNameInfoEXT objectNameInfo(
		vk::ObjectType::ePipeline,
		(uint64_t)VkPipeline(pipeline->pipeline),
		name.c_str());
	renderer->ctx.dev->setDebugUtilsObjectNameEXT(objectNameInfo,
												renderer->ctx.dldi);
#endif
}

void PipelineNode::bindData(Graph *           graph,
                            Renderer *        renderer,
                            AssetNode &       assetNode,
                            uint32_t          i,
                            vk::CommandBuffer cmd)
{
	assetNode.bindAttributes(graph, renderer, cmd);
}

Pipeline* PipelineNode::getPipeline(Renderer *renderer)
{
	switch (type) {
	case PipelineType::Graphics: return &renderer->graphicsPipelines[idx];
	case PipelineType::Compute: return &renderer->computePipelines[idx];
	case PipelineType::Raytracing: return &renderer->raytracingPipelines[idx];
	}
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
	if (!renderer->ctx.deviceExtensions.contains("VK_NV_ray_tracing")) return;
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
		if (!renderer->ctx.deviceExtensions.contains("VK_NV_ray_tracing"))
			return;
		auto &pipeline = renderer->raytracingPipelines[idx];
		pipeline.bind(cmd);
		executeRaytracing(graph, renderer, i, cmd);
		break;
	}
	}
}

RenderPassNode::RenderPassNode(std::string name, uint32_t width, uint32_t height) :
	name(name), width(width), height(height)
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
	uint32_t renderPassIdx = graph->renderPassNodeMap[name];
	renderer->passes.emplace_back(name);
	auto &pass = renderer->passes.back();
	pass.enabled = enabled;

	for (auto &pipelineIdx : pipelines) {
		auto &pipelineNode = graph->pipelineNodes[pipelineIdx];
		if (pipelineNode.type == PipelineType::Graphics)
			pass.isGraphicsPass = true;
		pipelineNode.renderPassIdx =  renderPassIdx;
	}
	pass.clearSettings = clearSettings;

	for (auto &outputIdx : outputs) {
		auto &output = graph->imageNodes[outputIdx];
		vk::ImageLayout layout = vk::ImageLayout::ePresentSrcKHR;
		if (outputIdx > 0) layout = graph->imageStore[output.idx[0]].layout;
		renderer->passes[renderPassIdx].addOutput(
		    vk::Format(output.format),
		    outputIdx == 0 ? vk::ImageLayout::ePresentSrcKHR
		                   : layout);  // idx 0 is swapchain image
	}

	std::vector<vk::ImageView> views;
	for (int i = 0; i < renderer->ctx.swapchain.images.size(); ++i) {
		for (size_t j = 0; j < outputs.size(); ++j) {
			auto &output = graph->imageNodes[outputs[j]];
			views.push_back(output.views[i]);
		}
	}

	Array<vk::ImageView> depthImages;
	if (depth && depthImageIdx == ~0u) {
		OneShotCommandBuffer cmd{*renderer->ctx.dev,
		                         *renderer->ctx.commandPool,
		                         renderer->ctx.graphicsQueue};
		for (int i = 0; i < renderer->ctx.swapchain.images.size(); ++i) {
			graph->imageStore.emplace_back(
			    renderer->ctx.vma_allocator,
			    *renderer->ctx.dev,
			    width,
			    height,
			    1,
			    1,
			    vk::Format::eD32Sfloat,
			    vk::ImageUsageFlagBits::eDepthStencilAttachment,
			    vk::ImageAspectFlagBits::eDepth);
			depthImages.add(graph->imageStore.back().view);
			graph->imageStore.back().setDepthLayout(
			    cmd.cmd, vk::ImageLayout::eDepthStencilAttachmentOptimal);
		}
	} else if (depthImageIdx != ~0u) {
		auto &imageNode = graph->imageNodes[depthImageIdx];
		for (uint32_t idx : imageNode.idx)
			depthImages.add(graph->imageStore[idx].view);
	}

	renderer->passes[renderPassIdx].init(
	    renderer->ctx, width, height, views, depthImages);

#ifdef DEBUG
	vk::DebugUtilsObjectNameInfoEXT objectNameInfo(
	    vk::ObjectType::eRenderPass,
	    (uint64_t)VkRenderPass(*renderer->passes[renderPassIdx].renderPass),
	    name.c_str());
	renderer->ctx.dev->setDebugUtilsObjectNameEXT(objectNameInfo,
	                                              renderer->ctx.dldi);
#endif
}

vk::CommandBuffer RenderPassNode::beginSubCommandBuffer(Graph *   graph,
                                                        Renderer *renderer,
                                                        uint32_t  i)
{
	uint32_t renderPassIdx = graph->renderPassNodeMap[name];
	auto &pass = renderer->passes[renderPassIdx];

	pass.extraPrimaryCmdBufferPrepWork =
	    [this, graph, renderer, i](vk::CommandBuffer cmd) {
		    for (auto pIdx : pipelines) {
			    for (auto dIdx : graph->pipelineNodes[pIdx].descriptorSets) {
				    graph->descriptorSetNodes[dIdx].executePreTransitions(
				        cmd, graph, renderer, i);
			    }
		    }
	    };
	vk::CommandBuffer &              cmd = *pass.commandBuffers[i];
	vk::CommandBufferBeginInfo       beginInfo;
	vk::CommandBufferInheritanceInfo inheritanceInfo;
	vk::CommandBufferUsageFlags      usageFlags =
	    vk::CommandBufferUsageFlagBits::eSimultaneousUse;
	if (pass.isGraphicsPass) {
		inheritanceInfo.setRenderPass(*pass.renderPass)
		    .setFramebuffer(*pass.framebuffers[i]);
		usageFlags |= vk::CommandBufferUsageFlagBits::eRenderPassContinue;
	}
	beginInfo.setFlags(usageFlags).setPInheritanceInfo(&inheritanceInfo);
	cmd.begin(beginInfo);
	return cmd;
}

void RenderPassNode::fillCommandBuffer(Graph *   graph,
                                       Renderer *renderer,
                                       uint32_t  i)
{
	if (customDraw) customDraw(graph, renderer, i);
	else defaultDraw(graph, renderer, i);
}

void RenderPassNode::preTransitions(Graph *   graph,
                                    Renderer *renderer,
                                    uint32_t  i)
{
	// uint32_t           renderPassIdx = graph->renderPassNodeMap[name];
	// auto &             pass          = renderer->passes[renderPassIdx];
	// vk::CommandBuffer &cmd           = *pass.commandBuffers[i];

	// for (const auto &transitionInfo : pre_transitions) {
	// 	const auto &imageNode = graph->imageNodes[transitionInfo.imageIdx];
	// 	auto &      transition =
	// 	    imageNode.transitionChain[transitionInfo.transitionChainLinkIdx];
	// 	for (int j = 0; j < imageNode.array_size; ++j) {
	// 		auto &image = graph->imageStore[imageNode.idx[i] + j];
	// 		if (imageNode.format != vk::Format::eD32Sfloat) {
	// 			image.setLayout(cmd, transition);
	// 		} else {
	// 			//TODO fix transitions for depth images as well
	// 			image.setDepthLayout(cmd, transition.newLayout);
	// 		}
	// 	}
	// }
}

void RenderPassNode::postTransitions(Graph *   graph,
                                     Renderer *renderer,
                                     uint32_t  i)
{
	uint32_t renderPassIdx = graph->renderPassNodeMap[name];
	auto &pass = renderer->passes[renderPassIdx];
	vk::CommandBuffer &cmd = *pass.commandBuffers[i];

	for (const auto &transitionInfo : post_transitions) {
		const auto &imageNode = graph->imageNodes[transitionInfo.imageIdx];
		for (int j = 0; j < imageNode.array_size; ++j) {
			auto &image = graph->imageStore[imageNode.idx[i] + j];
			auto &transition =
			    imageNode.transitionChain[transitionInfo.transitionChainLinkIdx]
			        .transition;
			if (imageNode.format != vk::Format::eD32Sfloat) {
				image.setLayout(cmd, transition);
			} else {
				image.setDepthLayout(cmd, transition.newLayout);
			}
		}
	}
}

void RenderPassNode::defaultDraw(Graph *graph, Renderer *renderer, uint32_t i)
{
	uint32_t renderPassIdx = graph->renderPassNodeMap[name];
	auto cmd = beginSubCommandBuffer(graph, renderer, i);
	// preTransitions(graph, renderer, i);
	auto &pass = renderer->passes[renderPassIdx];
	for (uint32_t pipelineIdx : pipelines) {
		auto &pipelineNode = graph->pipelineNodes[pipelineIdx];
		pipelineNode.execute(graph, renderer, i, cmd, width, height);
	}
	// postTransitions(graph, renderer, i);
	cmd.end();
	pass.extraPrimaryCmdBufferPostWork =
	    [this, graph, renderer, i](vk::CommandBuffer cmd) {
			postTransitions(graph, renderer, i);
	    };
}

VertexAttributeNode& Graph::getVertexAttributeNode(std::string name)
{
	if (!vertexAttributeNodeMap.contains(name)) {
		auto msg =
		    fmt::format("ERROR: No VertexAttributeNode named {} found", name);
		throw std::runtime_error(msg);
	}
	return vertexAttributeNodes[vertexAttributeNodeMap[name]];
}

AssetNode& Graph::getAssetNode(std::string name)
{
	if (!assetNodeMap.contains(name)) {
		auto msg = fmt::format("ERROR: No AssetNode named {} found", name);
		throw std::runtime_error(msg);
	}
	return assetNodes[assetNodeMap[name]];
}

RenderPassNode& Graph::getRenderPassNode(std::string name)
{
	if (!renderPassNodeMap.contains(name)) {
		auto msg = fmt::format("ERROR: No RenderPassNode named {} found", name);
		throw std::runtime_error(msg);
	}
	return renderPassNodes[renderPassNodeMap[name]];
}

BufferNode& Graph::getBufferNode(std::string name)
{
	if (!bufferNodeMap.contains(name)) {
		auto msg = fmt::format("ERROR: No BufferNode named {} found", name);
		throw std::runtime_error(msg);
	}
	return bufferNodes[get_node_idx(bufferNodeMap, "BufferNodes", name)];
}

ShaderNode& Graph::getShaderNode(std::string name)
{
	if (!shaderNodeMap.contains(name)) {
		auto msg = fmt::format("ERROR: No ShaderNode named {} found", name);
		throw std::runtime_error(msg);
	}
	return shaderNodes[shaderNodeMap[name]];
}

ImageNode& Graph::getImageNode(std::string name)
{
	if (!imageNodeMap.contains(name)) {
		auto msg = fmt::format("ERROR: No ImageNode named {} found", name);
		throw std::runtime_error(msg);
	}
	return imageNodes[imageNodeMap[name]];
}

PipelineNode &Graph::getPipelineNode(std::string name)
{
	if (!pipelineNodeMap.contains(name)) {
		auto msg = fmt::format("ERROR: No PipelineNode named {} found", name);
		throw std::runtime_error(msg);
	}
	return pipelineNodes[pipelineNodeMap[name]];
}

DescriptorSetNode& Graph::getDescriptorSetNode(std::string name)
{
	if (!descriptorSetNodeMap.contains(name)) {
		auto msg =
		    fmt::format("ERROR: No DescriptorSetNode named {} found", name);
		throw std::runtime_error(msg);
	}
	return descriptorSetNodes[descriptorSetNodeMap[name]];
}

AccelerationStructureNode& Graph::getAccelerationStructureNode(std::string name)
{
	if (!accelerationStructureNodeMap.contains(name)) {
		auto msg = fmt::format(
		    "ERROR: No AccelerationStructureNode named {} found", name);
		throw std::runtime_error(msg);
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

void checkTransitionChains(Graph &graph)
{
	for (uint32_t i = 0; i < graph.imageNodes.size(); ++i) {
		auto &imageNode = graph.imageNodes[i];
		if (imageNode.transitionChain.empty()) continue;
		//if we have only one transition, we cannot transition back
		//exception are images used as renderpass outputs (TODO!?)
		assert(imageNode.transitionChain.empty() ||
		       imageNode.transitionChain.size() > 1 ||
		       imageNode.transitionChain[0].renderPassOutput);

		for (uint32_t j = 1; j < imageNode.transitionChain.size(); ++j) {
			TransitionChainLink &prevLink = imageNode.transitionChain[j - 1];
			TransitionChainLink &link = imageNode.transitionChain[j];

			assert(prevLink.transition.newLayout == link.transition.oldLayout);
		}

		assert(imageNode.transitionChain.last().transition.newLayout ==
		           imageNode.transitionChain[0].transition.oldLayout ||
		       imageNode.transitionChain[0].transition.oldLayout ==
		           vk::ImageLayout::eUndefined);
	}
}

struct ImageUsage
{
	uint32_t        renderPassNodeIdx;
	vk::ImageLayout neededLayout;
};

void createLayoutTransitions(Graph &graph, RenderQueueElement &e)
{
	Array<Array<ImageUsage>> imageUsages;
	imageUsages.resize(graph.imageNodes.size());
	//first track where the image is used and in which order and for what
	for (uint32_t idx : e.queue) {
		auto &rp = graph.renderPassNodes[idx];
		for (uint32_t outIdx : rp.outputs) {
			auto &imageNode = graph.imageNodes[outIdx];
			imageUsages[outIdx].add({idx, vk::ImageLayout::eColorAttachmentOptimal});
		}
		for (uint32_t pIdx : rp.pipelines) {
			auto &pipelineNode = graph.pipelineNodes[pIdx];
			for (uint32_t dIdx : pipelineNode.descriptorSets) {
				auto &descNode = graph.descriptorSetNodes[dIdx];
				for (auto &descriptor : descNode.descriptors) {
					if (descriptor.type == vk::DescriptorType::eCombinedImageSampler) {
						imageUsages[descriptor.idx].add({idx, vk::ImageLayout::eShaderReadOnlyOptimal});
					}
					else if (descriptor.type == vk::DescriptorType::eStorageImage) {
						imageUsages[descriptor.idx].add({idx, vk::ImageLayout::eGeneral});
					}
				}
			}
		}
	}
	Array<PotentialTransition> potentialTransitions;

	potentialTransitions.resize(graph.imageNodes.size());
	for (uint32_t i = 0; i < potentialTransitions.size(); ++i) {
		*(ImageTransition*)&potentialTransitions[i] = defaultTransition();
	}

	hashset<uint32_t> descNodeReferenced;

	for (uint32_t idx : e.queue) {
		auto &rp = graph.renderPassNodes[idx];
		for (uint32_t outIdx : rp.outputs) {
			auto &imageNode = graph.imageNodes[outIdx];
			//We dont care about this transition since it is done by
			//the renderpass. But we need to remember that it changes
			//the layout.
			auto transition = potentialTransitions[outIdx];
			transition.oldLayout = vk::ImageLayout::eUndefined;
			transition.newLayout = vk::ImageLayout::eShaderReadOnlyOptimal;
			if (!(imageNode.usage & VK_IMAGE_USAGE_SAMPLED_BIT) &&
			    (imageNode.usage & VK_IMAGE_USAGE_STORAGE_BIT)) {
				transition.newLayout = vk::ImageLayout::eGeneral;
			}
			imageNode.transitionChain.add({transition, idx, true, true});

			potentialTransitions[outIdx].lastRenderPassIdx = idx;

			potentialTransitions[outIdx].oldStage =
			    vk::PipelineStageFlagBits::eColorAttachmentOutput;
			potentialTransitions[outIdx].srcAccess =
			    vk::AccessFlagBits::eColorAttachmentWrite |
			    vk::AccessFlagBits::eColorAttachmentRead;
			potentialTransitions[outIdx].oldLayout = transition.newLayout;

		}
		for (uint32_t pIdx : rp.pipelines) {
			auto &pipelineNode = graph.pipelineNodes[pIdx];
			for (uint32_t dIdx : pipelineNode.descriptorSets) {
				descNodeReferenced.insert(dIdx);
				auto &descNode = graph.descriptorSetNodes[dIdx];
				descNode.configureTransitions(
				    graph, potentialTransitions, idx, pipelineNode.type);
			}
		}
	}
	//lets assume that all descriptorsetNodes that just float around
	//e.g. aren't referenced in a pipelineNode are used for GUI output
	//so they're usually referenced in the output pipeline and used at
	//the end of a frame.
	auto &outputPipelineNode =
	    graph.pipelineNodes[graph.renderPassNodes[e.queue.last()].pipelines[0]];
	for (uint32_t i = 0; i < graph.descriptorSetNodes.size(); ++i) {
		if (!descNodeReferenced.contains(i)) {
			graph.descriptorSetNodes[i].configureTransitions(
			    graph,
			    potentialTransitions,
			    e.queue.last(),
			    outputPipelineNode.type);
		}
	}
	for (uint32_t i = 0; i < graph.imageNodes.size(); ++i) {
		auto &imageNode = graph.imageNodes[i];
		if (!imageNode.transitionChain.empty()) {
			if (imageNode.transitionChain.last().transition.newLayout !=
			        imageNode.transitionChain[0].transition.oldLayout &&
			    imageNode.transitionChain[0].transition.oldLayout !=
			        vk::ImageLayout::eUndefined) {
				graph.renderPassNodes[e.queue.last()].post_transitions.add(
				    {i, imageNode.transitionChain.size()});
				auto pTransition = potentialTransitions[i];
				// pTransition.newStage = new_pipeline_stage_from_pipeline_type(
				//     outputPipelineNode.type);
				pTransition.newStage = imageNode.transitionChain[0].transition.oldStage;
				pTransition.dstAccess = vk::AccessFlagBits::eShaderRead |
				                        vk::AccessFlagBits::eShaderWrite;
				pTransition.oldLayout = imageNode.transitionChain.last().transition.newLayout;
				pTransition.newLayout = imageNode.transitionChain[0].transition.oldLayout;
				imageNode.transitionChain.add(
				    {pTransition, e.queue.last(), false, false});
			}
		}
	}

	checkTransitionChains(graph);
}

void Graph::createRenderQueue(RenderQueueElement &e, std::string entry)
{
	Stack<uint32_t, 16> renderPassStack;

	//find output node and map images of renderpass outputs to the
	//renderpasses in which they're written to

	auto entryIdx = renderPassNodeMap[entry];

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
	e.queue.clear();
	for (uint32_t j = 0; j < renderQueue.size(); ++j) {
		uint32_t idx = renderQueue[renderQueue.size() - j - 1];
		if (added.contains(idx)) continue;
		added.insert(idx);
		e.queue.add(idx);
	}
	createLayoutTransitions(*this, e);
}

void Graph::fillCommandBuffers(Renderer *renderer)
{
	for (int i = 0; i < renderer->ctx.swapchain.images.size(); ++i) {
		for (auto &node : renderPassNodes) {
			node.fillCommandBuffer(this, renderer, i);
		}
	}
}

void Graph::configureRenderer(Renderer *renderer)
{
	for (auto &node : bufferNodes) { node.create(renderer); }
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

	renderer->setupCommandBuffers();
	fillCommandBuffers(renderer);
}
