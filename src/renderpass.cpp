#include "debug_helper.h"
#include "renderpass.h"

RenderPass::RenderPass(std::string name)
	: name(name)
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
		depthImage = Image(device.vma_allocator,
		                   *device.dev,
		                   width,
		                   height,
		                   1,
		                   1,
		                   vk::Format::eD32Sfloat,
		                   vk::ImageUsageFlagBits::eDepthStencilAttachment,
		                   vk::ImageAspectFlagBits::eDepth);
		device.setDepthImageLayoutTransition(depthImage.image);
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
	setupCommandBuffers(device);
}

void RenderPass::setupCommandBuffers(Device &device)
{
	vk::CommandBufferAllocateInfo allocInfo;
	allocInfo.setCommandBufferCount(uint32_t(device.swapchain.images.size()))
	    .setCommandPool(*device.commandPool)
	    .setLevel(vk::CommandBufferLevel::eSecondary);
	commandBuffers = device.dev->allocateCommandBuffersUnique(allocInfo);
}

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
		    .setFramebuffer(*framebuffers[i])
		    .setRenderArea(vk::Rect2D().setExtent({width, height}))
		    .setClearValueCount(clearValues.size())
		    .setPClearValues(clearValues.data());

		cmd.beginRenderPass(renderPassInfo,
		                    vk::SubpassContents::eSecondaryCommandBuffers);
	}
}

void RenderPass::endRenderPass(vk::CommandBuffer cmd)
{
	if (isGraphicsPass) { cmd.endRenderPass(); }
}

void RenderPass::execute(vk::CommandBuffer cmd, uint32_t imageIndex)
{
	beginRenderPass(cmd, imageIndex);
	cmd.executeCommands(*commandBuffers[imageIndex]);
	endRenderPass(cmd);
}

void RenderPass::addOutput(vk::Format format, bool present)
{
	vk::ImageLayout layout = vk::ImageLayout::ePresentSrcKHR;
	if (!present) layout = vk::ImageLayout::eShaderReadOnlyOptimal;

	vk::AttachmentDescription attachment;
	attachment.setStencilLoadOp(vk::AttachmentLoadOp::eDontCare)
	    .setLoadOp(clearSettings.clear ? vk::AttachmentLoadOp::eClear
	                                   : vk::AttachmentLoadOp::eDontCare)
	    .setStencilStoreOp(vk::AttachmentStoreOp::eDontCare)
	    .setFinalLayout(layout)
	    .setFormat(format);

	vk::AttachmentReference attachmentRef;
	attachmentRef.setAttachment(attachments.size())
	    .setLayout(vk::ImageLayout::eColorAttachmentOptimal);

	attachments.push_back(attachment);
	if (clearSettings.clear) clearValues.emplace_back();
	attachmentRefs.push_back(attachmentRef);
}

void RenderPass::setDepthAttachment()
{
	vk::AttachmentDescription attachment;
	attachment.setStencilLoadOp(vk::AttachmentLoadOp::eDontCare)
	    .setLoadOp(clearSettings.clear ? vk::AttachmentLoadOp::eClear
	                                   : vk::AttachmentLoadOp::eDontCare)
	    .setStencilStoreOp(vk::AttachmentStoreOp::eDontCare)
	    .setFinalLayout(vk::ImageLayout::eDepthStencilAttachmentOptimal)
	    .setFormat(vk::Format::eD32Sfloat)
	    .setStoreOp(vk::AttachmentStoreOp::eDontCare);

	vk::AttachmentReference attachmentRef;
	depthAttachmentIdx = attachments.size();
	attachmentRef.setAttachment(depthAttachmentIdx)
	    .setLayout(vk::ImageLayout::eDepthStencilAttachmentOptimal);

	attachments.push_back(attachment);
	if (clearSettings.clear) clearValues.emplace_back();
	depthAttachmentRef = attachmentRef;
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
