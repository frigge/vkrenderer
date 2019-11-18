#pragma once

#include <vk_mem_alloc.h>
#include <vulkan/vulkan.hpp>
#include <list.h>

struct VkAllocatorAllocation
{
	vk::DeviceMemory memory;
	size_t           size;
};

enum class VulkanAllocationType
{
	DEFAULT,
	EXTERN_VISIBLE
};

struct SimpleVulkanAllocator
{
	VkAllocatorAllocation allocate(vk::MemoryRequirements memoryRequirements,
	                               VkFlags                memoryProperties);

	virtual void createBuffer(vk::BufferCreateInfo &info,
	                          vk::Buffer *          buffer,
	                          size_t                size,
	                          VkFlags               memoryProperties);

	virtual void free(VkAllocatorAllocation allocation);

	virtual void map(void **data) {}
	virtual void unmap() {}

	vk::Device                device;
	vk::PhysicalDevice        physicalDevice;
	vk::DispatchLoaderDynamic dldi;
};

struct AccelerationStructureAllocator
{
	AccelerationStructureAllocator() = default;
	AccelerationStructureAllocator(SimpleVulkanAllocator *allocator) :
	    allocator(allocator)
	{
	}

	void allocate(vk::AccelerationStructureCreateInfoNV &info,
	              vk::AccelerationStructureNV *          accelerationStructure,
	              VkFlags                                memoryProperties);

	void destroy(vk::AccelerationStructureNV acc);

	SimpleVulkanAllocator *allocator{nullptr};
	VkAllocatorAllocation  allocation;
};

struct CudaAccessibleAllocator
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

	SimpleVulkanAllocator *               allocator;
	VkAllocatorAllocation                 allocation;

	static constexpr VulkanAllocationType type =
	    VulkanAllocationType::EXTERN_VISIBLE;
};

struct VmaVulkanAllocator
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

	VmaAllocator                allocator{nullptr};
	VmaAllocation               allocation{nullptr};

	static constexpr VulkanAllocationType type = VulkanAllocationType::DEFAULT;
};
