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
	setupGraphicsPipeline(device);

	if (depth)
		device.setDepthImageLayoutTransition(depthImage.image);
}

void RenderPass::initUniformBuffers(Device &device, size_t size)
{
	for (size_t i = 0; i < device.swapchain.images.size(); ++i) {
		uniformBuffers.emplace_back(device.allocator, size);
	}
}

void RenderPass::setupCommandBuffers(Device &ctx)
{
	vk::CommandBufferAllocateInfo allocInfo;
	allocInfo.setCommandBufferCount(uint32_t(ctx.swapchain.images.size()))
	    .setCommandPool(*ctx.commandPool)
	    .setLevel(vk::CommandBufferLevel::ePrimary);
	commandBuffers = ctx.dev->allocateCommandBuffersUnique(allocInfo);
}

vk::CommandBuffer RenderPass::beginRecordCommandBuffer(uint32_t i)
{
	auto cmd = *commandBuffers[i];
	cmd.begin({vk::CommandBufferUsageFlagBits::eSimultaneousUse});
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

	return cmd;
}

void RenderPass::endRecordCommandBuffer(vk::CommandBuffer cmd)
{
	cmd.endRenderPass();
	cmd.end();
}

void RenderPass::addOutput(vk::Format format, bool present)
{
	vk::ImageLayout layout = vk::ImageLayout::ePresentSrcKHR;
	if (!present)
		layout = vk::ImageLayout::eColorAttachmentOptimal;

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

void RenderPass::addInput(InputImage img)
{
	inputImages.push_back(img);
}

void RenderPass::addShaderBinding(Device &device, ShaderBindingType type, size_t size)
{
	switch(type) {
	case ShaderBindingType::UNIFORMBUFFER:
		++device.uboDescriptorCnt;
		++uboBindings;
		initUniformBuffers(device, size);
		break;
	case ShaderBindingType::INPUTATTACHMENT:
		break;
	case ShaderBindingType::COMBINED_IMAGE_SAMPLER:
		++device.combinedImageSamplerDescriptorCnt;
		++inputImageBindings;
		break;
	}
}

void RenderPass::setupDescriptorSetLayout(Device &device)
{
	vk::DescriptorSetLayoutBinding uboLayoutBinding;

	std::vector<vk::DescriptorSetLayoutBinding> bindings;
	for (int i = 0; i < inputImageBindings; ++i) {
		bindings.emplace_back();
		bindings.back().setBinding(i)
			.setDescriptorType(vk::DescriptorType::eCombinedImageSampler)
			.setDescriptorCount(1)
			.setStageFlags(vk::ShaderStageFlagBits::eAllGraphics);
	}

	for (int i = 0; i < uboBindings; ++i) {
		bindings.emplace_back();
		bindings.back().setBinding(i + inputImageBindings)
			.setDescriptorType(vk::DescriptorType::eUniformBuffer)
			.setDescriptorCount(1)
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

	std::vector<vk::WriteDescriptorSet> descriptorWrites(inputImages.size() +
	                                                     uniformBuffers.size());
	vk::SamplerCreateInfo               samplerInfo;
	samplerInfo.setCompareOp(vk::CompareOp::eAlways)
		.setMipmapMode(vk::SamplerMipmapMode::eLinear)
		.setAddressModeU(vk::SamplerAddressMode::eClampToEdge)
		.setAddressModeV(vk::SamplerAddressMode::eClampToEdge)
		.setAddressModeW(vk::SamplerAddressMode::eClampToEdge)
		.setMaxAnisotropy(1.0f)
		.setMaxLod(1.0f)
		.setBorderColor(vk::BorderColor::eFloatOpaqueWhite);

	auto sampler = device.dev->createSampler(samplerInfo);
	std::vector<vk::DescriptorImageInfo> imageInfos(inputImages.size());
	inputSamplers.push_back(sampler);
	for (size_t i = 0; i < inputImages.size(); ++i) {
		imageInfos[i].setSampler(sampler)
		    .setImageView(inputImages[i].view)
			.setImageLayout(vk::ImageLayout::eShaderReadOnlyOptimal);

		assert(inputImages[i].view);

		descriptorWrites[i]
			.setDstBinding(i % inputImageBindings)
		    .setDstSet(descriptorSets[i / inputImageBindings])
		    .setDescriptorType(vk::DescriptorType::eCombinedImageSampler)
		    .setDescriptorCount(1)
		    .setPImageInfo(&imageInfos.back());
	}

	for (size_t i = 0; i < uniformBuffers.size(); ++i) {
		vk::DescriptorBufferInfo bufferInfo;
		bufferInfo.setBuffer(uniformBuffers[i].buffer)
		    .setRange(uniformBuffers[i].size);

		descriptorWrites[inputImages.size() + i].setDstSet(descriptorSets[i / uboBindings])
			.setDstBinding(inputImageBindings + (i % uboBindings))
		    .setDescriptorType(vk::DescriptorType::eUniformBuffer)
		    .setDescriptorCount(1)
		    .setPBufferInfo(&bufferInfo);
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

void RenderPass::setupGraphicsPipeline(Device &device)
{
	setupDescriptorSetLayout(device);
	setupDescriptorSets(device);
	pipeline.init(device.swapchain.details.capabilities, attachmentRefs.size());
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

	for (int i = 0; i < swapchainImageCnt; ++i) {
		std::vector<vk::ImageView> attachments;
		for (int j = 0; j < framebufferOutputs.size() / swapchainImageCnt; ++j) {
			attachments.push_back(framebufferOutputs[j]);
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

void RenderPass::draw(Device &ctx, uint32_t imageIndex)
{
	vk::SubmitInfo         submitInfo;
	vk::PipelineStageFlags waitStages =
	    vk::PipelineStageFlagBits::eColorAttachmentOutput;

	submitInfo.setCommandBufferCount(1)
	    .setPCommandBuffers(&(*commandBuffers[imageIndex]))
	    .setWaitSemaphoreCount(1)
	    .setPWaitSemaphores(&(*ctx.imageAvailableSemaphore[ctx.currentFrame]))
	    .setPWaitDstStageMask(&waitStages)
	    .setSignalSemaphoreCount(1)
	    .setPSignalSemaphores(
	        &(*ctx.renderFinishedSemaphore[ctx.currentFrame]));

	ctx.submitDraw(submitInfo);
}
