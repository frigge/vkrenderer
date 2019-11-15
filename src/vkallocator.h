#pragma once

#include <vk_mem_alloc.h>
#include <vulkan/vulkan.hpp>
#include <list.h>

struct VkAllocatorAllocation
{
	vk::DeviceMemory memory;
	size_t           size;
};

struct VkAllocator
{
	VkAllocatorAllocation allocate(vk::MemoryRequirements memoryRequirements,
	                               VkFlags                memoryProperties);

	void createBuffer(vk::BufferCreateInfo &info,
	                  vk::Buffer *          buffer,
	                  size_t                size,
	                  VkFlags               memoryProperties);

	void free(VkAllocatorAllocation allocation);

	vk::Device                device;
	vk::PhysicalDevice        physicalDevice;
	vk::DispatchLoaderDynamic dldi;
};

struct AccelerationStructureAllocatorHelper
{
	AccelerationStructureAllocatorHelper() = default;
	AccelerationStructureAllocatorHelper(VkAllocator *allocator) :
	    allocator(allocator)
	{
	}

	void allocate(vk::AccelerationStructureCreateInfoNV &info,
	              vk::AccelerationStructureNV *          accelerationStructure,
	              VkFlags                                memoryProperties);

	void destroy(vk::AccelerationStructureNV acc);

	VkAllocator *         allocator{nullptr};
	VkAllocatorAllocation allocation;
};

struct CudaAccessibleMemoryAllocatorHelper
{
	void allocate(vk::BufferCreateInfo &info,
	              vk::Buffer *          buffer,
	              size_t                size,
	              VkFlags               memoryProperties)
	{
		allocator->createBuffer(info, buffer, size, memoryProperties);
	}

	void destroy(vk::Buffer buffer)
	{
		allocator->device.destroyBuffer(buffer);
		allocator->free(allocation);
	}

	void map(void *data)
	{
		allocator->device.mapMemory(allocation.memory, 0, allocation.size);
	}

	void unmap() { allocator->device.unmapMemory(allocation.memory); }

	VkAllocator *         allocator;
	VkAllocatorAllocation allocation;
};

struct VmaAllocatorHelper
{
	void allocate(vk::BufferCreateInfo &info,
	              vk::Buffer *          buffer,
	              size_t                size,
	              VkFlags               memoryProperties)
	{
		VmaAllocationCreateInfo allocCreateInfo = {};
		allocCreateInfo.requiredFlags           = memoryProperties;
		VmaAllocationInfo allocInfo             = {};
		vmaCreateBuffer(allocator,
		                reinterpret_cast<VkBufferCreateInfo *>(&info),
		                &allocCreateInfo,
		                reinterpret_cast<VkBuffer *>(buffer),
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
