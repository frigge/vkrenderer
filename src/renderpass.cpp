#include <algorithm>

#include "debug_helper.h"
#include "renderer.h"

#include "renderpass.h"

RenderPass::RenderPass(std::string name, bool graphics, Renderer *renderer_)
	: name(name), isGraphicsPass(graphics), renderer(renderer_)
{
}

void RenderPass::init(Device &             device,
                      uint32_t             w,
                      uint32_t             h,
                      Array<vk::ImageView> views,
                      Array<vk::ImageView> depth)
{
	width = w;
	height = h;
	setupCommandBuffers(device);

	if(!isGraphicsPass) return;

	depthImages = depth;

	// subpasses
	vk::SubpassDescription subpass;
	subpass.setPipelineBindPoint(vk::PipelineBindPoint::eGraphics)
	    .setColorAttachmentCount(attachmentRefs.size())
	    .setPColorAttachments(attachmentRefs.begin());

	if (depth.size() > 0)
	    subpass.setPDepthStencilAttachment(&depthAttachmentRef);

	vk::SubpassDependency dependencies[2];
	dependencies[0].setSrcSubpass(VK_SUBPASS_EXTERNAL)
	    .setDstSubpass(0)
	    .setSrcStageMask(vk::PipelineStageFlagBits::eColorAttachmentOutput)
	    .setDstStageMask(vk::PipelineStageFlagBits::eColorAttachmentOutput)
	    .setDstAccessMask(vk::AccessFlagBits::eColorAttachmentRead |
	                      vk::AccessFlagBits::eColorAttachmentWrite);

	dependencies[1]
	    .setDstSubpass(0)
	    .setSrcSubpass(0)
		.setDependencyFlags(vk::DependencyFlagBits::eByRegion)
	    .setSrcStageMask(vk::PipelineStageFlagBits::eColorAttachmentOutput)
	    .setDstStageMask(vk::PipelineStageFlagBits::eColorAttachmentOutput)
	    .setSrcAccessMask(vk::AccessFlagBits::eColorAttachmentRead |
	                      vk::AccessFlagBits::eColorAttachmentWrite)
	    .setDstAccessMask(vk::AccessFlagBits::eColorAttachmentRead |
	                      vk::AccessFlagBits::eColorAttachmentWrite);

	vk::RenderPassCreateInfo renderPassInfo;
	renderPassInfo.setAttachmentCount(attachments.size())
	    .setPAttachments(attachments.begin())
	    .setSubpassCount(1)
	    .setPSubpasses(&subpass)
	    .setDependencyCount(sizeof(dependencies) /
	                        sizeof(vk::SubpassDependency))
	    .setPDependencies(dependencies);

	renderPass = device.dev.createRenderPassUnique(renderPassInfo).value;

	framebufferOutputs = views;
	setupFramebuffers(device);
}

void Pass::setupCommandBuffers(Device &device)
{
	for (uint32_t i = 0; i < Renderer::MAX_FRAMES_IN_FLIGHT; ++i) {
		commandBuffers.add(CommandBuffer(device.dev,
		                                 device.commandPool,
		                                 device.graphicsQueue,
		                                 vk::CommandBufferLevel::eSecondary));
	}
}

void Pass::invalidate()
{
	if (!commandBuffers[currentCommandBufferIdx].initialized) return;

	currentCommandBufferIdx =
	    (currentCommandBufferIdx + 1) % commandBuffers.size();

	auto &cmd = commandBuffers[currentCommandBufferIdx];

	cmd.reset();
}

CommandBuffer &Pass::getCommandBuffer()
{
	return commandBuffers[currentCommandBufferIdx];
}

vk::CommandBuffer RenderPass::beginSubCommandBuffer()
{
	vk::CommandBufferBeginInfo       beginInfo;
	vk::CommandBufferInheritanceInfo inheritanceInfo;
	vk::CommandBufferUsageFlags      usageFlags =
	    vk::CommandBufferUsageFlagBits::eSimultaneousUse;
	if (isGraphicsPass) {
		inheritanceInfo.setRenderPass(*renderPass)
		    .setFramebuffer(*framebuffer.fbs[renderer->currentSwapchainImages[0] %
		                                     framebuffer.fbs.size()]);
		usageFlags |= vk::CommandBufferUsageFlagBits::eRenderPassContinue;
	}
	beginInfo.setFlags(usageFlags).setPInheritanceInfo(&inheritanceInfo);

	CommandBuffer &cmd = getCommandBuffer();
	cmd.begin(beginInfo);
	return cmd.cmd;
}

bool RenderPass::beginRenderPass(vk::CommandBuffer cmd)
{
	if (!enabled || !getCommandBuffer().initialized)
		return false;

	if (isGraphicsPass) {
		vk::RenderPassBeginInfo renderPassInfo;
		auto                    col = clearSettings.color;
		for (auto &cv : clearValues) {
			cv.color.setFloat32({col.r, col.g, col.b, col.a});
		}

		if (depthAttachmentIdx > 0)
			clearValues[depthAttachmentIdx].setDepthStencil(
			    {clearSettings.depth, clearSettings.stencil});

		renderPassInfo.setRenderPass(*renderPass)
		    .setFramebuffer(*framebuffer.fbs[renderer->currentSwapchainImages[0] %
		                                     framebuffer.fbs.size()])
		    .setRenderArea(vk::Rect2D().setExtent({width, height}))
		    .setClearValueCount(clearValues.size())
		    .setPClearValues(clearValues.begin());

		cmd.beginRenderPass(renderPassInfo,
		                    vk::SubpassContents::eSecondaryCommandBuffers);
	}
	return true;
}

void RenderPass::endRenderPass(vk::CommandBuffer cmd)
{
	if (isGraphicsPass) { cmd.endRenderPass(); }
}

void RenderPass::execute(vk::CommandBuffer cmd)
{
	if (!beginRenderPass(cmd)) return;
	cmd.executeCommands(commandBuffers[currentCommandBufferIdx].cmd);
	endRenderPass(cmd);
}

void RenderPass::addOutput(vk::Format format, vk::ImageLayout postLayout)
{
	vk::AttachmentDescription attachment;
	attachment.setStencilLoadOp(vk::AttachmentLoadOp::eDontCare)
	    .setLoadOp(clearSettings.clear_color ? vk::AttachmentLoadOp::eClear
	                                         : vk::AttachmentLoadOp::eDontCare)
	    .setStencilStoreOp(vk::AttachmentStoreOp::eDontCare)
	    .setFinalLayout(postLayout)
	    .setFormat(format);

	vk::AttachmentReference attachmentRef;
	attachmentRef.setAttachment(attachments.size())
	    .setLayout(vk::ImageLayout::eColorAttachmentOptimal);

	attachments.add(attachment);
	if (clearSettings.clear_color) clearValues.add({});
	attachmentRefs.add(attachmentRef);
}

void RenderPass::setDepthAttachment(vk::ImageLayout postLayout)
{
	vk::AttachmentDescription attachment;
	attachment.setStencilLoadOp(vk::AttachmentLoadOp::eDontCare)
	    .setStencilStoreOp(vk::AttachmentStoreOp::eDontCare)
	    .setFinalLayout(postLayout)
	    // TODO pass depth image format
	    .setFormat(vk::Format::eD32Sfloat)
	    .setStoreOp(vk::AttachmentStoreOp::eStore);

	switch (clearSettings.clear_depth) {
	case ClearValueType::DontCare:
	    attachment.setLoadOp(vk::AttachmentLoadOp::eDontCare);
		break;
	case ClearValueType::Load:
	    attachment.setLoadOp(vk::AttachmentLoadOp::eLoad);
		break;
	case ClearValueType::Clear:
	    attachment.setLoadOp(vk::AttachmentLoadOp::eClear);
		break;
	}

	vk::AttachmentReference attachmentRef;
	depthAttachmentIdx = attachments.size();
	attachmentRef.setAttachment(depthAttachmentIdx)
	    .setLayout(vk::ImageLayout::eDepthStencilAttachmentOptimal);

	attachments.add(attachment);
	clearValues.add({});
	depthAttachmentRef = attachmentRef;
}

void RenderPass::setupFramebuffers(Device &device)
{
	// int numNeededFrameBufferes = Renderer::MAX_FRAMES_IN_FLIGHT;
	int numNeededFrameBufferes = 1;
	// TODO does this need to happen to all swapchains? KARL
	// yes.. now with right swapchain 
	if (swapchain_idx != ~0u) numNeededFrameBufferes = device.swapchains[swapchain_idx].images.size();
	int attachmentCnt = framebufferOutputs.size() / numNeededFrameBufferes;

	for (int i = 0; i < numNeededFrameBufferes; ++i) {
		Array<vk::ImageView> attachments;
		for (int j = 0; j < attachmentCnt; ++j) {
			attachments.add(framebufferOutputs[j + i * attachmentCnt]);
		}
		if (depthAttachmentIdx > -1)
			attachments.add(depthImages[i]);

		assert(layers < 2048);
		assert(width < ~0u);
		assert(height < ~0u);

		vk::FramebufferCreateInfo framebufferInfo;
		framebufferInfo.setAttachmentCount(attachments.size())
		    .setPAttachments(attachments.begin())
		    .setRenderPass(*renderPass)
		    .setWidth(width)
		    .setHeight(height)
		    .setLayers(layers);

		framebuffer.fbs.add(
		    device.dev.createFramebufferUnique(framebufferInfo).value);
	}
}
