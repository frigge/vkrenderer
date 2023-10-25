#include "image.h"
#include "debug_helper.h"

Image::Image(VmaAllocator         allocator,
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
    allocator(allocator),
    format(format),
    width(width),
    height(height),
    depth(depth),
    levels(levels),
    layers(layers)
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
}

Image::~Image()
{
	clearViews();
	if (image) destroy();
}

Image::Image(Image &&other) :
    format{other.format},
    image{other.image},
    device{other.device},
    allocator{other.allocator},
    allocation{other.allocation},

    layout{other.layout},
    width{other.width},
    height{other.height},
    depth{other.depth},
    levels{other.levels},
    layers{other.layers}
{
	other.image = nullptr;
}

Image &Image::operator=(Image &&other)
{
	format      = other.format;
	image       = other.image;
	other.image = nullptr;
	device      = other.device;
	allocator   = other.allocator;
	allocation  = other.allocation;

	layout = other.layout;
	width  = other.width;
	height = other.height;
	depth  = other.depth;
	levels = other.levels;
	layers = other.layers;
	return *this;
}

VkImageViewCreateInfo createImageViewInfo(const Image  &image,
                                          ImageViewDesc desc)
{
	if (desc.mipRangeStart >= image.levels) {
		fprintf(
		    stderr,
		    "ERROR: mip range start greater than number of mip levels in this "
		    "image (%i >= %i)\n",
		    desc.mipRangeStart,
		    image.levels);

		assert(false);
		exit(EXIT_FAILURE);
	}
	if (desc.layerRangeStart >= image.layers) {
		fprintf(
		    stderr,
		    "ERROR: array range start greater than number of layers in this "
		    "image (%i >= %i)\n",
		    desc.layerRangeStart,
		    image.layers);

		assert(false);
		exit(EXIT_FAILURE);
	}

	desc.mipRangeEnd   = std::min(desc.mipRangeEnd, image.levels);
	desc.layerRangeEnd = std::min(desc.layerRangeEnd, image.layers);

	uint32_t levels_ = desc.mipRangeEnd - desc.mipRangeStart;
	uint32_t layers_ = desc.layerRangeEnd - desc.layerRangeStart;

	vk::ImageViewCreateInfo viewInfo;
	vk::ImageViewType       viewType =
        image.depth > 1 ? vk::ImageViewType::e3D
	                          : (image.height > 1 ? vk::ImageViewType::e2D
	                                              : vk::ImageViewType::e1D);

	if (desc.cubemap) {
		if (layers_ % 6 != 0) {
			fprintf(stderr,
			        "ERROR: cube maps must have an integer multiple of 6 "
			        "layers, this one has %u",
			        layers_);
			assert(false);
			exit(EXIT_FAILURE);
		}
		if (layers_ > 6) {
			viewType = vk::ImageViewType::eCubeArray;
		} else {
			viewType = vk::ImageViewType::eCube;
		}
	} else if (layers_ > 1) {
		viewType = vk::ImageViewType::e2DArray;
		if (image.width == 1) { viewType = vk::ImageViewType::e1DArray; }
	}

	viewInfo.setImage(image.image)
	    .setViewType(viewType)
	    .setFormat(image.format);
	viewInfo.subresourceRange.baseMipLevel = desc.mipRangeStart;
	viewInfo.subresourceRange.levelCount =
	    desc.mipRangeEnd - desc.mipRangeStart;

	viewInfo.subresourceRange.baseArrayLayer = desc.layerRangeStart;
	viewInfo.subresourceRange.layerCount =
	    desc.layerRangeEnd - desc.layerRangeStart;

	// this doesn't cover all possible cases, but seems sufficient for now.
	switch (image.format) {
	case vk::Format::eD32Sfloat:
		viewInfo.subresourceRange.aspectMask = vk::ImageAspectFlagBits::eDepth;
		break;
	default:
		viewInfo.subresourceRange.aspectMask = vk::ImageAspectFlagBits::eColor;
	}

	return (VkImageViewCreateInfo)viewInfo;
}

vk::ImageView Image::getView(ImageViewDesc desc)
{
	vk::ImageView view;
	if (views.contains(desc)) {
		view = views.get(desc);
	} else {
		VkImageViewCreateInfo info = createImageViewInfo(*this, desc);
		vkCreateImageView(device, &info, nullptr, (VkImageView *)&view);
		views.insert(desc, view);
	}
	return view;
}

void Image::clearView(ImageViewDesc desc)
{
	if (views.contains(desc)) {
		device.destroyImageView(views.get(desc));
		views.remove(desc);
	}
}

void Image::clearViews()
{
	for (auto &view : views.list) {
		device.destroyImageView(view);
		views.clear();
	}
}

vk::ImageMemoryBarrier Image::getMemoryBarrier(vk::Image image, uint32_t levels)
{
	vk::ImageMemoryBarrier barrier;
	barrier.setSrcQueueFamilyIndex(VK_QUEUE_FAMILY_IGNORED)
	    .setDstQueueFamilyIndex(VK_QUEUE_FAMILY_IGNORED)
	    .setImage(image)
	    .setSubresourceRange(
	        {vk::ImageAspectFlagBits::eColor, 0, levels, 0, 1});

	return barrier;
}

void Image::copyToBuffer(vk::CommandBuffer cmd, vk::Buffer buffer) const
{
	auto barrier      = Image::getMemoryBarrier(image, 1);
	barrier.oldLayout = vk::ImageLayout::eGeneral;
	barrier.newLayout = vk::ImageLayout::eTransferSrcOptimal;
	memoryBarrier(cmd, barrier);
	vk::BufferImageCopy region;
	region.setImageExtent({width, height, depth});
	region.imageSubresource.setAspectMask(vk::ImageAspectFlagBits::eColor)
	    .setLayerCount(1);
	cmd.copyImageToBuffer(
	    image, vk::ImageLayout::eTransferSrcOptimal, buffer, {region});
	barrier.oldLayout = vk::ImageLayout::eTransferSrcOptimal;
	barrier.newLayout = vk::ImageLayout::eGeneral;
	memoryBarrier(cmd, barrier);
}

void Image::memoryBarrier(vk::CommandBuffer      cmd,
                          vk::ImageMemoryBarrier barrier,
                          vk::PipelineStageFlags srcStages,
                          vk::PipelineStageFlags dstStages)
{
	assert(barrier.newLayout != vk::ImageLayout::eUndefined);
	cmd.pipelineBarrier(vk::PipelineStageFlagBits::eAllCommands,
	                    vk::PipelineStageFlagBits::eAllCommands,
	                    {},
	                    {},
	                    {},
	                    {barrier});
}

void Image::setLayout(vk::CommandBuffer cmd,
                      vk::Image         image,
                      ImageTransition   transition)
{
	auto barrier = getMemoryBarrier(image, 1);
	barrier.setOldLayout(transition.oldLayout)
	    .setNewLayout(transition.newLayout)
	    .setDstAccessMask(transition.dstAccess)
	    .setSrcAccessMask(transition.srcAccess);

	using StageFlags = vk::PipelineStageFlagBits;
	memoryBarrier(cmd, barrier, transition.oldStage, transition.newStage);
}

void Image::setLayout(vk::CommandBuffer cmd, ImageTransition transition)
{
	auto barrier = getMemoryBarrier(image, levels);
	barrier.setOldLayout(transition.oldLayout)
	    .setNewLayout(transition.newLayout)
	    .setDstAccessMask(transition.dstAccess)
	    .setSrcAccessMask(transition.srcAccess);

	using StageFlags = vk::PipelineStageFlagBits;
	memoryBarrier(cmd, barrier, transition.oldStage, transition.newStage);

	layout = transition.newLayout;
}

void Image::setLayout(vk::CommandBuffer cmd, vk::ImageLayout newLayout)
{
	auto transition      = defaultTransition();
	transition.newLayout = newLayout;
	setLayout(cmd, transition);
}

void Image::setDepthLayout(vk::CommandBuffer cmd, vk::ImageLayout newLayout)
{
	auto            barrier = getMemoryBarrier(image, levels);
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

	barrier.setSubresourceRange({vk::ImageAspectFlagBits::eDepth, 0, 1, 0, 1});

	using StageFlags = vk::PipelineStageFlagBits;
	memoryBarrier(cmd, barrier, transition.oldStage, transition.newStage);

	layout = transition.newLayout;
}

void Image::destroy()
{
	vmaDestroyImage(allocator, image, allocation);
	image = nullptr;
}

void Image::createMipmaps(vk::CommandBuffer &cmd,
                          vk::Filter         filter,
                          uint32_t           numLevels)
{
	if (numLevels == 1) return;

	auto barrier      = Image::getMemoryBarrier(image, levels);
	barrier.oldLayout = layout;
	barrier.newLayout = vk::ImageLayout::eTransferDstOptimal;

	uint32_t mipWidth  = width;
	uint32_t mipHeight = height;

	vk::ImageBlit blit;
	blit.srcOffsets[0] = vk::Offset3D{0, 0, 0};

	blit.srcSubresource.aspectMask = vk::ImageAspectFlagBits::eColor;
	blit.dstSubresource.aspectMask = vk::ImageAspectFlagBits::eColor;

	blit.srcSubresource.mipLevel       = 0;
	blit.srcSubresource.baseArrayLayer = 0;
	blit.srcSubresource.layerCount     = 1;
	blit.dstOffsets[0]                 = vk::Offset3D{0, 0, 0};
	blit.dstSubresource.baseArrayLayer = 0;
	blit.dstSubresource.layerCount     = 1;

	Image::memoryBarrier(cmd,
	                     barrier,
	                     vk::PipelineStageFlagBits::eAllCommands,
	                     vk::PipelineStageFlagBits::eAllCommands);

	barrier.subresourceRange.levelCount = 1;

	for (uint32_t i = 1; i < numLevels; i++) {
		barrier.subresourceRange.baseMipLevel = i - 1;
		barrier.oldLayout     = vk::ImageLayout::eTransferDstOptimal;
		barrier.newLayout     = vk::ImageLayout::eTransferSrcOptimal;
		barrier.srcAccessMask = vk::AccessFlagBits::eTransferWrite;
		barrier.dstAccessMask = vk::AccessFlagBits::eTransferRead;

		Image::memoryBarrier(cmd,
		                     barrier,
		                     vk::PipelineStageFlagBits::eTransfer,
		                     vk::PipelineStageFlagBits::eTransfer);

		blit.srcSubresource.mipLevel = i - 1;
		blit.srcOffsets[1] =
		    vk::Offset3D{int32_t(mipWidth), int32_t(mipHeight), 1};

		blit.dstSubresource.mipLevel = i;

		mipWidth  = mipWidth >> 1;
		mipHeight = mipHeight >> 1;

		blit.dstOffsets[1] = vk::Offset3D{
		    std::max(int32_t(mipWidth), 1), std::max(int32_t(mipHeight), 1), 1};
		cmd.blitImage(image,
		              vk::ImageLayout::eTransferSrcOptimal,
		              image,
		              vk::ImageLayout::eTransferDstOptimal,
		              {blit},
		              filter);

		barrier.oldLayout     = vk::ImageLayout::eTransferSrcOptimal;
		barrier.newLayout     = layout;
		barrier.srcAccessMask = vk::AccessFlagBits::eTransferRead;
		barrier.dstAccessMask = vk::AccessFlagBits::eMemoryRead;

		Image::memoryBarrier(cmd,
		                     barrier,
		                     vk::PipelineStageFlagBits::eTransfer,
		                     vk::PipelineStageFlagBits::eAllCommands);
	}
	barrier.subresourceRange.baseMipLevel = levels - 1;
	barrier.oldLayout     = vk::ImageLayout::eTransferDstOptimal;
	barrier.newLayout     = layout;
	barrier.srcAccessMask = vk::AccessFlagBits::eTransferWrite;
	barrier.dstAccessMask = vk::AccessFlagBits::eMemoryRead;

	Image::memoryBarrier(cmd,
	                     barrier,
	                     vk::PipelineStageFlagBits::eAllCommands,
	                     vk::PipelineStageFlagBits::eAllCommands);
}

void Image::blit(vk::CommandBuffer &cmd, vk::Filter filter, BlitImageInfo info) const
{
	auto srcBarrier      = Image::getMemoryBarrier(image, 1);
	srcBarrier.oldLayout = layout;
	srcBarrier.newLayout = vk::ImageLayout::eTransferSrcOptimal;

	auto dstBarrier      = Image::getMemoryBarrier(info.img, 1);
	dstBarrier.oldLayout = info.layout;
	dstBarrier.newLayout = vk::ImageLayout::eTransferDstOptimal;



	vk::ImageBlit blit;

	blit.srcOffsets[0] = vk::Offset3D{0, 0, 0};
	blit.srcOffsets[1] = vk::Offset3D{static_cast<int32_t>(width),
	                                  static_cast<int32_t>(height),
	                                  static_cast<int32_t>(depth)};

	blit.srcSubresource.aspectMask     = vk::ImageAspectFlagBits::eColor;
	blit.srcSubresource.baseArrayLayer = 0;
	blit.srcSubresource.layerCount     = 1;
	blit.srcSubresource.mipLevel       = 0;

	blit.dstOffsets[0] = vk::Offset3D{0, 0, 0};
	blit.dstOffsets[1] = vk::Offset3D{static_cast<int32_t>(info.width),
	                                  static_cast<int32_t>(info.height),
	                                  static_cast<int32_t>(info.depth)};

	blit.dstSubresource.aspectMask     = vk::ImageAspectFlagBits::eColor;
	blit.dstSubresource.baseArrayLayer = 0;
	blit.dstSubresource.layerCount     = 1;
	blit.dstSubresource.mipLevel       = 0;

	switch (info.mode) {
	case BlitMode::CROP: {
		if (width < info.width) {
			blit.dstOffsets[1].setX(static_cast<int32_t>(width));
		} else {
			blit.srcOffsets[1].setX(static_cast<int32_t>(info.width));
		}
		if (height < info.height) {
			blit.dstOffsets[1].setY(static_cast<int32_t>(height));
		} else {
			blit.srcOffsets[1].setY(static_cast<int32_t>(info.height));
		}
		if (depth < info.depth) {
			blit.dstOffsets[1].setZ(static_cast<int32_t>(depth));
		} else {
			blit.srcOffsets[1].setZ(static_cast<int32_t>(info.depth));
		}
		break;
	}
	case BlitMode::CROP_CENTER: {
		uint32_t half;
		if (width < info.width) {
			half = (info.width - width) / 2;
			blit.dstOffsets[0].setX(static_cast<int32_t>(half));
			blit.dstOffsets[1].setX(static_cast<int32_t>(half + width));
		} else {
			half = (width - info.width) / 2;
			blit.srcOffsets[0].setX(static_cast<int32_t>(half));
			blit.srcOffsets[1].setX(static_cast<int32_t>(half + info.width));
		}
		if (height < info.height) {
			half = (info.height - height) / 2;
			blit.dstOffsets[0].setY(static_cast<int32_t>(half));
			blit.dstOffsets[1].setY(static_cast<int32_t>(half + height));
		} else {
			half = (height - info.height) / 2;
			blit.srcOffsets[0].setY(static_cast<int32_t>(half));
			blit.srcOffsets[1].setY(static_cast<int32_t>(half + info.height));
		}
		if (depth < info.depth) {
			half = (info.depth - depth) / 2;
			blit.dstOffsets[0].setZ(static_cast<int32_t>(half));
			blit.dstOffsets[1].setZ(static_cast<int32_t>(half + width));
		} else {
			half = (depth - info.depth) / 2;
			blit.srcOffsets[0].setZ(static_cast<int32_t>(half));
			blit.srcOffsets[1].setZ(static_cast<int32_t>(half + info.depth));
		}
		break;
	}
	}

	Image::memoryBarrier(cmd,
	                     srcBarrier,
	                     vk::PipelineStageFlagBits::eAllCommands,
	                     vk::PipelineStageFlagBits::eAllCommands);
	Image::memoryBarrier(cmd,
	                     dstBarrier,
	                     vk::PipelineStageFlagBits::eAllCommands,
	                     vk::PipelineStageFlagBits::eAllCommands);

	cmd.blitImage(image,
	              vk::ImageLayout::eTransferSrcOptimal,
	              info.img,
	              vk::ImageLayout::eTransferDstOptimal,
	              {blit},
	              filter);

	srcBarrier.oldLayout = vk::ImageLayout::eTransferSrcOptimal;
	srcBarrier.newLayout = layout;

	dstBarrier.oldLayout = vk::ImageLayout::eTransferDstOptimal;
	dstBarrier.newLayout = info.layout;

	Image::memoryBarrier(cmd,
	                     srcBarrier,
	                     vk::PipelineStageFlagBits::eAllCommands,
	                     vk::PipelineStageFlagBits::eAllCommands);

	Image::memoryBarrier(cmd,
	                     dstBarrier,
	                     vk::PipelineStageFlagBits::eAllCommands,
	                     vk::PipelineStageFlagBits::eAllCommands);
}

void Image::blit(vk::CommandBuffer &cmd,
                 vk::Filter         filter,
                 Image             &target,
                 BlitMode           mode) const
{
	blit(cmd,
	     filter,
	     {target.image,
	      target.layout,
	      target.width,
	      target.height,
	      target.depth,
	      mode});
}

void Image::blit(vk::CommandBuffer &cmd, vk::Filter filter, Image &target) const
{
	blit(cmd,
	     filter,
	     {target.image,
	      target.layout,
	      target.width,
	      target.height,
	      target.depth});
}

void Image::clearImage(vk::CommandBuffer &cmd)
{
	vk::ClearColorValue color(0, 0, 0, 1);

	cmd.clearColorImage(image,
	                    layout,
	                    color,
	                    {vk::ImageSubresourceRange( vk::ImageAspectFlagBits::eColor, 0, levels, 0, layers)});
}

void copy_image(vk::CommandBuffer cmd,
                Image            &src,
                Image            &dst,
                uint32_t          first_level,
                uint32_t          levels)
{
	using StageFlags  = vk::PipelineStageFlagBits;
	using AccessFlags = vk::AccessFlagBits;

	levels = std::min(dst.levels, std::min(src.levels, levels));
	assert(src.width == dst.width && src.height == dst.height &&
	       src.depth == dst.depth);

	auto srcBarrier = Image::getMemoryBarrier(src.image, 1);
	srcBarrier.setSrcAccessMask(AccessFlags::eMemoryWrite)
	    .setDstAccessMask(AccessFlags::eTransferRead)
	    .setOldLayout(src.layout)
	    .setNewLayout(vk::ImageLayout::eTransferSrcOptimal);

	cmd.pipelineBarrier(StageFlags::eAllCommands,
	                    StageFlags::eTransfer,
	                    {},
	                    {},
	                    {},
	                    {srcBarrier});

	auto dstBarrier = Image::getMemoryBarrier(dst.image, levels);
	dstBarrier
	    .setSrcAccessMask(AccessFlags::eMemoryWrite | AccessFlags::eMemoryRead)
	    .setDstAccessMask(AccessFlags::eTransferWrite)
	    .setOldLayout(vk::ImageLayout::eUndefined)
	    .setNewLayout(vk::ImageLayout::eTransferDstOptimal);

	cmd.pipelineBarrier(StageFlags::eAllCommands,
	                    StageFlags::eTransfer,
	                    {},
	                    {},
	                    {},
	                    {dstBarrier});

	Array<vk::ImageCopy> region;
	region.resize(levels);
	for (int i = 0; i < levels; ++i) {
		region[i].setExtent({(dst.width >> i), (dst.height >> i), 1});
		region[i]
		    .srcSubresource.setLayerCount(1)
		    .setAspectMask(vk::ImageAspectFlagBits::eColor)
		    .setMipLevel(i);
		region[i]
		    .dstSubresource.setLayerCount(1)
		    .setAspectMask(vk::ImageAspectFlagBits::eColor)
		    .setMipLevel(i);
	}
	cmd.copyImage(src.image,
	              vk::ImageLayout::eTransferSrcOptimal,
	              dst.image,
	              vk::ImageLayout::eTransferDstOptimal,
	              levels,
	              region.begin());

	srcBarrier.setOldLayout(vk::ImageLayout::eTransferSrcOptimal)
	    .setNewLayout(src.layout)
	    .setSrcAccessMask(AccessFlags::eTransferWrite)
	    .setDstAccessMask(AccessFlags::eShaderRead);

	cmd.pipelineBarrier(StageFlags::eTransfer,
	                    StageFlags::eAllCommands,
	                    {},
	                    {},
	                    {},
	                    {srcBarrier});

	dstBarrier.setSrcAccessMask(AccessFlags::eTransferWrite)
	    .setDstAccessMask(AccessFlags::eShaderRead)
	    .setOldLayout(vk::ImageLayout::eTransferDstOptimal)
	    .setNewLayout(dst.layout);

	cmd.pipelineBarrier(StageFlags::eTransfer,
	                    StageFlags::eAllCommands,
	                    {},
	                    {},
	                    {},
	                    {dstBarrier});
}
