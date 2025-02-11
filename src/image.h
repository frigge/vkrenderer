#pragma once
#include "ordered_hashmap.h"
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

struct ImageViewDesc
{
	uint32_t mipRangeStart   = 0u;
	uint32_t mipRangeEnd     = ~0u;
	uint32_t layerRangeStart = 0u;
	uint32_t layerRangeEnd   = ~0u;
	bool     cubemap         = false;
	bool     texture         = false;
};

inline bool operator==(const ImageViewDesc &lhs, const ImageViewDesc &rhs)
{
	return lhs.mipRangeStart == rhs.mipRangeStart &&
	       lhs.mipRangeEnd == rhs.mipRangeEnd &&
	       lhs.layerRangeStart == rhs.layerRangeStart &&
	       lhs.layerRangeEnd == rhs.layerRangeEnd && lhs.cubemap == rhs.cubemap;
}

struct BlitImageInfo
{
	vk::Image       img;
	vk::ImageLayout layout;
	uint32_t        width;
	uint32_t        height;
	uint32_t        depth;
	vk::Offset3D    offset = {0, 0, 0};
	float           scale  = 1;
};

namespace frg_hash {
template<>
struct hash<ImageViewDesc>
{
	static uint32_t compute_hash(const ImageViewDesc &desc)
	{
		uint32_t hash = 0u;
		hash ^= frg_hash::hash<uint32_t>::compute_hash(desc.mipRangeStart);
		hash ^= frg_hash::hash<uint32_t>::compute_hash(desc.mipRangeEnd);
		hash ^= frg_hash::hash<uint32_t>::compute_hash(desc.layerRangeStart);
		hash ^= frg_hash::hash<uint32_t>::compute_hash(desc.layerRangeEnd);
		hash ^= frg_hash::hash<uint8_t>::compute_hash((uint8_t)desc.cubemap);
		return hash;
	}
};
}

// TODO work on the vulkan abstraction
// the goal here should be to be able to construct a simple rendering pipeline
// without having to use the render graph or raw vulkan commands the rendergraph
// itself would ideally use this abstraction as well bonus points if this
// enables us to be a bit more dynamic as well
struct ImageRef
{
    //meta info, because  vulkan doesn't store this for us
	vk::Format          format;
	vk::ImageLayout     layout{vk::ImageLayout::eUndefined};
	vk::ImageUsageFlags usage;
	uint32_t            width;
	uint32_t            height;
	uint32_t            depth;
	uint32_t            levels;
	uint32_t            layers;
	bool                cube{false};
};

struct Image;
template<typename Allocator>
struct set_image_allocation_helper
{
	static void set(Allocator allocator, VkImageCreateInfo &info, Image &image);
};

template<typename Allocator>
struct set_image_allocation_helper<Allocator const &>
{
	static void set(Allocator const   &allocator,
	                VkImageCreateInfo &info,
	                Image             &image)
	{
		static_assert(false, "const Allocator makes no sense");
	}
};

struct Image
{
	Image() = default;

	template<typename Allocator>
	Image(Allocator            allocator,
	      vk::Device           device,
	      uint32_t             width,
	      uint32_t             height,
	      uint32_t             depth,
	      uint32_t             levels,
	      uint32_t             layers,
	      vk::Format           format,
	      vk::ImageUsageFlags  usage,
	      vk::ImageAspectFlags aspect) :
    device(device),
    format(format),
    width(width),
    height(height),
    depth(depth),
    levels(levels),
    layers(layers),
    usage(usage)
{
	assert((VkFlags)format);

	vk::ImageCreateInfo info;
	info.setImageType(
	        depth > 1 ? vk::ImageType::e3D
	                  : (width > 1 ? vk::ImageType::e2D : vk::ImageType::e1D))
	    .setMipLevels(levels)
	    .setArrayLayers(layers)
	    .setFormat(format)
	    .setInitialLayout(layout)
	    .setUsage(usage)
	    .setSharingMode(vk::SharingMode::eExclusive)
	    .extent.setWidth(width)
	    .setHeight(height)
	    .setDepth(depth);

	set_image_allocation_helper<Allocator>::set(allocator, info, *this);
}

	~Image();

	Image(const Image &other) = delete;
	Image(Image &&other);
	Image &operator=(const Image &other) = delete;

	Image &operator=(Image &&other);

	vk::ImageView getView(ImageViewDesc desc = ImageViewDesc());
	void          clearView(ImageViewDesc desc);
	void          clearViews();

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

	void blit(vk::CommandBuffer &cmd,
	          vk::Filter         filter,
	          BlitImageInfo      info) const;
	void blit(vk::CommandBuffer &cmd,
	          vk::Filter         filter,
	          Image             &target,
	          BlitImageInfo      info) const;
	void blit(vk::CommandBuffer &cmd, vk::Filter filter, Image &target) const;

	void clearImage(vk::CommandBuffer &cmd);

	ordered_hashmap<ImageViewDesc, vk::ImageView> views;

	vk::Image                     image;
	vk::Device                    device;
	CudaAccessibleImageAllocation cuda_accessible_allocation{nullptr};
	VmaImageAllocation            vma_allocation;

	vk::Format          format;
	vk::ImageLayout     layout{vk::ImageLayout::eUndefined};
	vk::ImageUsageFlags usage;
	uint32_t            width;
	uint32_t            height;
	uint32_t            depth;
	uint32_t            levels;
	uint32_t            layers;
	bool                cube{false};
};

void copy_image(vk::CommandBuffer cmd,
                Image &           src,
                Image &           dst,
                uint32_t          first_level = 0,
                uint32_t          levels      = ~0u);
