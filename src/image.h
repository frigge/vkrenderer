#pragma once
#include "vulkan_include.h"
#include "vkallocator.h"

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
	return ImageTransition{vk::PipelineStageFlagBits::eTopOfPipe,
	                       vk::PipelineStageFlagBits::eColorAttachmentOutput,
	                       {},
	                       vk::AccessFlagBits::eColorAttachmentRead |
	                           vk::AccessFlagBits::eColorAttachmentWrite,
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
	      vk::Format           format,
	      vk::ImageUsageFlags  usage,
	      vk::ImageAspectFlags aspect) :
	    device(device),
	    allocator(allocator),

	    width(width),
	    height(height),
		depth(depth),
	    levels(levels)
	{
		assert((VkFlags)format);

		auto imageType     = vk::ImageType::e2D;
		auto imageViewType = vk::ImageViewType::e2D;
		if (depth > 1) {
			imageType     = vk::ImageType::e3D;
			imageViewType = vk::ImageViewType::e3D;
		}
		info.setImageType(imageType)
		    .setMipLevels(levels)
		    .setArrayLayers(1)
		    .setFormat(format)
		    .setInitialLayout(layout)
		    .setUsage(usage)
		    .setSharingMode(vk::SharingMode::eExclusive)
		    .extent.setWidth(width)
		    .setHeight(height)
		    .setDepth(depth);

		VmaAllocationCreateInfo createInfo = {};
		createInfo.requiredFlags           = GPUVisible::flags;

		VmaAllocationInfo allocInfo = {};

		auto res = vmaCreateImage(allocator,
		                          reinterpret_cast<VkImageCreateInfo *>(&info),
		                          &createInfo,
		                          reinterpret_cast<VkImage *>(&image),
		                          &allocation,
		                          &allocInfo);

		if (res != VK_SUCCESS) dbout(vk::to_string(vk::Result(res)));

		vk::ImageViewCreateInfo viewInfo;
		viewInfo.setImage(image)
		    .setViewType(imageViewType)
		    .setFormat(format)
		    .setSubresourceRange({aspect, 0, 1, 0, 1});

		if (format == vk::Format::eR32Sfloat) {
			viewInfo.components.r = vk::ComponentSwizzle::eR;
			viewInfo.components.g = vk::ComponentSwizzle::eR;
			viewInfo.components.b = vk::ComponentSwizzle::eR;
			viewInfo.components.a = vk::ComponentSwizzle::eR;
		}

		view = device.createImageView(viewInfo);
	}

	~Image()
	{
		if (image) destroy();
	}

	Image(const Image &other) = delete;
	Image(Image &&other) :
	    info{other.info},
	    image{other.image},
	    view{std::move(other.view)},
	    device{other.device},
	    allocator{other.allocator},
	    allocation{other.allocation},

		layout{other.layout},
	    width{other.width},
	    height{other.height},
	    depth{other.depth},
	    levels{other.levels}
	{
		other.image = nullptr;
	}

	Image &operator=(const Image &other) = delete;
	Image &operator                      =(Image &&other)
	{
		info        = other.info;
		image       = other.image;
		other.image = nullptr;
		view        = other.view;
		device      = other.device;
		allocator   = other.allocator;
		allocation  = other.allocation;

		layout      = other.layout;
		width       = other.width;
		height      = other.height;
		depth       = other.depth;
		levels      = other.levels;
		return *this;
	}

	static vk::ImageMemoryBarrier getMemoryBarrier(vk::Image image,
	                                               uint32_t  levels = 1)
	{
		vk::ImageMemoryBarrier barrier;
		barrier.setSrcQueueFamilyIndex(VK_QUEUE_FAMILY_IGNORED)
		    .setDstQueueFamilyIndex(VK_QUEUE_FAMILY_IGNORED)
		    .setImage(image)
		    .setSubresourceRange(
		        {vk::ImageAspectFlagBits::eColor, 0, levels, 0, 1});

		return barrier;
	}

	void memoryBarrier(vk::CommandBuffer      cmd,
	                   vk::ImageMemoryBarrier barrier,
	                   vk::PipelineStageFlags srcStages,
	                   vk::PipelineStageFlags dstStages)
	{
		cmd.pipelineBarrier(srcStages, dstStages, {}, {}, {}, {barrier});
	}

	void setLayout(vk::CommandBuffer cmd, ImageTransition transition)
	{
		auto barrier = getMemoryBarrier(image, levels);
		barrier.setOldLayout(transition.oldLayout)
		    .setNewLayout(transition.newLayout)
		    .setDstAccessMask(transition.dstAccess);
		// .setSrcAccessMask(transition.srcAccess);

		using StageFlags = vk::PipelineStageFlagBits;
		memoryBarrier(cmd, barrier, transition.oldStage, transition.newStage);

		layout = transition.newLayout;
	}

	void setLayout(vk::CommandBuffer cmd, vk::ImageLayout newLayout)
	{
		auto transition = defaultTransition();
		transition.newLayout = newLayout;
		setLayout(cmd, transition);
	}

	void setDepthLayout(vk::CommandBuffer cmd, vk::ImageLayout newLayout)
	{
		auto barrier = getMemoryBarrier(image, levels);
		ImageTransition transition{
		    vk::PipelineStageFlagBits::eTopOfPipe,
		    vk::PipelineStageFlagBits::eEarlyFragmentTests,
		    {},
		    vk::AccessFlagBits::eDepthStencilAttachmentRead |
		        vk::AccessFlagBits::eDepthStencilAttachmentWrite};

		barrier.setOldLayout(layout)
		    .setNewLayout(newLayout)
		    .setDstAccessMask(transition.dstAccess)
		    .setSrcAccessMask(transition.srcAccess);

		barrier.setSubresourceRange(
		    {vk::ImageAspectFlagBits::eDepth, 0, 1, 0, 1});

		using StageFlags = vk::PipelineStageFlagBits;
		memoryBarrier(cmd, barrier, transition.oldStage, transition.newStage);

		layout = transition.newLayout;
	}

	void destroy()
	{
		device.destroyImageView(view);
		vmaDestroyImage(allocator, image, allocation);
		image = nullptr;
	}


	vk::ImageCreateInfo info;

	vk::Image           image;
	vk::ImageView       view;
	vk::Device          device;
	VmaAllocator        allocator;
	VmaAllocation       allocation;

	vk::ImageLayout     layout{vk::ImageLayout::eUndefined};
	uint32_t            width;
	uint32_t            height;
	uint32_t            depth;
	uint32_t            levels;
};

