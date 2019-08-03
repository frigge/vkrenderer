#pragma once
#include <vector>
#include <optional>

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

enum class ShaderBindingType
{
	UNIFORMBUFFER,
	INPUTATTACHMENT,
	STORAGEIMAGE,
	COMBINED_IMAGE_SAMPLER
};

struct InputImage
{
	std::string   name;
	vk::ImageView view;
};

struct RenderPass
{
	RenderPass() = default;
	RenderPass(Device *device, std::string name);

	//methods
	void init(Device &                   device,
	          uint32_t                   w,
	          uint32_t                   h,
	          std::vector<vk::ImageView> views,
	          bool                       depth);

	void addOutput(vk::Format format, bool present);
	void setDepthAttachment();
	void setupGraphicsPipeline(Device &device, bool depth);
	void setupFramebuffers(Device &device);
	void setDepthImageLayoutTransition(Device &device);
	void setColorImageLayoutTransition(Device &device);
	void setupDescriptorSetLayout(Device &device);
	void setupDescriptorSets(Device &device);
	void initUniformBuffers(Device &device, size_t size, size_t arraycnt);
	void beginRenderPass(vk::CommandBuffer cmd, uint32_t i);
	void endRecordCommandBuffer(vk::CommandBuffer cmd);
	void addUniformBufferBinding(Device &             device,
	                             const UniformBuffer &buffer,
	                             size_t               arraycnt = 1);

	void addTextureBinding(Device &device, std::vector<InputImage> images);

	void addShader(vk::ShaderStageFlags stage, std::string filepath);

	//members
	Device *             device;
	vk::UniqueRenderPass renderPass;
	GraphicsPipeline     pipeline;

	std::string vertexShader;
	std::string fragmentShader;

	std::vector<vk::ImageView> framebufferOutputs;
	DepthImage                 depthImage;

	std::vector<vk::AttachmentDescription> attachments;
	std::vector<vk::AttachmentReference>   attachmentRefs;
	std::vector<vk::UniqueFramebuffer>     framebuffers;
	vk::AttachmentReference                depthAttachmentRef;

	std::vector<vk::DescriptorSet>    descriptorSets;
	vk::UniqueDescriptorSetLayout     descriptorSetLayout;

	std::vector<vk::UniqueSampler>        inputSamplers;
	std::vector<vk::DescriptorBufferInfo> bufferInfo;

	std::vector<InputImage> inputImages;

	std::string name;

	std::vector<size_t> uboBindings;
	std::vector<size_t> inputImageBindings;

	ClearValues clearSettings;

	int8_t depthAttachmentIdx{-1};

	uint32_t width;
	uint32_t height;
};
