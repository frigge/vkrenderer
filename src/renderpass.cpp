#include "debug_helper.h"
#include "renderpass.h"

RenderPass::RenderPass(Device *device, std::string name)
	: device(device), name(name)
{
	++device->descriptorSetCnt;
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
	setupGraphicsPipeline(device, depth);
}

void RenderPass::beginRenderPass(vk::CommandBuffer cmd, ClearValues clearSettings, uint32_t i)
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
	pipeline.bind(cmd, width, height);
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

void RenderPass::addConstant(uint32_t size)
{
	pipeline.addConstant(size);
}

void RenderPass::addUniformBufferBinding(Device &                      device,
                                         const std::vector<BufferRef> &buffers)
{
	pipeline.addUniformBufferBinding(device, buffers);
}

void RenderPass::addTextureBinding(Device &device, std::vector<vk::ImageView> images)
{
	pipeline.addTextureBinding(device, images);
}

void RenderPass::addShaderByteCode(vk::ShaderStageFlagBits stage,
                                   std::vector<uint32_t>   byteCode)
{
	pipeline.addShader(stage, byteCode);
}

void RenderPass::setupGraphicsPipeline(Device &device, bool depth)
{
	pipeline.init(device, *renderPass, attachmentRefs.size(), width, height, depth);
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
