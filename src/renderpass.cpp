#include "debug_helper.h"
#include "renderpass.h"

void RenderPass::init(Device &device, uint32_t w, uint32_t h)
{
	width = w;
	height = h;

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

	depthImage = DepthImage(device.allocator, *device.dev, width, height);

	setupFramebuffers(device);
	setupGraphicsPipeline(device);

	setDepthImageLayoutTransition(device);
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

void RenderPass::addColorAttachment(Attachment attachment)
{
	attachments.push_back(attachment.desc);
	attachmentRefs.push_back(attachment.ref);
}

void RenderPass::setDepthAttachment(Attachment attachment)
{
	if (depthAttachmentIdx != -1) {
		attachments[depthAttachmentIdx] = attachment.desc;
	}
	depthAttachmentIdx = attachments.size();

	attachments.push_back(attachment.desc);
	depthAttachmentRef = attachment.ref;
}

void RenderPass::setupGraphicsPipeline(Device &device)
{
	pipeline.init(device.swapchain.details.capabilities);
	pipeline.addShader(vk::ShaderStageFlagBits::eVertex, "shaders/test.vert.spv");
	pipeline.addShader(vk::ShaderStageFlagBits::eFragment,
	                 "shaders/test.frag.spv");

	vk::PipelineLayoutCreateInfo pipelineLayoutInfo;
	pipelineLayoutInfo.setSetLayoutCount(1).setPSetLayouts(
	    &(*device.descriptorSetLayout));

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
