#pragma once
#include <vulkan/vulkan.hpp>
#include <vk_mem_alloc.h>
#include "debug_helper.h"

struct HostVisible
{
	static const VkFlags flags = VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT |
	                             VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;
};

struct GPUVisible
{
	static const VkFlags flags = VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT;
};

struct BufferRef
{
	vk::Buffer buffer;
	size_t     size;
};

template<class Visibility>
struct GPUBuffer
{
	vk::BufferCreateInfo   info;
	BufferRef              buffer;
	VmaAllocator           allocator;
	VmaAllocation          allocation;

	GPUBuffer() = default;

	GPUBuffer(VmaAllocator allocator, size_t size, vk::BufferUsageFlags usage) :
	    allocator(allocator)
	{
		buffer.size = size;
		info.setSize(size)
		    .setUsage(usage)
		    .setSharingMode(vk::SharingMode::eExclusive);

		VmaAllocationCreateInfo allocCreateInfo = {};
		allocCreateInfo.requiredFlags = Visibility::flags;
		VmaAllocationInfo allocInfo = {};
		vmaCreateBuffer(allocator,
		                reinterpret_cast<VkBufferCreateInfo *>(&info),
		                &allocCreateInfo,
		                reinterpret_cast<VkBuffer *>(&buffer.buffer),
		                &allocation,
		                &allocInfo);
	}

	GPUBuffer(const GPUBuffer &other) = delete;

	GPUBuffer(GPUBuffer &&other) :
		info(other.info),
		buffer(other.buffer),
		allocator(other.allocator),
		allocation(other.allocation)
	{
		other.buffer.buffer = nullptr;
	}

	~GPUBuffer()
	{
		if (buffer.buffer) destroy();
	}

	void destroy()
	{
		vmaDestroyBuffer(allocator, buffer.buffer, allocation);
		buffer.buffer = nullptr;
	}

	GPUBuffer &operator=(const GPUBuffer &other) = delete;
	GPUBuffer &operator=(GPUBuffer &&other)
	{
		buffer              = other.buffer;
		other.buffer.buffer = nullptr;
		info                = other.info;
		allocator           = other.allocator;
		allocation          = other.allocation;

		return *this;
	}
};

struct StagingBuffer : GPUBuffer<HostVisible>
{
	StagingBuffer(VmaAllocator &allocator, size_t size) :
	    GPUBuffer(allocator, size, vk::BufferUsageFlagBits::eTransferSrc)
	{
	}
};

using Buffer = GPUBuffer<GPUVisible>;

template<typename T>
struct BufferMapper
{
	GPUBuffer<HostVisible> &   buffer;
	vk::Device                 device;
	T *                        data;

	BufferMapper(vk::Device device, GPUBuffer<HostVisible> &buffer) :
	    buffer(buffer),
	    device(device)
	{
		vmaMapMemory(buffer.allocator,
		             buffer.allocation,
		             reinterpret_cast<void **>(&data));
	}

	~BufferMapper()
	{
		vmaUnmapMemory(buffer.allocator, buffer.allocation);
	}
};

struct VertexBuffer : Buffer
{
	using Buffer::GPUBuffer;

	VertexBuffer(VmaAllocator &allocator, uint32_t size) :
	    Buffer(allocator,
	           size,
	           vk::BufferUsageFlagBits::eTransferDst |
	               vk::BufferUsageFlagBits::eVertexBuffer)
	{
	}
};

struct IndexBuffer : Buffer
{
	using Buffer::GPUBuffer;

	IndexBuffer(VmaAllocator &allocator, size_t size) :
	    Buffer(
	        allocator,
	        size,
	        vk::BufferUsageFlagBits::eTransferDst |
	            vk::BufferUsageFlagBits::eIndexBuffer)
	{
	}
};

struct UniformBuffer : GPUBuffer<HostVisible>
{
	using GPUBuffer<HostVisible>::GPUBuffer;

	UniformBuffer(VmaAllocator &allocator, size_t size) :
	    GPUBuffer<HostVisible>(
	        allocator, size, vk::BufferUsageFlagBits::eUniformBuffer)
	{
	}
};

struct Image
{
	uint32_t            width;
	uint32_t            height;
	uint32_t            levels;
	vk::Image           image;
	vk::ImageView       view;
	vk::ImageCreateInfo info;
	vk::Device          device;
	VmaAllocator        allocator;
	VmaAllocation       allocation;

	Image() = default;

	Image(VmaAllocator         allocator,
	      vk::Device           device,
	      uint32_t             width,
	      uint32_t             height,
	      uint32_t             levels,
	      vk::Format           format,
	      vk::ImageUsageFlags  usage,
	      vk::ImageAspectFlags aspect) :
	    width(width),
	    height(height),
	    levels(levels),
	    device(device),
	    allocator(allocator)
	{
		info.setImageType(vk::ImageType::e2D)
		    .setMipLevels(levels)
		    .setArrayLayers(1)
		    .setFormat(format)
		    .setInitialLayout(vk::ImageLayout::eUndefined)
		    .setUsage(usage)
		    .setSharingMode(vk::SharingMode::eExclusive)
		    .extent.setWidth(width)
		    .setHeight(height)
		    .setDepth(1);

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
		    .setViewType(vk::ImageViewType::e2D)
		    .setFormat(format)
		    .setSubresourceRange({aspect, 0, 1, 0, 1});

		view = device.createImageView(viewInfo);
	}

	~Image()
	{
		if (image) destroy();
	}

	void destroy()
	{
		device.destroyImageView(view);
		vmaDestroyImage(allocator, image, allocation);
		image = nullptr;
	}

	Image(const Image &other) = delete;
	Image(Image &&other) :
	    width{other.width},
	    height{other.height},
	    levels{other.levels},
	    image{other.image},
	    view{std::move(other.view)},
	    info{other.info},
	    device{other.device},
	    allocator{other.allocator},
	    allocation{other.allocation}
	{
		other.image = nullptr;
	}

	Image &operator=(const Image &other) = delete;
	Image &operator                      =(Image &&other)
	{
		width       = other.width;
		height      = other.height;
		levels      = other.levels;
		image       = other.image;
		other.image = nullptr;
		view        = other.view;
		info        = other.info;
		device      = other.device;
		allocator   = other.allocator;
		allocation  = other.allocation;
		return *this;
	}
};

struct DepthImage : Image
{
	using Image::Image;

	DepthImage(VmaAllocator allocator,
	           vk::Device   device,
	           uint32_t     width,
	           uint32_t     height) :
	    Image(allocator,
	          device,
	          width,
	          height,
			  1,
	          vk::Format::eD32Sfloat,
	          vk::ImageUsageFlagBits::eDepthStencilAttachment,
	          vk::ImageAspectFlagBits::eDepth)
	{
	}
};

struct OneShotCommandBuffer
{
	vk::Device        device;
	vk::CommandPool   pool;
	vk::CommandBuffer cmd;
	vk::Queue         queue;

	OneShotCommandBuffer(vk::Device device, vk::CommandPool pool, vk::Queue queue) :
		device(device),
		pool(pool),
		queue(queue)
	{
		vk::CommandBufferAllocateInfo allocInfo;
		allocInfo.setLevel(vk::CommandBufferLevel::ePrimary)
		.setCommandPool(pool)
		.setCommandBufferCount(1);

		{
			std::vector<vk::CommandBuffer> commandBuffer =
			    device.allocateCommandBuffers(allocInfo);
			cmd = commandBuffer[0];
		}

		cmd.begin({vk::CommandBufferUsageFlagBits::eOneTimeSubmit});
	}

	~OneShotCommandBuffer()
	{
		cmd.end();

		vk::SubmitInfo submitInfo;
		submitInfo.setCommandBufferCount(1)
			.setPCommandBuffers(&cmd);
		queue.submit(submitInfo, nullptr);
		queue.waitIdle();

		device.freeCommandBuffers(pool, 1, &cmd);
	}
};
