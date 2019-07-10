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

	setDepthImageLayoutTransition(device, depthImage.image);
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
	std::array<vk::ClearValue, 2> clearValues = {};
	auto col = clearSettings.color;
	clearValues[0].color.setFloat32({col.r, col.g, col.b, col.a});
	clearValues[1].setDepthStencil({clearSettings.depth, clearSettings.stencil});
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

void RenderPass::addOutput(vk::Format format)
{
	vk::AttachmentDescription attachment;
	attachment.setStencilLoadOp(vk::AttachmentLoadOp::eDontCare)
	    .setLoadOp(vk::AttachmentLoadOp::eClear)
	    .setStencilStoreOp(vk::AttachmentStoreOp::eDontCare)
	    .setFinalLayout(vk::ImageLayout::ePresentSrcKHR)
	    .setFormat(format);

	vk::AttachmentReference attachmentRef;
	attachmentRef.setAttachment(0).setLayout(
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
	attachmentRef.setAttachment(1).setLayout(
	    vk::ImageLayout::eDepthStencilAttachmentOptimal);

	if (depthAttachmentIdx != -1) {
		attachments[depthAttachmentIdx] = attachment;
	}
	depthAttachmentIdx = attachments.size();

	attachments.push_back(attachment);
	depthAttachmentRef = attachmentRef;
}

void RenderPass::addInput(vk::ImageView img)
{
	inputImages.push_back(img);
}

void RenderPass::addShaderBinding(Device &device, ShaderBindingType type, size_t size)
{
	switch(type) {
	case ShaderBindingType::UNIFORMBUFFER:
		initUniformBuffers(device, size);
		++device.uboDescriptorCnt;
		++uboBindings;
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
	if (uboBindings > 0) {
		bindings.emplace_back();
		bindings.back().setBinding(bindings.size() - 1)
			.setDescriptorType(vk::DescriptorType::eUniformBuffer)
			.setDescriptorCount(uboBindings)
			.setStageFlags(vk::ShaderStageFlagBits::eAllGraphics);
	}
	if (inputImageBindings > 0) {
		bindings.emplace_back();
		bindings.back().setBinding(bindings.size() - 1)
			.setDescriptorType(vk::DescriptorType::eCombinedImageSampler)
			.setDescriptorCount(inputImageBindings)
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

	for (size_t i = 0; i < inputImages.size(); ++i) {
		vk::SamplerCreateInfo samplerInfo;
		inputSamplers.push_back(device.dev->createSamplerUnique(samplerInfo));

		vk::DescriptorImageInfo imageInfo;
		imageInfo.setSampler(*inputSamplers.back())
		    .setImageView(inputImages[i]);

		vk::WriteDescriptorSet imageDescriptorWrite;
		imageDescriptorWrite.setDstSet(descriptorSets[i])
		    .setDescriptorType(vk::DescriptorType::eCombinedImageSampler)
		    .setDescriptorCount(1)
		    .setPImageInfo(&imageInfo);

		device.dev->updateDescriptorSets(1, &imageDescriptorWrite, 0, nullptr);
	}

	for (size_t i = 0; i < uniformBuffers.size(); ++i) {
		vk::DescriptorBufferInfo bufferInfo;
		bufferInfo.setBuffer(uniformBuffers[i].buffer)
		    .setRange(uniformBuffers[i].size);

		vk::WriteDescriptorSet bufferDescriptorWrite;
		bufferDescriptorWrite.setDstSet(descriptorSets[i])
		    .setDescriptorType(vk::DescriptorType::eUniformBuffer)
		    .setDescriptorCount(1)
		    .setPBufferInfo(&bufferInfo);

		device.dev->updateDescriptorSets(1, &bufferDescriptorWrite, 0, nullptr);
	}
}

void RenderPass::setupGraphicsPipeline(Device &device)
{
	setupDescriptorSetLayout(device);
	setupDescriptorSets(device);
	pipeline.init(device.swapchain.details.capabilities);
	pipeline.addShader(vk::ShaderStageFlagBits::eVertex, "shaders/test.vert.spv");
	pipeline.addShader(vk::ShaderStageFlagBits::eFragment,
	                 "shaders/test.frag.spv");

	vk::PipelineLayoutCreateInfo pipelineLayoutInfo;
	pipelineLayoutInfo.setSetLayoutCount(1).setPSetLayouts(
	    &(*descriptorSetLayout));

	pipeline.createPipelineLayout(*device.dev, pipelineLayoutInfo);
	pipeline.createGraphicsPipeline(
	    *device.dev, *renderPass, *pipeline.pipelineLayout);
}

void RenderPass::setupFramebuffers(Device &device)
{
	for (auto &img : framebufferOutputs) {
		std::vector<vk::ImageView> attachments;
		attachments.push_back(img);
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

	ctx.submitDraw(submitInfo, imageIndex);
}
