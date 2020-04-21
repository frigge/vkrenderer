#pragma once
#include "vulkan_include.h"
#include "vkallocator.h"
#include "debug_helper.h"

struct BufferRef
{
	vk::Buffer vkbuffer;
	size_t     size;
};

struct VKR_DLL_EXPORT Buffer
{
	Buffer() = default;

	static const VkFlags host_visible_flags =
	    VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT |
	    VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;

	static const VkFlags gpu_only_flags = VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT;

	template<typename Allocator>
	Buffer(Allocator          &&allocator,
	       size_t               size,
	       vk::BufferUsageFlags usage,
	       VkFlags              memoryProperties,
	       bool                 external = false)
	{
		ref.size = size;
		info.setSize(size).setUsage(usage).setSharingMode(
		    vk::SharingMode::eExclusive);

		assert(usage);
		allocator.allocate(info, &ref.vkbuffer, ref.size, memoryProperties);
		if constexpr (allocator.type == VulkanAllocationType::EXTERN_VISIBLE) {
			cuda_visible_allocator = std::forward<Allocator>(allocator);
		}
		else {
			vma_allocator = std::forward<Allocator>(allocator);
		}
	}

	Buffer(const Buffer &other) = delete;

	Buffer(Buffer &&other) :
	    info(other.info),
	    ref(other.ref),
	    cuda_visible_allocator(other.cuda_visible_allocator),
	    vma_allocator(other.vma_allocator)
	{
		other.ref.vkbuffer = nullptr;
	}

	~Buffer()
	{
		destroy();
	}

	void destroy()
	{
		if (ref.vkbuffer)
			{
				if (cuda_visible_allocator.allocator)
					cuda_visible_allocator.destroy(ref.vkbuffer);
				else
					vma_allocator.destroy(ref.vkbuffer);
			}
		ref.vkbuffer = nullptr;
	}

	Buffer &operator=(const Buffer &other) = delete;
	Buffer &operator                       =(Buffer &&other)
	{
		if (ref.vkbuffer) destroy();

		ref                    = other.ref;
		other.ref.vkbuffer     = nullptr;
		info                   = other.info;
		cuda_visible_allocator = other.cuda_visible_allocator;
		vma_allocator          = other.vma_allocator;

		return *this;
	}

	vk::BufferCreateInfo info;
	BufferRef            ref;

	CudaAccessibleAllocation cuda_visible_allocator{nullptr};
	VmaVulkanAllocator       vma_allocator{nullptr};
};

struct VKR_DLL_EXPORT StagingBuffer : Buffer
{
	template<typename Allocator>
	StagingBuffer(Allocator allocator,
	              size_t    size,
	              VkFlags   memoryProperties = HostVisible::flags) :
	    Buffer(allocator,
	           size,
	           vk::BufferUsageFlagBits::eTransferSrc,
	           memoryProperties)
	{
	}
};

struct VKR_DLL_EXPORT BufferMapper
{
	Buffer &   buffer;
	vk::Device device;
	void *     data;

	BufferMapper(vk::Device device, Buffer &buffer) :
	    buffer(buffer),
	    device(device)
	{
		if (buffer.vma_allocator.allocator)
			buffer.vma_allocator.map(&data);
		else
			buffer.cuda_visible_allocator.map(&data);
	}

	~BufferMapper()
	{
		if (buffer.vma_allocator.allocator)
			buffer.vma_allocator.unmap();
		else
			buffer.cuda_visible_allocator.unmap();
    }
};

struct VKR_DLL_EXPORT VertexBuffer : Buffer
{
	using Buffer::Buffer;

	template<typename Allocator>
	VertexBuffer(Allocator allocator,
	             uint32_t  size,
	             VkFlags   memoryProperties = GPUVisible::flags) :
	    Buffer(allocator,
	           size,
	           vk::BufferUsageFlagBits::eTransferDst |
	               vk::BufferUsageFlagBits::eVertexBuffer,
	           memoryProperties)
	{
	}
};

struct VKR_DLL_EXPORT IndexBuffer : Buffer
{
	using Buffer::Buffer;

	template<typename Allocator>
	IndexBuffer(Allocator allocator,
	            size_t    size,
	            VkFlags   memoryProperties = GPUVisible::flags) :
	    Buffer(allocator,
	           size,
	           vk::BufferUsageFlagBits::eTransferDst |
	               vk::BufferUsageFlagBits::eIndexBuffer,
	           memoryProperties)
	{
	}
};

struct VKR_DLL_EXPORT UniformBuffer : Buffer
{
	using Buffer::Buffer;

	template<typename Allocator>
	UniformBuffer(Allocator allocator,
	              size_t    size,
	              VkFlags   memoryProperties = HostVisible::flags) :
	    Buffer(allocator,
	           size,
	           vk::BufferUsageFlagBits::eUniformBuffer,
	           memoryProperties)
	{
	}
};

struct VKR_DLL_EXPORT CommandBuffer
{
	vk::Device        device;
	vk::CommandPool   pool;
	vk::CommandBuffer cmd;
	vk::Queue         queue;
	vk::Fence         fence;

	CommandBuffer() {}

	CommandBuffer(vk::Device device, vk::CommandPool pool, vk::Queue queue) :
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
	}

	~CommandBuffer()
	{
		destroy();
	}

	void destroy()
	{
		wait();
		device.freeCommandBuffers(pool, 1, &cmd);
		if (fence)
			device.destroyFence(fence);
	}

	void begin(vk::CommandBufferUsageFlags usageFlags =
	               vk::CommandBufferUsageFlagBits::eOneTimeSubmit)
	{
		cmd.begin(vk::CommandBufferBeginInfo{usageFlags});
	}

	void end()
	{
		cmd.end();
	}

	void submit()
	{
		vk::SubmitInfo submitInfo;
		submitInfo.setCommandBufferCount(1)
			.setPCommandBuffers(&cmd);
		queue.submit(submitInfo, nullptr);
	}

	void wait()
	{
		if (!fence)
			device.waitIdle();
		else
			device.waitForFences({fence}, VK_TRUE, 0);
	}
};

struct VKR_DLL_EXPORT OneShotCommandBuffer : CommandBuffer
{
	OneShotCommandBuffer(vk::Device      device,
	                     vk::CommandPool pool,
	                     vk::Queue       queue) :
	    CommandBuffer(device, pool, queue)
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
		end();
		submit();
	}
};
