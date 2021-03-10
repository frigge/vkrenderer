#pragma once

#include "vulkan_include.h"
#include "cuda_runtime_api.h"
#if defined(WIN32)
#include "vulkan/vulkan_win32.h"
#endif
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
	                               VkFlags                memoryProperties,
	                               void *                 pNext = nullptr);

	virtual void createBuffer(vk::BufferCreateInfo &info,
	                          vk::Buffer *          buffer,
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
	CudaAccessibleAllocation(SimpleVulkanAllocator *pAllocator) :
	    pAllocator(pAllocator)
	{
	}

	VkAllocatorAllocation allocate(
	    vk::MemoryRequirements const &     memoryRequirements,
	    VkMemoryPropertyFlags              memoryProperties,
	    VkExternalMemoryHandleTypeFlagsKHR extMemHandleType);

	void createBuffer(vk::BufferCreateInfo &info,
	                  vk::Buffer &          buffer,
	                  VkMemoryPropertyFlags memoryProperties);

	void destroy(vk::Buffer buffer);

	void map(void *data);
	void unmap();

	SimpleVulkanAllocator *pAllocator{nullptr};
	VkAllocatorAllocation  vulkanAllocation;
	cudaExternalMemory_t   cudaMemory;
	void *                 cudaAccessibleBuffer = nullptr;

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
