#pragma once

#include "vulkan_include.h"
#include <vk_mem_alloc.h>
#include <list.h>

#if defined(MT_WITH_CUDA)
#include <cuda_runtime_api.h>
#elif defined(MT_WITH_ROCM)
#include <hip/hip_runtime_api.h>
#endif

inline void cuda_missing() {
	fprintf(stderr,
	    "Called cuda only operation, but wasn't compiled with cuda!\n");
	assert(false);
	exit(EXIT_FAILURE);
}

struct HostLocated
{
	static const VkFlags flags = VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT |
	                             VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;
};

struct HostVisible
{
	static const VkFlags flags = VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT |
	                             VK_MEMORY_PROPERTY_HOST_COHERENT_BIT |
                                 VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT;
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
struct CudaAccessibleBufferAllocation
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

struct CudaAccessibleImageAllocation
{
	void allocate(VkImageCreateInfo &info,
	              VkFlags            memoryProperties,
	              vk::Image         *pImageOut);
	void destroy(vk::Image img);

	CudaAccessibleAllocator *pAllocator = nullptr;
	vk::DeviceMemory         vkDeviceMemory;
	size_t                   size = 0;
	void *                   cudaMemory = nullptr;
	void *                   cudaAccessibleData = nullptr;
};

struct CudaAccessibleAllocator
{
	void allocate(vk::MemoryRequirements const &memoryRequirements,
	              vk::MemoryPropertyFlags       memoryProperties,
	              VkFlags                       extMemHandleType,
	              vk::DeviceMemory             &vkDeviceMemOut,
	              void                        **pCudaMemOut);

	// is either buffer or image allocation, could be solved with inheritance
	template<typename Allocation>
	void free(Allocation *pAllocation)
	{
#if defined(MT_WITH_CUDA)
		device.freeMemory(pAllocation->vkDeviceMemory, nullptr, dldi);
		if (pAllocation->cudaAccessibleData) {
			cudaFree(pAllocation->cudaAccessibleData);
			pAllocation->cudaAccessibleData = nullptr;
			// this crash here may be due to a kernel still writing
			// into the memory associated with that handle
			// cudaError_t err = cudaDestroyExternalMemory(
			//    (cudaExternalMemory_t)pAllocation->cudaMemory);
			//(void)err; //TODO just for debugging purposes
		}
#elif defined(MT_WITH_ROCM)
		device.freeMemory(pAllocation->vkDeviceMemory, nullptr, dldi);
		if (pAllocation->cudaAccessibleData) {
			hipFree(pAllocation->cudaAccessibleData);
			pAllocation->cudaAccessibleData = nullptr;
			// this crash here may be due to a kernel still writing
			// into the memory associated with that handle
			// hipError_t err = hipDestroyExternalMemory(
			//    (hipExternalMemory_t)pAllocation->cudaMemory);
			//(void)err; //TODO just for debugging purposes
		}
#else
		cuda_missing();
#endif
	}

	vk::Device                device;
	vk::PhysicalDevice        physicalDevice;
	vk::detail::DispatchLoaderDynamic dldi;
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
    vk::detail::DispatchLoaderDynamic dldi;
};

struct VmaBufferAllocation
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

struct VmaImageAllocation
{
	void allocate(VkImageCreateInfo &info,
	              VkFlags            memoryProperties,
	              vk::Image         *pImageOut);
	void destroy(vk::Image image);

	VmaAllocator            allocator       = nullptr;
	VmaAllocation           allocation      = nullptr;
	VmaAllocationCreateInfo allocCreateInfo = {};

	static constexpr VulkanAllocationType type = VulkanAllocationType::DEFAULT;
};
