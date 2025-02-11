#pragma once
// #include <vulkan/vulkan_handles.hpp>
#include <vulkan/vulkan_core.h>
#include "assimploader.h"
#include "buffer.h"
#include "hashset.h"
#include "queue.h"
#include "str.h"
#include "swapchain.h"
#include "vulkan_include.h"

typedef bool (*get_device_extensions_fn)(
    vk::PhysicalDevice   physicalDevice,
    Array<const char *> &deviceExtensionsOut);

struct VulkanDevice;

bool VKR_DLL_EXPORT isDeviceSuitable(vk::PhysicalDevice            device,
                                     vk::PhysicalDeviceProperties *properties);

void findSupportedDeviceExtensions(hashset<String>   &extensions,
                                   vk::PhysicalDevice physicalDevice);

void enableDeviceExtension(const hashset<String> supportedDeviceExtensions,
                           Array<const char *>  &extensions,
                           const char           *extname);

struct VulkanFunctions
{
	PFN_vkCreateRayTracingPipelinesKHR             vkCreateRayTracingPipelinesKHR;
	PFN_vkGetAccelerationStructureDeviceAddressKHR vkGetAccelerationStructureDeviceAddressKHR;
};

struct QueueSubmission
{
	CommandBuffer cmd;
	// we need a signalSemaphore per swapchain because we cannot wait/signal on
	// and the swapchain present waits on it, since we write to it in the main
	// command buffer, where it needs to be signaled
	Array<vk::Semaphore> signalSemaphores;
	vk::Fence            fence;
	vk::Device           dev;
	bool                 submitted = false;
};

struct GPUQueue
{
	void submit(CommandBuffer &cmd);
	void submit(QueueSubmission &element);

	vk::Queue                     queue;
	Queue<QueueSubmission> submission_queue;
};

//This structure is right now used once per frame in flight by the renderer
struct VulkanDevice
{
	VulkanDevice(const Array<const char *> &instanceExtensions,
	       uint32_t                   preferredDeviceIdx);
	~VulkanDevice();

	// needs to be called after desired physical device extensions have been
	// queried
	void finishLogicalCreation(const Array<const char*> &deviceExtensions);

	void checkAvailableExtensions();
	void initAllocator();
	void setupDebugCallback();

	void submit(QueueSubmission &element);

	void setupDevice(const Array<const char*> &deviceExtension);
	void reset();
	void waitIdle() const;

	vk::BufferImageCopy copyImageRegion(vk::CommandBuffer cmd,
	                                    uint32_t          width,
	                                    uint32_t          height,
	                                    vk::DeviceSize    offset);

	// private methods
	void setupCommandPool();
	void setupDescriptorPool();

	VulkanFunctions functions;

	Array<Swapchain>                        swapchains;
	hashmap<uint32_t, vk::FormatProperties> formatProperties;

	hashset<String> supportedDeviceExtensions;

	// member data
	Array<const char *> layers;

	vk::Instance              instance;
	vk::detail::DispatchLoaderDynamic dldi;

	Array<vk::SurfaceKHR> surfaces;

	vk::Device         dev;
	vk::PhysicalDevice physicalDevice;

	vk::DescriptorPool descriptorPool;

	vk::CommandPool commandPool;

	vk::PhysicalDeviceProperties deviceProperties;

	GPUQueue queue;

	SimpleVulkanAllocator   simple_allocator;
	CudaAccessibleAllocator cuda_accessible_allocator;
	VmaAllocator            vma_allocator;

	uint32_t uboDescriptorCnt{0};
	uint32_t combinedImageSamplerDescriptorCnt{0};
	uint32_t storageBufferDescriptorCnt{0};
	uint32_t accelerationStructureDescriptorCnt{0};
	uint32_t storageImageDescriptorCnt{0};
	uint32_t descriptorSetCnt{0};

	uint32_t queueFamily;
	uint32_t defaultDeviceIdx;
};

void submission_create(vk::Device       dev,
                       vk::CommandPool  pool,
                       QueueSubmission &element,
                       uint32_t         semaphoreCount);

void submission_destroy(QueueSubmission &element);
bool submission_finished(QueueSubmission &element);
void submission_wait(QueueSubmission &element);
