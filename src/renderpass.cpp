#include "debug_helper.h"
#include "renderer.h"

#include "renderpass.h"

RenderPass::RenderPass(std::string name)
	: name(name)
{
}

//@EXERCISE_METHOD XX
void RenderPass::init(Device &                   device,
                      uint32_t                   w,
                      uint32_t                   h,
                      std::vector<vk::ImageView> views,
                      Array<vk::ImageView>       depth)
{
	width = w;
	height = h;

	depthImages = depth;

	if (depth.size() > 0) {
		setDepthAttachment();
	}

	// subpasses
	vk::SubpassDescription subpass;
	subpass.setPipelineBindPoint(vk::PipelineBindPoint::eGraphics)
	    .setColorAttachmentCount(attachmentRefs.size())
	    .setPColorAttachments(attachmentRefs.data());

	if (depth.size() > 0)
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

	renderPass = device.dev.createRenderPassUnique(renderPassInfo);

	framebufferOutputs = views;
	setupFramebuffers(device);
	setupCommandBuffers(device);
}

//@EXERCISE_METHOD 06
void Pass::setupCommandBuffers(Device &device)
{
	//Todo add Renderer::MAX_FRAMES_IN_FLIGHT secondary (!) 'commandBuffers'. (i
	//can explain why we need more than one in the next exercise, please remind me)
	//@EXERCISE
	for (uint32_t i = 0; i < Renderer::MAX_FRAMES_IN_FLIGHT; ++i) {
		commandBuffers.add(CommandBuffer(device.dev,
		                                 device.commandPool,
		                                 device.graphicsQueue,
		                                 vk::CommandBufferLevel::eSecondary));
	}
	//<==
}

vk::CommandBuffer RenderPass::beginSubCommandBuffer(uint32_t i)
{
	vk::CommandBufferBeginInfo       beginInfo;
	vk::CommandBufferInheritanceInfo inheritanceInfo;
	// vk::CommandBufferUsageFlags      usageFlags =
	//     vk::CommandBufferUsageFlagBits::eSimultaneousUse;
	vk::CommandBufferUsageFlags      usageFlags = {};
	if (isGraphicsPass) {
		inheritanceInfo.setRenderPass(*renderPass)
		    .setFramebuffer(*framebuffer.fbs[i]);
		usageFlags |= vk::CommandBufferUsageFlagBits::eRenderPassContinue;
	}
	beginInfo.setFlags(usageFlags).setPInheritanceInfo(&inheritanceInfo);
	commandBuffers[i].cmd.reset(vk::CommandBufferResetFlagBits::eReleaseResources);
	commandBuffers[i].begin(beginInfo);
	return commandBuffers[i].cmd;
}

//@EXERCISE_METHOD XX
void RenderPass::beginRenderPass(vk::CommandBuffer cmd, uint32_t i)
{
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
		    .setFramebuffer(*framebuffer.fbs[i])
		    .setRenderArea(vk::Rect2D().setExtent({width, height}))
		    .setClearValueCount(clearValues.size())
		    .setPClearValues(clearValues.data());

		cmd.beginRenderPass(renderPassInfo,
		                    vk::SubpassContents::eSecondaryCommandBuffers);
	}
}

//@EXERCISE_METHOD XX
void RenderPass::endRenderPass(vk::CommandBuffer cmd)
{
	if (isGraphicsPass) { cmd.endRenderPass(); }
}

//@EXERCISE_METHOD 06
void RenderPass::execute(vk::CommandBuffer cmd, uint32_t imageIndex)
{
	if (!enabled) return;
	beginRenderPass(cmd, imageIndex);
	//TODO execute the commands stored in commandBuffers for the current imageIndex
	//@EXERCISE
	cmd.executeCommands(commandBuffers[imageIndex].cmd);
	//<==
	endRenderPass(cmd);
}

//@EXERCISE_METHOD XX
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

	attachments.push_back(attachment);
	if (clearSettings.clear_color) clearValues.emplace_back();
	attachmentRefs.push_back(attachmentRef);
}

//@EXERCISE_METHOD XX
void RenderPass::setDepthAttachment()
{
	vk::AttachmentDescription attachment;
	attachment.setStencilLoadOp(vk::AttachmentLoadOp::eDontCare)
	    .setStencilStoreOp(vk::AttachmentStoreOp::eDontCare)
	    .setFinalLayout(vk::ImageLayout::eDepthStencilAttachmentOptimal)
	    // TODO pass depth image format
	    .setFormat(vk::Format::eD32Sfloat)
	    .setStoreOp(vk::AttachmentStoreOp::eDontCare);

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

	attachments.push_back(attachment);
	clearValues.emplace_back();
	depthAttachmentRef = attachmentRef;
}

//@EXERCISE_METHOD XX
void RenderPass::setupFramebuffers(Device &device)
{
	int swapchainImageCnt = device.swapchain.images.size();
	int attachmentCnt = framebufferOutputs.size() / Renderer::MAX_FRAMES_IN_FLIGHT;

	for (int i = 0; i < swapchainImageCnt; ++i) {
		std::vector<vk::ImageView> attachments;
		for (int j = 0; j < attachmentCnt; ++j) {
			attachments.push_back(framebufferOutputs[j + i * attachmentCnt]);
		}
		if (depthAttachmentIdx > -1)
			attachments.push_back(depthImages[i]);

		vk::FramebufferCreateInfo    framebufferInfo;
		framebufferInfo.setAttachmentCount(attachments.size())
		    .setPAttachments(attachments.data())
		    .setRenderPass(*renderPass)
		    .setWidth(width)
		    .setHeight(height)
		    .setLayers(1);

		framebuffer.fbs.add(
		    device.dev.createFramebufferUnique(framebufferInfo));
	}
}
