#pragma once
#include "vkallocator.h"
#include "vulkan_include.h"

struct Image;
template<typename Allocation>
struct set_image_allocation_helper
{
	static void set(Allocation allocation, Image &img);
};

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

	template<typename Allocation>
	Image(Allocation &&        allocation,
	      vk::Device           device,
	      uint32_t             width,
	      uint32_t             height,
	      uint32_t             depth,
	      uint32_t             levels,
	      vk::Format           format,
	      vk::ImageUsageFlags  usage,
	      vk::ImageAspectFlags aspect) :
	    device(device),
	    width(width),
	    height(height),
	    depth(depth),
	    levels(levels),
	    format(format)
	{
		assert((VkFlags)format);

		vk::ImageCreateInfo info;
		info.setImageType(depth > 1 ? vk::ImageType::e3D : vk::ImageType::e2D)
		    .setMipLevels(levels)
		    .setArrayLayers(1)
		    .setFormat(format)
		    .setInitialLayout(layout)
		    .setUsage(usage)
		    .setSharingMode(vk::SharingMode::eExclusive)
		    .extent.setWidth(width)
		    .setHeight(height)
		    .setDepth(depth);

		allocation.allocate(info, GPUVisible::flags, &image);
		set_image_allocation_helper<Allocation>::set(
		    std::forward<Allocation>(allocation), *this);
	}

	~Image();

	Image(const Image &other) = delete;
	Image(Image &&other);
	Image &operator=(const Image &other) = delete;

	Image &operator=(Image &&other);

	vk::ImageView       createView(uint32_t baseMipLevel  = 0,
	                               uint32_t mipLevelCount = ~0);
	vk::UniqueImageView createUniqueView(uint32_t baseMipLevel  = 0,
	                                     uint32_t mipLevelCount = ~0);

	static vk::ImageMemoryBarrier getMemoryBarrier(vk::Image image,
	                                               uint32_t  levels = 1);

	static void memoryBarrier(vk::CommandBuffer      cmd,
	                          vk::ImageMemoryBarrier barrier,
	                          vk::PipelineStageFlags srcStages,
	                          vk::PipelineStageFlags dstStages);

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
	void blit(vk::CommandBuffer &cmd, vk::Filter filter, Image &target) const;

	vk::Image  image;
	vk::Device device;

	VmaImageAllocation            vma_allocation{nullptr};
	CudaAccessibleImageAllocation cuda_visible_allocation{nullptr};

	vk::Format      format;
	vk::ImageLayout layout{vk::ImageLayout::eUndefined};
	uint32_t        width;
	uint32_t        height;
	uint32_t        depth;
	uint32_t        levels;
};
