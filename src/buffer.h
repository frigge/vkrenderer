#pragma once

struct HostVisible
{
	static const VkFlags flags = VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT |
	                             VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;
};

struct GPUVisible
{
	static const VkFlags flags = VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT;
};

template<class T, class Visibility>
struct GPUBuffer
{
	vk::BufferCreateInfo   info;
	vk::Buffer             buffer;
	VmaAllocator           allocator;
	VmaAllocation          allocation;

	GPUBuffer() = default;

	GPUBuffer(VmaAllocator         allocator,
	          uint32_t             size,
	          vk::BufferUsageFlags usage) :
	    allocator(allocator)
	{
		info.setSize(size * sizeof(T))
		    .setUsage(usage)
		    .setSharingMode(vk::SharingMode::eExclusive);

		VmaAllocationCreateInfo allocCreateInfo = {};
		allocCreateInfo.requiredFlags = Visibility::flags;
		VmaAllocationInfo allocInfo = {};
		vmaCreateBuffer(allocator,
		                reinterpret_cast<VkBufferCreateInfo *>(&info),
		                &allocCreateInfo,
		                reinterpret_cast<VkBuffer *>(&buffer),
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
		other.buffer = nullptr;
	}

	~GPUBuffer()
	{
		if (buffer) destroy();
	}

	void destroy()
	{
		vmaDestroyBuffer(allocator, buffer, allocation);
		buffer = nullptr;
	}

	GPUBuffer &operator=(const GPUBuffer &other) = delete;
	GPUBuffer &operator=(GPUBuffer &&other)
	{
		buffer     = other.buffer;
		other.buffer = nullptr;
		info       = other.info;
		allocator  = other.allocator;
		allocation = other.allocation;

		return *this;
	}
};

template<typename T>
struct StagingBuffer : GPUBuffer<T, HostVisible>
{
	StagingBuffer(VmaAllocator &allocator, uint32_t size) :
	    GPUBuffer<T, HostVisible>(
	        allocator, size, vk::BufferUsageFlagBits::eTransferSrc)
	{
	}
};

template<typename T>
using Buffer = GPUBuffer<T, GPUVisible>;

template<typename T>
struct BufferMapper
{
	GPUBuffer<T, HostVisible> &buffer;
	vk::Device                 device;
	T *                        data;

	BufferMapper(vk::Device device, GPUBuffer<T, HostVisible> &buffer) :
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

template<typename T>
struct VertexBuffer : Buffer<T>
{
	using GPUBuffer<T, GPUVisible>::GPUBuffer;

	VertexBuffer(VmaAllocator &allocator, uint32_t size) :
	    GPUBuffer<T, GPUVisible>(
	        allocator,
	        size,
	        vk::BufferUsageFlagBits::eTransferDst |
	            vk::BufferUsageFlagBits::eVertexBuffer)
	{
	}
};

template<typename T>
struct IndexBuffer : Buffer<T>
{
	using GPUBuffer<T, GPUVisible>::GPUBuffer;

	IndexBuffer(VmaAllocator &allocator, uint32_t size) :
	    GPUBuffer<T, GPUVisible>(
	        allocator,
	        size,
	        vk::BufferUsageFlagBits::eTransferDst |
	            vk::BufferUsageFlagBits::eIndexBuffer)
	{
	}
};

template<typename T>
struct UniformBuffer : GPUBuffer<T, HostVisible>
{
	using GPUBuffer<T, HostVisible>::GPUBuffer;

	UniformBuffer(VmaAllocator &allocator, uint32_t size) :
	    GPUBuffer<T, HostVisible>(
	        allocator, size, vk::BufferUsageFlagBits::eUniformBuffer)
	{
	}
};
