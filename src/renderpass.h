#pragma once
#include <vector>

#include "pipeline.h"
#include "context.h"
#include "buffer.h"

struct Attachment
{
	vk::AttachmentDescription desc;
	vk::AttachmentReference   ref;
};

struct RenderPass
{
	//methods
	void init(Device &device, uint32_t w, uint32_t h);
	void addColorAttachment(Attachment attachment);
	void setDepthAttachment(Attachment attachment);
	void setupGraphicsPipeline(Device &device);
	void setupFramebuffers(Device &device);
	void setDepthImageLayoutTransition(Device &device);

	//members
	vk::UniqueRenderPass     renderPass;
	GraphicsPipeline         pipeline;

	std::vector<vk::ImageView> framebufferOutputs;
	DepthImage                 depthImage;

	std::vector<vk::AttachmentDescription> attachments;
	std::vector<vk::AttachmentReference>   attachmentRefs;
	std::vector<vk::UniqueFramebuffer>     framebuffers;
	vk::AttachmentReference                depthAttachmentRef;

	int8_t                                 depthAttachmentIdx{-1};

	uint32_t width;
	uint32_t height;
};
