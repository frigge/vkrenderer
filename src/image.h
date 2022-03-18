#pragma once
#include "vkallocator.h"
#include "vulkan_include.h"

struct ImageTransition
{
	vk::PipelineStageFlags oldStage;
	vk::PipelineStageFlags newStage;
	vk::AccessFlags        srcAccess;
	vk::AccessFlags        dstAccess;

	vk::ImageLayout oldLayout;
	vk::ImageLayout newLayout;
};

inline ImageTransition defaultTransition()
{
	return ImageTransition{
	    vk::PipelineStageFlagBits::eBottomOfPipe,
	    vk::PipelineStageFlagBits::eAllCommands,
	    vk::AccessFlagBits::eMemoryWrite,
	    vk::AccessFlagBits::eMemoryRead | vk::AccessFlagBits::eMemoryWrite,
	    vk::ImageLayout::eUndefined,
	    vk::ImageLayout::eGeneral};
}

struct Image
{
	Image() = default;

	Image(VmaAllocator         allocator,
	      vk::Device           device,
	      uint32_t             width,
	      uint32_t             height,
	      uint32_t             depth,
	      uint32_t             levels,
	      uint32_t             layers,
	      vk::Format           format,
	      vk::ImageUsageFlags  usage,
	      vk::ImageAspectFlags aspect);

	~Image();

	Image(const Image &other) = delete;
	Image(Image &&other);
	Image &operator=(const Image &other) = delete;

	Image &operator=(Image &&other);

	vk::ImageView       createView(uint32_t baseMipLevel  = 0,
	                               uint32_t mipLevelCount = ~0,
	                               bool     cubemap       = false);
	vk::UniqueImageView createUniqueView(uint32_t baseMipLevel  = 0,
	                                     uint32_t mipLevelCount = ~0,
	                                     bool     cubemap       = false);

	static vk::ImageMemoryBarrier getMemoryBarrier(vk::Image image,
	                                               uint32_t  levels = 1);

	static void memoryBarrier(vk::CommandBuffer      cmd,
	                          vk::ImageMemoryBarrier barrier,
	                          vk::PipelineStageFlags srcStages =
	                              vk::PipelineStageFlagBits::eAllCommands,
	                          vk::PipelineStageFlags dstStages =
	                              vk::PipelineStageFlagBits::eAllCommands);
	
	void copyToBuffer(vk::CommandBuffer cmd, vk::Buffer buffer) const;

	static void setLayout(vk::CommandBuffer cmd,
	                      vk::Image         image,
	                      ImageTransition   transition);
	void        setLayout(vk::CommandBuffer cmd, ImageTransition transition);
	void        setLayout(vk::CommandBuffer cmd, vk::ImageLayout newLayout);
	void setDepthLayout(vk::CommandBuffer cmd, vk::ImageLayout newLayout);
	void destroy();

	void createMipmaps(vk::CommandBuffer &cmd,
	                   vk::Filter         filter,
	                   uint32_t           numLevels);
	void blit(vk::CommandBuffer &cmd, vk::Filter filter, Image & target) const;

	vk::Image     image;
	vk::Device    device;
	VmaAllocator  allocator;
	VmaAllocation allocation;

	vk::Format      format;
	vk::ImageLayout layout{vk::ImageLayout::eUndefined};
	uint32_t        width;
	uint32_t        height;
	uint32_t        depth;
	uint32_t        levels;
	uint32_t        layers;
	bool            cube{false};
};

void copy_image(vk::CommandBuffer cmd,
                Image &           src,
                Image &           dst,
                uint32_t          first_level = 0,
                uint32_t          levels      = ~0u);
