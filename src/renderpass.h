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

struct ClearValues
{
	glm::vec4 color{0};
	float     depth{1};
	uint32_t  stencil{0};
};

struct RenderPass
{
	//methods
	void init(Device &                   device,
	          uint32_t                   w,
	          uint32_t                   h,
	          std::vector<vk::ImageView> views,
	          bool                       depth);

	void addColorAttachment(vk::Format format);
	void setDepthAttachment();
	void setupGraphicsPipeline(Device &device);
	void setupFramebuffers(Device &device);
	void setDepthImageLayoutTransition(Device &device);
	void setColorImageLayoutTransition(Device &device);
	void setupDescriptorSetLayout(Device &device);
	void setupDescriptorSets(Device &device);
	void initUniformBuffers(Device &device, size_t size);
	void setupCommandBuffers(Device &ctx);
	vk::CommandBuffer beginRecordCommandBuffer(uint32_t i);
	void endRecordCommandBuffer(vk::CommandBuffer cmd);

	//members
	vk::UniqueRenderPass renderPass;
	GraphicsPipeline     pipeline;

	std::vector<vk::ImageView> framebufferOutputs;
	DepthImage                 depthImage;

	std::vector<vk::AttachmentDescription> attachments;
	std::vector<vk::AttachmentReference>   attachmentRefs;
	std::vector<vk::UniqueFramebuffer>     framebuffers;
	vk::AttachmentReference                depthAttachmentRef;

	vk::DescriptorSetLayoutCreateInfo descriptorSetLayoutInfo;
	vk::DescriptorSetLayoutBinding    uboLayoutBinding;
	std::vector<vk::DescriptorSet>    descriptorSets;
	vk::UniqueDescriptorSetLayout     descriptorSetLayout;

	std::vector<UniformBuffer> uniformBuffers;
	std::vector<vk::UniqueCommandBuffer> commandBuffers;

	ClearValues clearSettings;

	int8_t depthAttachmentIdx{-1};

	uint32_t width;
	uint32_t height;
};
