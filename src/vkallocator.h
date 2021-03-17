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

enum class VulkanAllocationType
{
	DEFAULT,
	EXTERN_VISIBLE
};


struct CudaAccessibleAllocator;
struct CudaAccessibleAllocation
{
	void allocate(vk::BufferCreateInfo &info,
	              VkFlags               memoryProperties,
	              vk::Buffer *          pBufferOut);

	void destroy(vk::Buffer buffer);

	void map(void **data);
	void unmap();

	CudaAccessibleAllocator *pAllocator = nullptr;
	vk::DeviceMemory         vkDeviceMemory;
	size_t                   size               = 0;
	void *                   cudaMemory         = nullptr;
	void *                   cudaAccessibleData = nullptr;

	static constexpr VulkanAllocationType type =
	    VulkanAllocationType::EXTERN_VISIBLE;
};

struct CudaAccessibleAllocator
{
	void allocate(vk::MemoryRequirements const &memoryRequirements,
	              vk::MemoryPropertyFlags       memoryProperties,
	              vk::DeviceMemory &            vkDeviceMemOut,
	              void**        pCudaMemOut);

	void free(CudaAccessibleAllocation *pAllocation);

	vk::Device                device;
	vk::PhysicalDevice        physicalDevice;
	vk::DispatchLoaderDynamic dldi;
};

struct VkAllocatorAllocation
{
	vk::DeviceMemory memory;
	size_t           size;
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

struct VmaVulkanAllocation
{
	void allocate(vk::BufferCreateInfo &info,
	              VkFlags               memoryProperties,
	              vk::Buffer *          pBufferOut);

	void destroy(vk::Buffer buffer);

	void map(void **data);
	void unmap();

	void resize(vk::Buffer &buffer, size_t newsize);

	VmaAllocator            allocator       = nullptr;
	VmaAllocation           allocation      = nullptr;
	VmaAllocationCreateInfo allocCreateInfo = {};

	static constexpr VulkanAllocationType type = VulkanAllocationType::DEFAULT;
};