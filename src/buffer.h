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

struct CudaAccessibleMemoryAllocatorHelper
{
	CudaAccessibleMemoryAllocatorHelper() = default;

	CudaAccessibleMemoryAllocatorHelper(vk::Device         dev,
	                                    vk::PhysicalDevice physicalDevice) :
	    device(dev),
	    physicalDevice(physicalDevice)
	{
	}

	void allocate(vk::BufferCreateInfo &info,
	              BufferRef &           ref,
	              VkFlags               memoryProperties)
	{
		size = ref.size;
		ref.buffer = device.createBuffer(info);
		vk::MemoryAllocateInfo allocInfo;
		auto memoryRequirements = device.getBufferMemoryRequirements(ref.buffer);
		auto memProperties = physicalDevice.getMemoryProperties();

		uint32_t memoryTypeIdx{0};
		for (uint32_t i = 0; i < memProperties.memoryTypeCount; i++) {
			if (memoryRequirements.memoryTypeBits & (1 << i) &&
			    (((VkFlags)memProperties.memoryTypes[i].propertyFlags) &
			     memoryProperties) == memoryProperties) {
				memoryTypeIdx = i;
				break;
			}
		}

		allocInfo.setAllocationSize(memoryRequirements.size)
		    .setMemoryTypeIndex(memoryTypeIdx);
		memory = device.allocateMemory(allocInfo);
		device.bindBufferMemory(ref.buffer, memory, 0);
	}

	void destroy(vk::Buffer buffer)
	{
		device.freeMemory(memory);
	}

	void map(void *data)
	{
		device.mapMemory(memory, 0, size);
	}

	void unmap()
	{
		device.unmapMemory(memory);
	}

	size_t             size{0};
	vk::DeviceMemory   memory;
	vk::Device         device;
	vk::PhysicalDevice physicalDevice;
};

struct VmaAllocatorHelper
{
	void allocate(vk::BufferCreateInfo &info,
	              BufferRef &           ref,
	              VkFlags               memoryProperties)
	{
		VmaAllocationCreateInfo allocCreateInfo = {};
		allocCreateInfo.requiredFlags           = memoryProperties;
		VmaAllocationInfo allocInfo             = {};
		vmaCreateBuffer(allocator,
		                reinterpret_cast<VkBufferCreateInfo *>(&info),
		                &allocCreateInfo,
		                reinterpret_cast<VkBuffer *>(&ref.buffer),
		                &allocation,
		                &allocInfo);
	}

	void destroy(vk::Buffer buffer)
	{
		vmaDestroyBuffer(allocator, buffer, allocation);
	}

	void map(void **data) { vmaMapMemory(allocator, allocation, data); }

	void unmap() { vmaUnmapMemory(allocator, allocation); }

	VmaAllocator  allocator{nullptr};
	VmaAllocation allocation{nullptr};
};

template<typename Allocator=VmaAllocatorHelper>
struct BufferT
{
	BufferT() = default;

	BufferT(Allocator            alloc,
	        size_t               size,
	        vk::BufferUsageFlags usage,
	        VkFlags              memoryProperties) :
	    allocator(alloc)
	{
		buffer.size = size;
		info.setSize(size).setUsage(usage).setSharingMode(
		    vk::SharingMode::eExclusive);

		allocator.allocate(info, buffer, memoryProperties);
	}

	BufferT(const BufferT &other) = delete;

	BufferT(BufferT &&other) :
	    info(other.info),
	    buffer(other.buffer),
	    allocator(other.allocator)
	{
		other.buffer.buffer = nullptr;
	}

	~BufferT()
	{
		destroy();
	}

	void destroy()
	{
		if (buffer.buffer) allocator.destroy(buffer.buffer);
		buffer.buffer = nullptr;
	}

	BufferT &operator=(const BufferT &other) = delete;
	BufferT &operator                       =(BufferT &&other)
	{
		if (buffer.buffer) destroy();

		buffer              = other.buffer;
		other.buffer.buffer = nullptr;
		info                = other.info;
		allocator           = other.allocator;

		return *this;
	}

	vk::BufferCreateInfo info;
	BufferRef            buffer;

	Allocator allocator;
};

using Buffer = BufferT<>;

struct StagingBuffer : Buffer
{
	StagingBuffer(VmaAllocator allocator,
	              size_t       size,
	              VkFlags      memoryProperties = HostVisible::flags) :
	    Buffer({allocator},
	           size,
	           vk::BufferUsageFlagBits::eTransferSrc,
	           memoryProperties)
	{
	}
};

struct BufferMapper
{
	Buffer &   buffer;
	vk::Device device;
	void *     data;

	BufferMapper(vk::Device device, Buffer &buffer) :
	    buffer(buffer),
	    device(device)
	{
		buffer.allocator.map(&data);
	}

	~BufferMapper()
	{
		buffer.allocator.unmap();
    }
};

struct VertexBuffer : Buffer
{
	using Buffer::Buffer;

	VertexBuffer(VmaAllocator allocator,
	             uint32_t     size,
	             VkFlags      memoryProperties = GPUVisible::flags) :
	    Buffer({allocator},
	           size,
	           vk::BufferUsageFlagBits::eTransferDst |
	               vk::BufferUsageFlagBits::eVertexBuffer,
	           memoryProperties)
	{
	}
};

struct IndexBuffer : Buffer
{
	using Buffer::Buffer;

	IndexBuffer(VmaAllocator allocator,
	            size_t       size,
	            VkFlags      memoryProperties = GPUVisible::flags) :
	    Buffer({allocator},
	           size,
	           vk::BufferUsageFlagBits::eTransferDst |
	               vk::BufferUsageFlagBits::eIndexBuffer,
	           memoryProperties)
	{
	}
};

struct UniformBuffer : Buffer
{
	using Buffer::Buffer;

	UniformBuffer(VmaAllocator allocator,
	              size_t       size,
	              VkFlags      memoryProperties = HostVisible::flags) :
	    Buffer({allocator},
	           size,
	           vk::BufferUsageFlagBits::eUniformBuffer,
	           memoryProperties)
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
