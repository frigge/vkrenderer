#include "debug_helper.h"
#include "renderpass.h"

RenderPass::RenderPass(Device *device, std::string name)
	: device(device), name(name)
{
}

void RenderPass::init(Device &                   device,
                      uint32_t                   w,
                      uint32_t                   h,
                      std::vector<vk::ImageView> views,
                      bool                       depth)
{
	width = w;
	height = h;

	if (depth) {
		setDepthAttachment();
		depthImage = DepthImage(device.allocator, *device.dev, width, height);
	}

	// subpasses
	vk::SubpassDescription subpass;
	subpass.setPipelineBindPoint(vk::PipelineBindPoint::eGraphics)
	    .setColorAttachmentCount(attachmentRefs.size())
	    .setPColorAttachments(attachmentRefs.data());

	if (depth)
	    subpass.setPDepthStencilAttachment(&depthAttachmentRef);

	vk::SubpassDependency dependency;
	dependency.setSrcSubpass(VK_SUBPASS_EXTERNAL)
	    .setDstSubpass(0)
	    .setSrcStageMask(vk::PipelineStageFlagBits::eColorAttachmentOutput)
	    .setDstStageMask(vk::PipelineStageFlagBits::eColorAttachmentOutput)
	    .setDstAccessMask(vk::AccessFlagBits::eColorAttachmentRead |
	                      vk::AccessFlagBits::eColorAttachmentWrite);

	vk::RenderPassCreateInfo renderPassInfo;
	renderPassInfo.setAttachmentCount(attachments.size())
	    .setPAttachments(attachments.data())
	    .setSubpassCount(1)
	    .setPSubpasses(&subpass)
	    .setDependencyCount(1)
	    .setPDependencies(&dependency);

	renderPass = device.dev->createRenderPassUnique(renderPassInfo);

	framebufferOutputs = views;
	setupFramebuffers(device);
	setupGraphicsPipeline(device, depth);

	if (depth)
		device.setDepthImageLayoutTransition(depthImage.image);
}

void RenderPass::initUniformBuffers(Device &device, size_t size, size_t arraycnt)
{
	for (size_t i = 0; i < device.swapchain.images.size() * arraycnt; ++i) {
		uniformBuffers.emplace_back(device.allocator, size);
	}
}

void RenderPass::beginRenderPass(vk::CommandBuffer cmd, uint32_t i)
{
	vk::RenderPassBeginInfo       renderPassInfo;
	std::vector<vk::ClearValue> clearValues(attachments.size());
	auto col = clearSettings.color;
	for (auto &cv : clearValues) {
		cv.color.setFloat32({col.r, col.g, col.b, col.a});
		cv.setDepthStencil({clearSettings.depth, clearSettings.stencil});
	}
	renderPassInfo.setRenderPass(*renderPass)
	    .setFramebuffer(*framebuffers[i])
	    .setRenderArea(vk::Rect2D().setExtent({width, height}))
	    .setClearValueCount(clearValues.size())
	    .setPClearValues(clearValues.data());

	cmd.beginRenderPass(renderPassInfo, vk::SubpassContents::eInline);

	cmd.bindPipeline(vk::PipelineBindPoint::eGraphics,
	                 *pipeline.pipeline);

	vk::Rect2D scissor;
	scissor.setExtent({width, height});
	vk::Viewport viewport{0,
	                      0,
	                      float(width),
	                      float(height),
	                      0.0f,
	                      1.f};
	cmd.setViewport(0, {viewport});
	cmd.setScissor(0, {scissor});
}

void RenderPass::addOutput(vk::Format format, bool present)
{
	vk::ImageLayout layout = vk::ImageLayout::ePresentSrcKHR;
	if (!present)
		layout = vk::ImageLayout::eShaderReadOnlyOptimal;

	vk::AttachmentDescription attachment;
	attachment.setStencilLoadOp(vk::AttachmentLoadOp::eDontCare)
	    .setLoadOp(vk::AttachmentLoadOp::eClear)
	    .setStencilStoreOp(vk::AttachmentStoreOp::eDontCare)
	    .setFinalLayout(layout)
	    .setFormat(format);

	vk::AttachmentReference attachmentRef;
	attachmentRef.setAttachment(attachments.size()).setLayout(
	    vk::ImageLayout::eColorAttachmentOptimal);

	attachments.push_back(attachment);
	attachmentRefs.push_back(attachmentRef);
}

void RenderPass::setDepthAttachment()
{
	vk::AttachmentDescription attachment;
	attachment.setStencilLoadOp(vk::AttachmentLoadOp::eDontCare)
	    .setLoadOp(vk::AttachmentLoadOp::eClear)
	    .setStencilStoreOp(vk::AttachmentStoreOp::eDontCare)
	    .setFinalLayout(vk::ImageLayout::eDepthStencilAttachmentOptimal)
	    .setFormat(vk::Format::eD32Sfloat)
	    .setStoreOp(vk::AttachmentStoreOp::eDontCare);

	vk::AttachmentReference attachmentRef;
	depthAttachmentIdx = attachments.size();
	attachmentRef.setAttachment(depthAttachmentIdx).setLayout(
	    vk::ImageLayout::eDepthStencilAttachmentOptimal);

	attachments.push_back(attachment);
	depthAttachmentRef = attachmentRef;
}

void RenderPass::addUniformBufferBinding(Device &          device,
                                         size_t            size,
                                         size_t            arraycnt,
                                         bool              manage_buffer)
{
	device.uboDescriptorCnt += arraycnt;
	uboBindings.push_back(arraycnt);
	if (manage_buffer) initUniformBuffers(device, size, arraycnt);
}

void RenderPass::addTextureBinding(Device &device, std::vector<InputImage> images)
{
	auto imagecnt = images.size() / device.swapchain.images.size();
	device.combinedImageSamplerDescriptorCnt += imagecnt;
	inputImageBindings.push_back(imagecnt);

	for (auto &img : images)
		inputImages.push_back(img);
}

void RenderPass::setupDescriptorSetLayout(Device &device)
{
	vk::DescriptorSetLayoutBinding uboLayoutBinding;

	std::vector<vk::DescriptorSetLayoutBinding> bindings;
	int totalDescriptors = 0;
	for (int i = 0; i < inputImageBindings.size(); ++i) {
		bindings.emplace_back();
		bindings.back().setBinding(i)
			.setDescriptorType(vk::DescriptorType::eCombinedImageSampler)
			.setDescriptorCount(inputImageBindings[i])
			.setStageFlags(vk::ShaderStageFlagBits::eAllGraphics);

		totalDescriptors += inputImageBindings[i];
	}

	for (int i = 0; i < uboBindings.size(); ++i) {
		bindings.emplace_back();
		bindings.back().setBinding(i + inputImageBindings.size())
			.setDescriptorType(vk::DescriptorType::eUniformBuffer)
			.setDescriptorCount(uboBindings[i])
			.setStageFlags(vk::ShaderStageFlagBits::eAllGraphics);
	}
	if (!bindings.empty()) {
		vk::DescriptorSetLayoutCreateInfo descriptorSetLayoutInfo;
		descriptorSetLayoutInfo.setBindingCount(bindings.size())
		    .setPBindings(bindings.data());

		descriptorSetLayout = device.dev->createDescriptorSetLayoutUnique(
		    descriptorSetLayoutInfo);
	}
}

void RenderPass::setupDescriptorSets(Device &device)
{
	std::vector<vk::DescriptorSetLayout> layouts(device.swapchain.images.size(),
	                                             *descriptorSetLayout);

	vk::DescriptorSetAllocateInfo allocInfo;
	allocInfo.setDescriptorPool(*device.descriptorPool)
	    .setDescriptorSetCount(uint32_t(device.swapchain.images.size()))
	    .setPSetLayouts(layouts.data());

	tfm::printf("Setup DescriptorSets on RenderPass: %s\n", name);
	
	descriptorSets = device.dev->allocateDescriptorSets(allocInfo);

	vk::SamplerCreateInfo samplerInfo;
	samplerInfo.setCompareOp(vk::CompareOp::eAlways)
		.setMipmapMode(vk::SamplerMipmapMode::eLinear)
		.setAddressModeU(vk::SamplerAddressMode::eClampToEdge)
		.setAddressModeV(vk::SamplerAddressMode::eClampToEdge)
		.setAddressModeW(vk::SamplerAddressMode::eClampToEdge)
		.setMaxAnisotropy(1.0f)
		.setMaxLod(1.0f)
		.setBorderColor(vk::BorderColor::eFloatOpaqueWhite);

	inputSamplers.push_back(device.dev->createSamplerUnique(samplerInfo));
	auto sampler = *inputSamplers.back();

	unsigned imageOffset           = 0;
	unsigned descriptorWriteOffset = 0;

	std::vector<vk::WriteDescriptorSet> descriptorWrites(
		(uboBindings.size() + inputImageBindings.size()) * descriptorSets.size());
	std::vector<vk::DescriptorImageInfo> imageInfos(inputImages.size());

	for (size_t i = 0; i < inputImageBindings.size(); ++i) {
		for (size_t k = 0; k < descriptorSets.size(); ++k) {
			auto *imageInfoPtr = &imageInfos[imageOffset];
			for (size_t j = 0; j < inputImageBindings[i]; ++j) {
				imageInfos[imageOffset]
				    .setSampler(sampler)
				    .setImageView(inputImages[imageOffset++].view)
				    .setImageLayout(vk::ImageLayout::eShaderReadOnlyOptimal);
			}
			descriptorWrites[descriptorWriteOffset++]
			    .setDstBinding(i)
			    .setDstSet(descriptorSets[k])
			    .setDescriptorType(vk::DescriptorType::eCombinedImageSampler)
			    .setDescriptorCount(inputImageBindings[i])
			    .setPImageInfo(imageInfoPtr);
		}
	}

	std::vector<vk::DescriptorBufferInfo> bufferInfo(uniformBuffers.size());

	unsigned uboOffset = 0;
	for (size_t i = 0; i < uboBindings.size(); ++i) {
		for (size_t k = 0; k < descriptorSets.size(); ++k) {
			auto *bufferInfoPtr = &bufferInfo[uboOffset];
			for (size_t j = 0; j < uboBindings[i]; ++j) {
				auto &buffer = uniformBuffers[uboOffset];
				bufferInfo[uboOffset++]
				    .setBuffer(buffer.buffer)
				    .setRange(buffer.size);
			}

			descriptorWrites[descriptorWriteOffset++]
			    .setDstSet(descriptorSets[k])
			    .setDstBinding(inputImageBindings.size() + i)
			    .setDescriptorType(vk::DescriptorType::eUniformBuffer)
			    .setDescriptorCount(bufferInfo.size())
			    .setPBufferInfo(bufferInfoPtr);
		}
	}
	device.dev->updateDescriptorSets(
	    descriptorWrites.size(), descriptorWrites.data(), 0, nullptr);
}

void RenderPass::addShader(vk::ShaderStageFlags stage, std::string filepath)
{
	if (stage & vk::ShaderStageFlagBits::eVertex)
		vertexShader = filepath;
	if (stage & vk::ShaderStageFlagBits::eFragment)
		fragmentShader = filepath;
}

void RenderPass::setupGraphicsPipeline(Device &device, bool depth)
{
	setupDescriptorSetLayout(device);
	setupDescriptorSets(device);
	pipeline.init(device.swapchain.details.capabilities, attachmentRefs.size(), depth);
	pipeline.addShader(vk::ShaderStageFlagBits::eVertex, vertexShader);
	pipeline.addShader(vk::ShaderStageFlagBits::eFragment, fragmentShader);

	vk::PipelineLayoutCreateInfo pipelineLayoutInfo;
	pipelineLayoutInfo.setSetLayoutCount(1).setPSetLayouts(
	    &(*descriptorSetLayout));

	pipeline.createPipelineLayout(*device.dev, pipelineLayoutInfo);
	pipeline.createGraphicsPipeline(
	    *device.dev, *renderPass, *pipeline.pipelineLayout);
}

void RenderPass::setupFramebuffers(Device &device)
{
	int swapchainImageCnt = device.swapchain.images.size();
	int attachmentCnt = framebufferOutputs.size() / swapchainImageCnt;

	for (int i = 0; i < swapchainImageCnt; ++i) {
		std::vector<vk::ImageView> attachments;
		for (int j = 0; j < attachmentCnt; ++j) {
			attachments.push_back(framebufferOutputs[j + i * attachmentCnt]);
		}
		if (depthAttachmentIdx > -1)
			attachments.push_back(depthImage.view);

		vk::FramebufferCreateInfo    framebufferInfo;
		framebufferInfo.setAttachmentCount(attachments.size())
		    .setPAttachments(attachments.data())
		    .setRenderPass(*renderPass)
		    .setWidth(width)
		    .setHeight(height)
		    .setLayers(1);

		framebuffers.push_back(
		    device.dev->createFramebufferUnique(framebufferInfo));
	}
}
