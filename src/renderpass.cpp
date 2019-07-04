#include "debug_helper.h"
#include "renderpass.h"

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
	    .setPColorAttachments(attachmentRefs.data())
	    .setPDepthStencilAttachment(&depthAttachmentRef);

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

	setDepthImageLayoutTransition(device);
}

void RenderPass::initUniformBuffers(Device &device, size_t size)
{
	for (size_t i = 0; i < device.swapchain.images.size(); ++i) {
		uniformBuffers.emplace_back(device.allocator, size);
	}
}

void RenderPass::setDepthImageLayoutTransition(Device &device)
{
	OneShotCommandBuffer cmd{
	    *device.dev, *device.commandPool, device.graphicsQueue};
	vk::ImageMemoryBarrier barrier;
	barrier.setOldLayout(vk::ImageLayout::eUndefined)
	    .setNewLayout(vk::ImageLayout::eDepthStencilAttachmentOptimal)
	    .setSrcQueueFamilyIndex(VK_QUEUE_FAMILY_IGNORED)
	    .setDstQueueFamilyIndex(VK_QUEUE_FAMILY_IGNORED)
	    .setImage(depthImage.image)
	    .setSubresourceRange({vk::ImageAspectFlagBits::eDepth, 0, 1, 0, 1})
	    .setDstAccessMask(vk::AccessFlagBits::eDepthStencilAttachmentRead |
	                      vk::AccessFlagBits::eDepthStencilAttachmentWrite);
	cmd.cmd.pipelineBarrier(vk::PipelineStageFlagBits::eTopOfPipe,
	                        vk::PipelineStageFlagBits::eEarlyFragmentTests,
	                        {},
	                        0,
	                        nullptr,
	                        0,
	                        nullptr,
	                        1,
	                        &barrier);
}

void RenderPass::setColorImageLayoutTransition(Device &device)
{
	OneShotCommandBuffer cmd{
	    *device.dev, *device.commandPool, device.graphicsQueue};
	vk::ImageMemoryBarrier barrier;
	barrier.setOldLayout(vk::ImageLayout::eUndefined)
	    .setNewLayout(vk::ImageLayout::eColorAttachmentOptimal)
	    .setSrcQueueFamilyIndex(VK_QUEUE_FAMILY_IGNORED)
	    .setDstQueueFamilyIndex(VK_QUEUE_FAMILY_IGNORED)
	    .setImage(depthImage.image)
	    .setSubresourceRange({vk::ImageAspectFlagBits::eDepth, 0, 1, 0, 1})
	    .setDstAccessMask(vk::AccessFlagBits::eColorAttachmentRead |
	                      vk::AccessFlagBits::eColorAttachmentWrite);
	cmd.cmd.pipelineBarrier(vk::PipelineStageFlagBits::eTopOfPipe,
	                        vk::PipelineStageFlagBits::eColorAttachmentOutput,
	                        {},
	                        0,
	                        nullptr,
	                        0,
	                        nullptr,
	                        1,
	                        &barrier);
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

void RenderPass::addColorAttachment(vk::Format format)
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

void RenderPass::setupDescriptorSetLayout(Device &device)
{
	uboLayoutBinding.setBinding(0)
	    .setDescriptorType(vk::DescriptorType::eUniformBuffer)
	    .setDescriptorCount(1)
	    .setStageFlags(vk::ShaderStageFlagBits::eAllGraphics);

	descriptorSetLayoutInfo.setBindingCount(1).setPBindings(&uboLayoutBinding);

	descriptorSetLayout =
	    device.dev->createDescriptorSetLayoutUnique(descriptorSetLayoutInfo);
}

void RenderPass::setupDescriptorSets(Device &device)
{
	std::vector<vk::DescriptorSetLayout> layouts(device.swapchain.images.size(),
	                                             *descriptorSetLayout);

	vk::DescriptorSetAllocateInfo allocInfo;
	allocInfo.setDescriptorPool(*device.descriptorPool)
	    .setDescriptorSetCount(uint32_t(device.swapchain.images.size()))
	    .setPSetLayouts(layouts.data());

	descriptorSets = device.dev->allocateDescriptorSets(allocInfo);

	for (size_t i = 0; i < uniformBuffers.size(); ++i) {
		vk::DescriptorBufferInfo bufferInfo;
		bufferInfo.setBuffer(uniformBuffers[i].buffer)
		    .setRange(uniformBuffers[i].size);

		vk::WriteDescriptorSet descriptorWrite;
		descriptorWrite.setDstSet(descriptorSets[i])
		    .setDescriptorType(vk::DescriptorType::eUniformBuffer)
		    .setDescriptorCount(1)
		    .setPBufferInfo(&bufferInfo);

		device.dev->updateDescriptorSets(1, &descriptorWrite, 0, nullptr);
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
		std::array<vk::ImageView, 2> attachments = {img, depthImage.view};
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
