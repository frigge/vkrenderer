#pragma once
#include <vector>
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

struct Pass
{
	Pass() {};
	void setupCommandBuffers(Device &device);
	Array<CommandBuffer> commandBuffers;
	bool enabled{true};
};

struct RenderPass : Pass
{
	RenderPass() = default;
	RenderPass(std::string name);

	//methods
	void init(Device &                   device,
	          uint32_t                   w,
	          uint32_t                   h,
	          std::vector<vk::ImageView> views,
	          Array<vk::ImageView>       depth);

	void addOutput(vk::Format format, vk::ImageLayout postLayout);
	void setDepthAttachment(vk::ImageLayout postLayout);
	void setupFramebuffers(Device &device);
	void beginRenderPass(vk::CommandBuffer cmd, uint32_t i);
	void endRenderPass(vk::CommandBuffer cmd);

	vk::CommandBuffer beginSubCommandBuffer(uint32_t  i);

	void execute(vk::CommandBuffer cmd, uint32_t imageIndex);

	//members
	vk::UniqueRenderPass renderPass;

	std::vector<vk::ImageView> framebufferOutputs;
	Array<vk::ImageView>       depthImages;

	std::vector<vk::AttachmentDescription> attachments;
	std::vector<vk::AttachmentReference>   attachmentRefs;

	//TODO split out framebuffer because renderpass itself does not
	//need to be recreated when size changes
	Framebuffer framebuffer;

	vk::AttachmentReference depthAttachmentRef;

	std::string name;

	int8_t depthAttachmentIdx{-1};

	uint32_t width;
	uint32_t height;

	ClearValues                 clearSettings;
	std::vector<vk::ClearValue> clearValues;

	bool isGraphicsPass{false};
};
