#pragma once

#include "vulkan_include.h"
#include <vk_mem_alloc.h>
#include <list.h>

struct HostVisible
{
	static const VkFlags flags = VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT |
	                             VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;
};

struct GPUVisible
{
	static const VkFlags flags = VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT;
};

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

struct CudaAccessibleAllocation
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
		vkDestroyBuffer((VkDevice)allocator->device, (VkBuffer)buffer, nullptr);
		/* allocator->device.destroyBuffer(buffer); */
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

struct VmaVulkanAllocation
{
	void allocate(vk::BufferCreateInfo &info,
	              vk::Buffer *          buffer,
	              size_t                size,
	              VkFlags               memoryProperties)
	{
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

	void resize(vk::Buffer &buffer, size_t newsize)
	{
		vmaFreeMemory(allocator, allocation);
		VmaAllocationInfo allocInfo = {};
		vmaAllocateMemoryForBuffer(
		    allocator, buffer, &allocCreateInfo, &allocation, &allocInfo);
		vmaBindBufferMemory(allocator, allocation, buffer);
	}

	VmaAllocator            allocator       = nullptr;
	VmaAllocation           allocation      = nullptr;
	VmaAllocationCreateInfo allocCreateInfo = {};

	static constexpr VulkanAllocationType type = VulkanAllocationType::DEFAULT;
};
