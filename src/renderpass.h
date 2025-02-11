#pragma once
#include <functional>

#include "context.h"
#include "buffer.h"

struct Attachment
{
	vk::AttachmentDescription desc;
	vk::AttachmentReference   ref;
};

enum class ClearValueType
{
	DontCare,
	Load,
	Clear
};

struct ClearValues
{
	glm::vec4      color{0};
	float          depth{1};
	uint32_t       stencil{0};
	bool           clear_color{false};
	ClearValueType clear_depth{ClearValueType::DontCare};
};

struct Framebuffer
{
	Array<vk::UniqueFramebuffer> fbs;
};

struct Renderer;

struct Pass
{
	Pass() {};
	void setupCommandBuffers(VulkanDevice &device);

	CommandBuffer &getCommandBuffer();
	void invalidate();

	Array<CommandBuffer> commandBuffers;
	uint32_t             currentCommandBufferIdx{0};
	bool                 enabled{true};
};

struct RenderPass : Pass
{
	RenderPass() = default;
	RenderPass(std::string name, bool graphics, Renderer *renderer_);

	//methods
	void init(VulkanDevice &             device,
	          uint32_t             w,
	          uint32_t             h,
	          Array<vk::ImageView> views,
	          Array<vk::ImageView> depth);

	void addOutput(vk::Format format, vk::ImageLayout postLayout);
	void setDepthAttachment(vk::ImageLayout postLayout);
	void setupFramebuffers(VulkanDevice &device);
	bool beginRenderPass(vk::CommandBuffer cmd);
	void endRenderPass(vk::CommandBuffer cmd);

	vk::CommandBuffer beginSubCommandBuffer();

	void execute(vk::CommandBuffer cmd);

	//members
	vk::UniqueRenderPass renderPass;

	Array<vk::ImageView> framebufferOutputs;
	Array<vk::ImageView> depthImages;

	Array<vk::AttachmentDescription> attachments;
	Array<vk::AttachmentReference>   attachmentRefs;

	//TODO split out framebuffer because renderpass itself does not
	//need to be recreated when size changes
	Framebuffer framebuffer;

	vk::AttachmentReference depthAttachmentRef;

	std::string name;

	int8_t depthAttachmentIdx{-1};

	Renderer *renderer;

	uint32_t width;
	uint32_t height;
	uint32_t layers{1};

	ClearValues           clearSettings;
	Array<vk::ClearValue> clearValues;

	bool     isGraphicsPass{false};
	uint32_t swapchain_idx = ~0u;
};
