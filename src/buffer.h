#pragma once
#include "vkallocator.h"
#include "vulkan_include.h"

// TODO we should introduce a BufferRange struct as well with (Buffer(Ref?),
// offset, size)
struct BufferRef
{
	vk::Buffer vkbuffer;
	size_t     size;

	void memoryBarrier(vk::CommandBuffer      cmd,
	                   vk::PipelineStageFlags srcStages =
	                       vk::PipelineStageFlagBits::eAllCommands,
	                   vk::PipelineStageFlags dstStages =
	                       vk::PipelineStageFlagBits::eAllCommands) const;
};

struct Buffer;
template<typename Allocator>
struct set_buffer_allocation_helper
{
	static void set(Allocator allocator, VkFlags memoryProperties, Buffer &buffer);
};

template<typename Allocator>
struct set_buffer_allocation_helper<Allocator const&>
{
	static void set(Allocator const &allocator, VkFlags memoryProperties, Buffer &buffer)
    {
        static_assert(false, "const Allocator not allowed");
    }
};

struct Image;
// TODO inherit from BufferRef to make accessing the vkbuffer a little less
// awkward
struct Buffer
{
	Buffer() = default;

	static const VkFlags host_visible_flags =
	    VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT |
	    VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;

	static const VkFlags gpu_only_flags = VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT;

	template<typename Allocator>
	Buffer(Allocator            allocator,
	       size_t               size,
	       vk::BufferUsageFlags usage,
	       VkFlags              memoryProperties)
	{
		ref.size = size;
		info.setSize(size).setUsage(usage).setSharingMode(
		    vk::SharingMode::eExclusive);

		assert(usage);
		set_buffer_allocation_helper<Allocator>::set(allocator, memoryProperties, *this);
	}

	Buffer(const Buffer &other) = delete;
	Buffer(Buffer &&other);
	~Buffer();

	void destroy();

	Buffer &operator=(const Buffer &other) = delete;
	Buffer &operator=(Buffer &&other);

	void resize(size_t newsize)
	{
		if (!vma_allocation.allocation) {
			fprintf(stderr,
			        "ERROR: buffer needs to be allocated with VMA to be "
			        "resizeable\n");
			assert(false);
			exit(EXIT_FAILURE);
		}

		vma_allocation.resize(ref.vkbuffer, newsize);
	}

	// TODO map, unmap and memoryBarrier should be members of BufferRef
	void *map();
	void  unmap();

	void copyToImage(vk::CommandBuffer cmd, const Image &image) const;
	void copyTo(vk::CommandBuffer cmd,
	            const BufferRef  &buff,
	            size_t            offset = 0,
	            size_t            size   = ~0u) const;

	void fill(vk::CommandBuffer cmd, uint32_t data);
	void clear(vk::CommandBuffer cmd);

	void memoryBarrier(vk::CommandBuffer      cmd,
	                   vk::PipelineStageFlags srcStages =
	                       vk::PipelineStageFlagBits::eAllCommands,
	                   vk::PipelineStageFlags dstStages =
	                       vk::PipelineStageFlagBits::eAllCommands) const;

	VkDeviceAddress      address(vk::Device dev) const;
	vk::BufferCreateInfo info;
	BufferRef            ref;

	CudaAccessibleBufferAllocation cuda_visible_allocation{nullptr};
	VmaBufferAllocation            vma_allocation{nullptr};
};

struct BufferMapper
{
	Buffer &buffer;
	void   *data{nullptr};

	BufferMapper(Buffer &buffer);

	BufferMapper(const BufferMapper &other) = delete;
	BufferMapper(BufferMapper &&other);

	~BufferMapper();

	BufferMapper &operator=(const BufferMapper &other) = delete;
	BufferMapper &operator=(BufferMapper &&other);

	operator bool() { return data; }
};

struct VertexBuffer : Buffer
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

struct IndexBuffer : Buffer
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

struct UniformBuffer : Buffer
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

struct CommandBuffer
{
	CommandBuffer();
	CommandBuffer(const CommandBuffer &other) = delete;
	CommandBuffer(CommandBuffer &&other);

	CommandBuffer(
	    vk::Device             device,
	    vk::CommandPool        pool,
	    vk::CommandBufferLevel level = vk::CommandBufferLevel::ePrimary);
	~CommandBuffer();

	CommandBuffer &operator=(const CommandBuffer &other) = delete;
	CommandBuffer &operator=(CommandBuffer &&other);
	void           destroy();

	void reset();

	void begin(vk::CommandBufferBeginInfo beginInfo = {
	               vk::CommandBufferUsageFlagBits::eOneTimeSubmit});

	void end();
	void submit(vk::Queue queue);

	vk::Device        device;
	vk::CommandPool   pool;
	vk::CommandBuffer cmd;
	vk::Fence         fence       = nullptr;
	bool              initialized = false;
};

struct OneShotCommandBuffer : CommandBuffer
{
	OneShotCommandBuffer(vk::Device      device,
	                     vk::CommandPool pool,
	                     vk::Queue       queue);
	~OneShotCommandBuffer();

	vk::Queue queue;
};
